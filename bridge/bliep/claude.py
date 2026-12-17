"""Turns Claude Code hook events and statusline data into session status and usage."""

from __future__ import annotations

import re
import time
from collections.abc import Callable
from pathlib import Path, PurePosixPath

from .clients import GENERIC_PROJECTS
from .text import shorten
from .agents import Scanner
from .store import Store

EDIT_TOOLS = {"Edit", "Write", "MultiEdit", "NotebookEdit"}
TASK_TOOLS = {"TodoWrite", "TaskCreate", "TaskUpdate"}
WAITING_NOTIFICATIONS = {
    "permission_prompt",
    "elicitation_dialog",
    "elicitation_url_dialog",
    "agent_needs_input",
}
STALE_SECONDS = 3 * 3600
DONE_TTL = 12 * 3600
TOAST_KEEP = 60
AGENTS_AFTER_DONE = 120  # keep reading transcripts this long after a session finished


def describe_tool(tool: str) -> str:
    if tool == "Bash":
        return "wil een commando uitvoeren"
    if tool in EDIT_TOOLS:
        return "wil een bestand aanpassen"
    if tool in {"WebFetch", "WebSearch"}:
        return "wil het web op"
    if tool == "AskUserQuestion":
        return "heeft een vraag voor je"
    if tool.startswith("mcp__"):
        return "wil een tool gebruiken"
    return "wil toestemming"


def _notification_detail(payload: dict) -> str:
    if payload.get("notification_type", "").startswith("elicitation"):
        return "heeft een vraag voor je"
    match = re.search(r"permission to use (\S+)", payload.get("message", ""))
    if match:
        return describe_tool(match.group(1))
    return "heeft je input nodig"


QUESTION_MAX = 160  # characters: about four lines on the board


def question_for(tool: str, tool_input: dict) -> str:
    """What Claude asks, readable on the board: the question itself, or what it wants permission for."""
    if tool == "AskUserQuestion":
        questions = tool_input.get("questions") or [{}]
        first = questions[0].get("question", "") if isinstance(questions[0], dict) else ""
        more = f" (+{len(questions) - 1})" if len(questions) > 1 else ""
        return shorten(first + more, QUESTION_MAX)
    if tool == "Bash":
        return shorten("$ " + str(tool_input.get("command", "")).split("\n", 1)[0], QUESTION_MAX)
    if tool in EDIT_TOOLS:
        return shorten("bewerk " + PurePosixPath(str(tool_input.get("file_path", ""))).name, QUESTION_MAX)
    if tool in {"WebFetch", "WebSearch"}:
        target = tool_input.get("url") or tool_input.get("query") or ""
        return shorten(re.sub(r"^https?://([^/]+).*", r"\1", str(target)), QUESTION_MAX)
    if tool.startswith("mcp__"):
        return shorten(tool.removeprefix("mcp__").replace("__", " · "), QUESTION_MAX)
    return shorten(tool, QUESTION_MAX)


def _set_status(session: dict, status: str, detail: str, now: float) -> bool:
    changed = session.get("status") != status or session.get("detail") != detail
    if session.get("status") != status:
        session["since"] = now
    session["status"] = status
    session["detail"] = detail
    if status != "waiting":
        session.pop("question", None)
    return changed


def project_name(folder: str) -> str:
    """Last folder; for ~/workspace/<client>/magento2 the client name is added."""
    path = PurePosixPath(folder.rstrip("/") or "/")
    if path.name in GENERIC_PROJECTS and path.parent.name:
        return f"{path.parent.name}/{path.name}"
    return path.name or "claude"


def handle_event(store: Store, payload: dict, now: float | None = None) -> None:
    now = time.time() if now is None else now
    event = payload.get("hook_event_name", "")
    sid = payload.get("session_id", "")
    if not sid or payload.get("agent_id"):
        return
    folder = str(payload.get("project_dir") or payload.get("cwd") or "")
    project = project_name(folder)
    with store.lock:
        sessions = store.data["sessions"]
        if event == "SessionEnd":
            changed = sessions.pop(sid, None) is not None
            _finish(store, changed)
            return
        # "since": the last change of status; "started": the first event of the session, it stays
        session = sessions.setdefault(sid, {"project": project, "status": "", "detail": "", "since": now, "started": now,
                                            "files": []})
        session["project"] = project
        session["folder"] = folder
        session["updated"] = now
        if payload.get("transcript_path"):
            session["transcript"] = str(payload["transcript_path"])
        if isinstance(payload.get("claude_pid"), int) and payload["claude_pid"] > 1:
            session["pid"] = payload["claude_pid"]
        if payload.get("session_title"):
            session["name"] = str(payload["session_title"])
        started = event == "UserPromptSubmit" and session.get("status") != "working"
        changed = _apply(session, event, payload, now)
        if started:
            add_toast(store, {"kind": "session", "sid": sid}, now)
    _finish(store, changed)


def _apply(session: dict, event: str, payload: dict, now: float) -> bool:
    tool = payload.get("tool_name", "")
    if event == "UserPromptSubmit":
        session["files"] = []
        if session.get("status") != "working":
            session["activated"] = now
        return _set_status(session, "working", "", now)
    asks = event == "PreToolUse" and tool == "AskUserQuestion"
    if asks or event == "PermissionRequest":
        changed = _set_status(session, "waiting", describe_tool(tool), now)
        question = question_for(tool, payload.get("tool_input") or {})
        changed = changed or session.get("question") != question
        session["question"] = question
        return changed
    if event == "PostToolUse":
        return _post_tool(session, tool, payload, now)
    if event == "Notification" and payload.get("notification_type") in WAITING_NOTIFICATIONS:
        return _set_status(session, "waiting", _notification_detail(payload), now)
    if event == "Stop":
        return _set_status(session, "done", "", now)
    return False


def answered(store: Store, sid: str, now: float) -> None:
    """Permission given or refused on the board: Claude carries on."""
    with store.lock:
        session = store.data["sessions"].get(sid)
        changed = bool(session) and _set_status(session, "working", "", now)
    _finish(store, changed)


def _post_tool(session: dict, tool: str, payload: dict, now: float) -> bool:
    changed = False
    if tool in TASK_TOOLS:
        before = list(session.get("tasks") or [])
        _track_tasks(session, tool, payload.get("tool_input") or {}, payload.get("tool_response"), now)
        changed = session["tasks"] != before
    path = (payload.get("tool_input") or {}).get("file_path")
    if tool in EDIT_TOOLS and path and path not in session["files"]:
        session["files"].append(path)
    if session.get("status") == "waiting":
        return _set_status(session, "working", "", now) or changed
    return changed


def _track_tasks(session: dict, tool: str, given: dict, response: object, now: float) -> None:
    """Claude's task list: [{id, text, doing, status, done_at}], with 'tasks_since' when the list began.

    TodoWrite sends the whole list each time; TaskCreate adds one (its id is in the response) and TaskUpdate changes
    one. A new task after a list that was all done starts a new list. Read defensively: the shapes are the tools'
    own and not a fixed interface."""
    tasks = session.get("tasks") or []
    finished = bool(tasks) and all(t["status"] == "completed" for t in tasks)
    if tool == "TodoWrite":
        done_at = {t["text"]: t.get("done_at") for t in tasks}
        tasks = [_task(str(i), item, done_at.get(shorten(str(item.get("content") or ""), 60)), now)
                 for i, item in enumerate(given.get("todos") or []) if isinstance(item, dict)]
    if tool == "TaskCreate":
        tasks = [] if finished else tasks
        task = (response or {}).get("task") if isinstance(response, dict) else None
        made_up = 1 + max((int(t["id"]) for t in tasks if t["id"].isdigit()), default=0)  # no id in the response
        task_id = str((task or {}).get("id") or made_up)
        tasks.append(_task(task_id, {"content": given.get("subject", ""), "activeForm": given.get("activeForm", "")},
                           None, now))
    if tool == "TaskUpdate":
        task_id = str(given.get("taskId") or given.get("id") or given.get("task_id") or "")
        tasks = [_updated(t, given, now) if t["id"] == task_id else t for t in tasks]
        tasks = [t for t in tasks if t["status"] != "deleted"]
    starts = (not session.get("tasks") or finished) and any(t["status"] != "completed" for t in tasks)
    if starts:
        session["tasks_since"] = now  # a new list: the ETA counts from here
    session["tasks"] = tasks


def _task(task_id: str, item: dict, done_at: float | None, now: float) -> dict:
    status = str(item.get("status") or "pending")
    return {"id": task_id, "text": shorten(str(item.get("content") or ""), 60),
            "doing": shorten(str(item.get("activeForm") or item.get("active_form") or ""), 60), "status": status,
            "done_at": (done_at or now) if status == "completed" else None}


def _updated(task: dict, given: dict, now: float) -> dict:
    task = {**task}
    status = given.get("status")
    if status and status != task["status"]:
        task["status"] = str(status)
        task["done_at"] = now if status == "completed" else None
    if given.get("subject"):
        task["text"] = shorten(str(given["subject"]), 60)
    if given.get("activeForm") or given.get("active_form"):
        task["doing"] = shorten(str(given.get("activeForm") or given.get("active_form")), 60)
    return task


def _finish(store: Store, changed: bool) -> None:
    if changed:
        store.changed()


def handle_usage(store: Store, payload: dict, now: float | None = None) -> None:
    """Accepts the full statusline JSON or only its rate_limits object."""
    now = time.time() if now is None else now
    with store.lock:
        changed = _set_session_name(store, payload)
    limits = payload.get("rate_limits", payload)
    if not isinstance(limits, dict):
        if changed:
            store.changed(significant=False)
        return
    with store.lock:
        usage = store.data["usage"]
        for window in ("five_hour", "seven_day"):
            new = newest_usage(usage.get(window), limits.get(window))
            changed = changed or usage.get(window) != new
            usage[window] = new
        usage["updated"] = now
    if changed:
        store.changed(significant=False)


SAME_WINDOW_SECONDS = 60  # resets this close together are the same window, whatever a session rounded


def newest_usage(known: dict | None, entry: object) -> dict | None:
    """Every open session sends the use of its own last request: an idle one reports an old, lower number. A later
    reset is a new window and counts even when lower; within the same window use only grows, so the highest counts;
    an earlier window is stale."""
    if not isinstance(entry, dict) or entry.get("used_percentage") is None:
        return known
    new = {"pct": round(float(entry["used_percentage"])), "resets_at": int(entry.get("resets_at") or 0)}
    if not known:
        return new
    if abs(new["resets_at"] - known["resets_at"]) > SAME_WINDOW_SECONDS:
        return new if new["resets_at"] > known["resets_at"] else known
    return new if new["pct"] > known["pct"] else known


def _set_session_name(store: Store, payload: dict) -> bool:
    """The statusline knows the session name (/rename or the generated title) and context use; hooks do not."""
    session = store.data["sessions"].get(payload.get("session_id") or "")
    if session is None:
        return False
    before = (session.get("name"), session.get("context"))
    name = str(payload.get("session_name") or "")
    if name:
        session["name"] = name
    window = payload.get("context_window")
    if isinstance(window, dict) and window.get("total_input_tokens") is not None:
        tokens = int(window.get("total_input_tokens") or 0) + int(window.get("total_output_tokens") or 0)
        session["context"] = {"tokens": tokens, "pct": round(float(window.get("used_percentage") or 0))}
    return before != (session.get("name"), session.get("context"))


def process_alive(pid: int) -> bool:
    """Whether the Claude Code process of a session still runs (a reused pid belongs to another program)."""
    try:
        return Path(f"/proc/{pid}/comm").read_text().strip() == "claude"
    except OSError:
        return False


def _gone(session: dict, now: float, alive: Callable[[int], bool]) -> bool:
    if session.get("pid") and not alive(session["pid"]):
        return True  # terminal closed: Claude Code sent no SessionEnd
    return now - session.get("updated", 0) > (DONE_TTL if session.get("status") == "done" else STALE_SECONDS)


def prune(store: Store, now: float | None = None, alive: Callable[[int], bool] = process_alive) -> None:
    """Forget sessions whose Claude Code process is gone, and those that crashed or were left open long."""
    now = time.time() if now is None else now
    with store.lock:
        sessions = store.data["sessions"]
        stale = [sid for sid, s in sessions.items() if _gone(s, now, alive)]
        for sid in stale:
            del sessions[sid]
    if stale:
        store.changed(significant=False)


def add_toast(store: Store, toast: dict, now: float) -> None:
    """Short blue notice on the board ("session started", "agent started"). Caller holds the lock."""
    toasts = [t for t in store.data["toasts"] if now - t["at"] < TOAST_KEEP]
    toasts.append({**toast, "at": now})
    store.data["toasts"] = toasts


def _wants_agents(session: dict, now: float) -> bool:
    if not session.get("transcript"):
        return False
    if session.get("status") in ("working", "waiting") or "agents" not in session:
        return True
    if any(agent.get("running") for agent in session["agents"][1:]):
        return True  # a background agent outlives the main agent's turn: keep watching until it finishes
    return now - session.get("since", 0) < AGENTS_AFTER_DONE


def refresh_agents(store: Store, scanner: Scanner, now: float | None = None) -> None:
    """Re-reads the transcripts of busy sessions; a new running subagent gives a toast."""
    now = time.time() if now is None else now
    with store.lock:
        todo = {sid: (s["transcript"], s.get("status") in ("working", "waiting"), "agents" in s)
                for sid, s in store.data["sessions"].items() if _wants_agents(s, now)}
    results = {sid: scanner.scan(path, running, now) for sid, (path, running, _) in todo.items()}
    changed = started = False
    with store.lock:
        for sid, agents in results.items():
            session = store.data["sessions"].get(sid)
            if session is None:
                continue
            known = {a["id"] for a in session.get("agents", [])}
            for agent in agents:
                if todo[sid][2] and agent["id"] not in known and agent["running"]:
                    add_toast(store, {"kind": "agent", "sid": sid, "name": agent["name"]}, now)
                    started = True
            changed = changed or session.get("agents") != agents
            session["agents"] = agents
        live = {s.get("transcript") for s in store.data["sessions"].values()}
    for transcript in {k for k in scanner.files if k.endswith(".jsonl") and "/subagents/" not in k} - live:
        scanner.forget(transcript)
    if changed:
        store.changed(significant=started)
