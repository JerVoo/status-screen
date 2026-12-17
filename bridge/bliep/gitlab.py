"""Polls the GitLab API for events about the user's own merge requests and pipelines."""

from __future__ import annotations

import copy
import json
import logging
import re
import threading
import time
import urllib.error
import urllib.parse
from collections.abc import Callable
from datetime import datetime

from . import poller
from .claude import project_name
from .store import Store

log = logging.getLogger("bliep.gitlab")

FIRST_POLL_WINDOW = 15 * 60
EVENT_RETENTION = 24 * 3600
# A client comment goes after a day and is then dropped: well before a tap on it is forgotten (store.ACK_TTL),
# so it never comes back.
CLIENT_COMMENT_SECONDS = 24 * 3600
LABEL_APPROVED = "Code review::approved"
LABEL_DENIED = "Code review::denied"
DEVELOPER_ACCESS = 30
ROLE_CACHE_SECONDS = 24 * 3600
DEPLOY_REFS = {"master", "main"}  # a pipeline I start on one of these is a deploy to production
DEPLOY_POLL = 15  # seconds between polls while a deploy runs, for live progress
RUNNING_PER_PROJECT = 5  # running pipelines looked at per project, newest first
RUNNING_STALE = 6 * 3600  # a 'running' pipeline without any change this long is stuck in GitLab, not running
FINISHED_JOB = {"success", "failed", "canceled", "skipped"}
# A deploy pipeline in one of these is still underway; "manual" (waiting at a manual gate) only while it is recent.
ACTIVE_PIPELINE = {"created", "waiting_for_resource", "preparing", "pending", "running"}
MANUAL_FOR = 2 * 3600
FAILED_KINDS = {"pipeline_failed", "deploy_failed"}
THREAD_LOOKBACK_DAYS = 14  # MRs I commented on in this window are watched for my threads being resolved
THREAD_LOOKBACK = THREAD_LOOKBACK_DAYS * 86400
PAGE_SIZE = 100
MAX_PAGES = 10  # at most this many pages of one list (1000 items)
GONE = {403, 404}  # a project I can no longer see: stop watching its MRs
SENOR_CODE = "senorcode"  # GitLab user of Señor Code: his own alert when he resolves my threads
THREAD_KINDS = {"threads_resolved", "senor_resolved"}
TICKET_REF = re.compile(r"(?<![\w!])(?P<path>[\w.-]+(?:/[\w.-]+)+)?#(?P<iid>\d+)\b")


class GitLabError(Exception):
    def __init__(self, message: str, status: int = 0) -> None:
        super().__init__(message)
        self.status = status


class Client:
    def __init__(self, url: str, token: str, timeout: float = 15) -> None:
        self.base = url.rstrip("/") + "/api/v4"
        self.token = token
        self.timeout = timeout

    def get_all(self, path: str, params: dict) -> list:
        """Every page of a list, up to MAX_PAGES."""
        items: list = []
        for page in range(1, MAX_PAGES + 1):
            batch = self.get(path, {**params, "per_page": PAGE_SIZE, "page": page})
            items += batch
            if len(batch) < PAGE_SIZE:
                break
        return items

    def get(self, path: str, params: dict | list | None = None) -> object:
        query = f"?{urllib.parse.urlencode(params, doseq=True)}" if params else ""
        try:
            return json.loads(poller.http_get(self.base + path + query, {"PRIVATE-TOKEN": self.token}, self.timeout))
        except urllib.error.HTTPError as exc:
            raise GitLabError(f"HTTP {exc.code} op {path}", exc.code) from exc
        except poller.FETCH_ERRORS as exc:
            raise GitLabError(f"{type(exc).__name__}: {exc}") from exc


def is_deploy(pipe: dict) -> bool:
    """A pipeline I start on a production branch; scheduled ones (nightly jobs) are not deploys."""
    return pipe.get("ref") in DEPLOY_REFS and pipe.get("source") != "schedule"


def deploy_active(pipe: dict, now: float) -> bool:
    status = pipe.get("status")
    recent = now - parse_time(pipe.get("created_at")) < MANUAL_FOR
    return status in ACTIVE_PIPELINE or (status == "manual" and recent)


def kind_for(pipe: dict, outcome: str) -> str:
    """A finished deploy pipeline gets its own alerts, separate from ordinary pipelines."""
    deploy = is_deploy(pipe)
    if outcome == "success":
        return "deploy_success" if deploy else "pipeline_success"
    return "deploy_failed" if deploy else "pipeline_failed"


def deploy_progress(jobs: list[dict]) -> tuple[int, str, str]:
    """(percent done, current stage, current job). Manual jobs that nobody started do not count."""
    counted = [j for j in jobs if j.get("status") != "manual"]
    done = sum(1 for j in counted if j.get("status") in FINISHED_JOB)
    current = None
    for status in ("running", "pending"):
        current = current or next((j for j in counted if j.get("status") == status), None)
    current = current or next((j for j in counted if j.get("status") not in FINISHED_JOB), None)
    pct = min(99, done * 100 // len(counted)) if counted else 0
    return pct, (current or {}).get("stage", ""), (current or {}).get("name", "")


def parse_time(value: str | None) -> float:
    if not value:
        return time.time()
    return datetime.fromisoformat(value.replace("Z", "+00:00")).timestamp()


def reference_path(item: dict, separator: str) -> str:
    """Project path from references.full ('group/project!12' or 'group/project#34')."""
    full = (item.get("references") or {}).get("full", "")
    return full.rsplit(separator, 1)[0]


def linked_ticket(description: str, project_path: str) -> tuple[str, int]:
    """First ticket reference in an MR description: '#123' or 'group/project#123'."""
    match = TICKET_REF.search(description)
    if not match:
        return "", 0
    return match.group("path") or project_path, int(match.group("iid"))


def forget(watched: dict, keys: list[str]) -> None:
    for key in keys:
        watched.pop(key, None)


def forget_quiet(watched: dict, now: float) -> None:
    """MRs I have not commented on for THREAD_LOOKBACK, with nothing of mine open and no alert up."""
    quiet = [key for key, entry in watched.items()
             if entry.get("open") == 0 and not entry.get("alert") and now - entry.get("seen_at", 0) > THREAD_LOOKBACK]
    forget(watched, quiet)


def is_my_thread(discussion: dict, username: str) -> bool:
    """A resolvable thread I started (not a system note, not a plain comment)."""
    first = (discussion.get("notes") or [{}])[0]
    return bool(first.get("resolvable")) and (first.get("author") or {}).get("username") == username


def last_resolved(notes: list[dict]) -> dict:
    """The most recently resolved of these threads with a known resolver ({} when there is none)."""
    resolved = [n for n in notes if n.get("resolved") and n.get("resolved_by")]
    if not resolved:
        return {}
    return max(resolved, key=lambda n: n.get("resolved_at") or "")


def check_connection(url: str, token: str) -> str:
    """Used by the companion app. Returns a human readable result or raises GitLabError."""
    client = Client(url, token, timeout=10)
    user = client.get("/user")
    version = client.get("/version")
    return f"Ingelogd als {user['username']} · GitLab {version.get('version', '?')}"


class Poller(poller.Poller):
    def __init__(self, store: Store, get_config: Callable[[], dict]) -> None:
        super().__init__(store, get_config)
        self._me: dict | None = None
        self._me_key = ""
        self._project_ids: dict[str, int] = {}
        self._roles: dict[tuple[int, int], tuple[int, float]] = {}
        self._project_labels: dict[int, str] = {}
        self.deploying = False
        self._was_deploying = False

    def run(self, stop: threading.Event) -> None:
        """Everything on the configured interval; while a deploy runs only that deploy every DEPLOY_POLL seconds."""
        next_full = 0.0
        while not stop.is_set():
            interval = max(int(self.get_config()["gitlab"].get("poll_seconds", 45)), 20)
            if time.monotonic() >= next_full:
                self.poll_once()
                next_full = time.monotonic() + interval
            elif self.deploying:
                self.poll_deploys()
            wait = DEPLOY_POLL if self.deploying else max(next_full - time.monotonic(), 1)
            if self.wakeup.wait(wait):
                next_full = 0.0  # asked for a poll now (settings changed, companion button)
            self.wakeup.clear()

    def poll_once(self) -> None:
        cfg = self.get_config()["gitlab"]
        if not cfg.get("url") or not cfg.get("token"):
            self._set_status(configured=False, ok=True, error="")
            return
        self._guarded(cfg, lambda client: self._poll(client, cfg))

    def poll_deploys(self) -> None:
        """Only the running deploys: their progress, and a full poll as soon as one has finished (its alert)."""
        cfg = self.get_config()["gitlab"]
        if not cfg.get("url") or not cfg.get("token"):
            self._set_status(configured=False, ok=True, error="")
            return
        self._guarded(cfg, self._refresh_deploys)

    def _guarded(self, cfg: dict, work: Callable[[Client], None]) -> None:
        try:
            work(Client(cfg["url"], cfg["token"]))
        except GitLabError as exc:
            log.warning("GitLab-poll mislukt: %s", exc)
            self._set_status(configured=True, ok=False, error=str(exc))
        except Exception as exc:  # noqa: BLE001 - the poller thread must survive any unexpected answer
            log.exception("Onverwachte fout bij GitLab-poll")
            self._set_status(configured=True, ok=False, error=f"Onverwachte fout: {exc}")

    def _refresh_deploys(self, client: Client) -> None:
        with self.store.lock:
            known = copy.deepcopy(self.store.data["gitlab"].get("deploys") or [])
        now = time.time()
        for deploy in known:
            pipe = client.get(f"/projects/{deploy['project']}/pipelines/{deploy['pipeline']}")
            if not deploy_active(pipe, now):
                self.poll_once()  # finished: the full poll brings its alert and the remaining deploys
                return
            jobs = client.get(f"/projects/{deploy['project']}/pipelines/{deploy['pipeline']}/jobs", {"per_page": 100})
            deploy["pct"], deploy["stage"], deploy["job"] = deploy_progress(jobs)
        self._store_deploys(known)

    def _store_deploys(self, deploys: list[dict]) -> None:
        with self.store.lock:
            gitlab = self.store.data["gitlab"]
            changed = gitlab.get("deploys", []) != deploys
            gitlab["deploys"] = deploys
        if changed:
            self.store.changed(significant=False)

    def _set_status(self, configured: bool, ok: bool, error: str) -> None:
        """Without a working GitLab a deploy tile would freeze on old progress: it goes away."""
        self.deploying = self._was_deploying = False
        with self.store.lock:
            gitlab = self.store.data["gitlab"]
            changed = (gitlab["configured"], gitlab["ok"]) != (configured, ok) or bool(gitlab.get("deploys"))
            gitlab.update(configured=configured, ok=ok, error=error, deploys=[])
        if changed:
            self.store.changed(significant=False)

    def _user(self, client: Client, cfg: dict) -> dict:
        key = f"{cfg['url']}|{cfg['token'][-6:]}"
        if self._me is None or self._me_key != key:
            self._me = client.get("/user")
            self._me_key = key
            self._project_ids = {}
        return self._me

    def _poll(self, client: Client, cfg: dict) -> None:
        me = self._user(client, cfg)
        now = time.time()
        with self.store.lock:
            seen = copy.deepcopy(self.store.data["gitlab"].get("seen", {}))
        first = not seen.get("initialized") or seen.get("user") != me["username"]
        if first:
            seen = {"user": me["username"]}
        mrs = client.get("/merge_requests", {"scope": "created_by_me", "state": "opened", "per_page": 100})
        new_events, active_keys, summary, listing = self._check_mrs(client, mrs, seen, first, now)
        issue_events = self._check_issues(client, me, seen, first, now)
        thread_events, thread_keys = self._check_threads(client, me, seen, first, now)
        projects = {mr["project_id"] for mr in mrs} | self._extra_projects(client, cfg)
        # Deploys first: one that ends between the two checks is then caught by the pipelines check right after.
        deploys = self._check_deploys(client, projects, me, now)
        pipe_events, recovered = self._check_pipelines(client, projects, me, seen, first, now)
        running = self._check_running(client, projects, me, now)
        self.deploying = bool(deploys) or self._was_deploying  # one more fast round after the last one ends
        self._was_deploying = bool(deploys)
        seen["initialized"] = True
        seen["last_poll"] = now
        self._commit(new_events + issue_events + thread_events + pipe_events, active_keys | thread_keys, recovered,
                     summary, listing, seen, now, deploys, running)

    def _extra_projects(self, client: Client, cfg: dict) -> set[int]:
        ids = set()
        for path in cfg.get("extra_projects", []):
            path = path.strip()
            if not path:
                continue
            if path not in self._project_ids:
                project = client.get(f"/projects/{urllib.parse.quote(path, safe='')}")
                self._project_ids[path] = project["id"]
            ids.add(self._project_ids[path])
        return ids

    def _check_mrs(self, client: Client, mrs: list, seen: dict, first: bool, now: float) -> tuple:
        events: list[dict] = []
        active_keys: set[str] = set()
        summary = {"my_open_mrs": len(mrs), "approved": 0, "changes": 0}
        listing: list[dict] = []
        seen_mrs = seen.setdefault("mrs", {})
        for mr in mrs:
            key = f"{mr['project_id']}-{mr['iid']}"
            prev = seen_mrs.get(key, {})
            info = self._mr_info(client, mr, prev)
            summary["approved"] += int(info["approved"])
            summary["changes"] += int(info["denied"])
            events += self._mr_events(mr, key, prev, info, first, now)
            if info["denied"]:
                active_keys.add(f"mr-{key}-denied-{info['round']}")
            listing.append({"project": info["project"], "path": info["path"], "iid": mr["iid"], "title": mr["title"],
                            "ticket": info["ticket"], "url": mr.get("web_url", ""),
                            "status": "denied" if info["denied"] else "approved" if info["approved"] else "open"})
            seen_mrs[key] = {"given": info["given"], "approved": info["approved"], "denied": info["denied"],
                             "round": info["round"]}
        for key in set(seen_mrs) - {f"{mr['project_id']}-{mr['iid']}" for mr in mrs}:
            del seen_mrs[key]
        return events, active_keys, summary, listing

    def _mr_info(self, client: Client, mr: dict, prev: dict) -> dict:
        approvals = client.get(f"/projects/{mr['project_id']}/merge_requests/{mr['iid']}/approvals")
        given = len(approvals.get("approved_by", []))
        project_path = reference_path(mr, "!")
        ticket_path, ticket = linked_ticket(mr.get("description") or "", project_path)
        labels = set(mr.get("labels", [])) | self._ticket_labels(client, ticket_path, ticket)
        denied = LABEL_DENIED in labels
        return {
            "given": given,
            "left": approvals.get("approvals_left", 0) or 0,
            "approved": not denied and ((bool(approvals.get("approved")) and given > 0) or LABEL_APPROVED in labels),
            "denied": denied,
            "round": prev.get("round", 0) + int(denied and not prev.get("denied")),
            "project": project_name(project_path),
            "path": project_path,
            "ticket": ticket,
        }

    @staticmethod
    def _ticket_labels(client: Client, path: str, iid: int) -> set[str]:
        if not path or not iid:
            return set()
        try:
            issue = client.get(f"/projects/{urllib.parse.quote(path, safe='')}/issues/{iid}")
        except GitLabError as exc:
            log.info("Ticket %s#%s niet op te halen: %s", path, iid, exc)
            return set()
        return set(issue.get("labels", []))

    def _mr_events(self, mr: dict, key: str, prev: dict, info: dict, first: bool, now: float) -> list[dict]:
        if first or "approved" not in prev:
            return []  # first sight of this MR (or of the stored format): baseline only
        events = []
        ticket = f" · #{info['ticket']}" if info["ticket"] else ""
        body = f"{info['project']}{ticket} · !{mr['iid']}\n{mr['title']}"
        fields = {"path": info["path"], "iid": mr["iid"], "title": mr["title"], "ticket": info["ticket"],
                  "approvals": self._approval_text(info), "url": mr.get("web_url", "")}
        newly_approved = info["approved"] and (not prev.get("approved") or info["given"] > prev.get("given", 0))
        if newly_approved:
            events.append({
                "id": f"mr-{key}-approved-{info['given']}-{info['round']}", "kind": "mr_approved", "body": body,
                "at": now, "active": True,
                "mergeable": mr.get("detailed_merge_status") == "mergeable", **fields,
            })
        if info["denied"] and not prev.get("denied"):
            events.append({
                "id": f"mr-{key}-denied-{info['round']}", "kind": "mr_changes_requested", "body": body,
                "at": now, "active": True, **fields,
            })
        return events

    @staticmethod
    def _approval_text(info: dict) -> str:
        """'2/2' approvals, or '' when only the label approved it."""
        if info["given"] == 0:
            return ""
        return f"{info['given']}/{info['given'] + info['left']}"

    def _check_threads(self, client: Client, me: dict, seen: dict, first: bool,
                       now: float) -> tuple[list[dict], set[str]]:
        """Open MRs where I started threads: an alert once someone else resolves the last of them."""
        watched = seen.setdefault("threads", {})
        for pid, iid in self._commented_mrs(client, now):
            watched.setdefault(f"{pid}-{iid}", {"project": pid, "iid": iid})["seen_at"] = now
        forget_quiet(watched, now)
        by_project: dict[int, list[str]] = {}
        for key, entry in watched.items():
            by_project.setdefault(entry["project"], []).append(key)
        events: list[dict] = []
        for pid, keys in by_project.items():
            events += self._project_threads(client, me, pid, keys, watched, first, now)
        return events, {entry["alert"] for entry in watched.values() if entry.get("alert")}

    def _project_threads(self, client: Client, me: dict, pid: int, keys: list[str], watched: dict, first: bool,
                         now: float) -> list[dict]:
        try:
            mrs = {mr["iid"]: mr for mr in self._open_mrs(client, pid, [watched[key]["iid"] for key in keys])}
            events: list[dict] = []
            for key in keys:
                events += self._mr_threads(client, me, mrs.get(watched[key]["iid"]), key, watched, first, now)
            return events
        except GitLabError as exc:
            log.info("Threads in project %s niet op te halen: %s", pid, exc)
            forget(watched, keys if exc.status in GONE else [])
            return []

    def _mr_threads(self, client: Client, me: dict, mr: dict | None, key: str, watched: dict, first: bool,
                    now: float) -> list[dict]:
        if mr is None:
            forget(watched, [key])  # merged, closed or gone
            return []
        return self._thread_events(client, me, mr, key, watched[key], first, now)

    @staticmethod
    def _commented_mrs(client: Client, now: float) -> set[tuple[int, int]]:
        after = datetime.fromtimestamp(now - THREAD_LOOKBACK).date().isoformat()
        notes = client.get_all("/events", {"action": "commented", "after": after})
        return {(e["project_id"], e["note"]["noteable_iid"]) for e in notes
                if (e.get("note") or {}).get("noteable_type") == "MergeRequest" and e["note"].get("noteable_iid")}

    @staticmethod
    def _open_mrs(client: Client, pid: int, iids: list[int]) -> list[dict]:
        mrs: list[dict] = []
        for start in range(0, len(iids), PAGE_SIZE):
            chunk = [("iids[]", str(iid)) for iid in iids[start:start + PAGE_SIZE]]
            mrs += client.get(f"/projects/{pid}/merge_requests", [("state", "opened"), ("per_page", PAGE_SIZE)] + chunk)
        return mrs

    def _thread_events(self, client: Client, me: dict, mr: dict, key: str, entry: dict, first: bool,
                       now: float) -> list[dict]:
        """Counts my unresolved threads; an event when that drops to zero and I did not resolve the last one."""
        quiet = entry.get("open") == 0 and not entry.get("alert")
        if quiet and entry.get("updated") == mr.get("updated_at"):
            return []  # nothing open of mine, no alert up and the MR did not change: no need to fetch its threads
        entry["updated"] = mr.get("updated_at")
        discussions = client.get_all(f"/projects/{mr['project_id']}/merge_requests/{mr['iid']}/discussions", {})
        mine = [d["notes"][0] for d in discussions if is_my_thread(d, me["username"])]
        before = entry.get("open")
        entry["open"] = sum(1 for note in mine if not note.get("resolved"))
        if entry["open"]:
            entry.pop("alert", None)  # one of mine is open again: the alert goes
        if first or not before or entry["open"] or not mine:
            return []
        last = last_resolved(mine)
        resolver = last.get("resolved_by") or {}
        if resolver.get("username", "") in ("", me["username"]):
            return []  # I closed the last one myself: nothing to look at
        # The id holds the moment, so the same MR resolved again later (or watched again) is a new alert.
        entry["alert"] = f"threads-{key}-{last.get('resolved_at', '')}"
        project_path = reference_path(mr, "!")
        _ticket_path, ticket = linked_ticket(mr.get("description") or "", project_path)
        senor = resolver.get("username") == SENOR_CODE
        return [{
            "id": entry["alert"], "kind": "senor_resolved" if senor else "threads_resolved",
            "body": f"{project_name(project_path)} · !{mr['iid']}\n{mr['title']}", "at": now, "active": True,
            "path": project_path, "iid": mr["iid"], "title": mr["title"], "ticket": ticket,
            "threads": len(mine), "by": resolver.get("name", ""), "url": mr.get("web_url", ""),
        }]

    def _check_issues(self, client: Client, me: dict, seen: dict, first: bool, now: float) -> list[dict]:
        """Comments by clients (role below Developer) on open tickets assigned to me."""
        events: list[dict] = []
        seen_issues = seen.setdefault("issues", {})
        issues = client.get("/issues", {"scope": "assigned_to_me", "state": "opened", "per_page": 100})
        for issue in issues:
            key = f"{issue['project_id']}-{issue['iid']}"
            prev = seen_issues.get(key, {})
            if not first and prev.get("updated_at") == issue["updated_at"]:
                continue
            notes = client.get(f"/projects/{issue['project_id']}/issues/{issue['iid']}/notes",
                               {"sort": "desc", "order_by": "created_at", "per_page": 50})
            newest = max((n["id"] for n in notes), default=prev.get("note_id", 0))
            if not first and key in seen_issues:
                fresh = [n for n in notes if n["id"] > prev.get("note_id", 0) and not n.get("system")
                         and n["author"]["id"] != me["id"]]
                events += self._client_comments(client, issue, fresh, now)
            seen_issues[key] = {"updated_at": issue["updated_at"], "note_id": newest}
        for key in set(seen_issues) - {f"{i['project_id']}-{i['iid']}" for i in issues}:
            del seen_issues[key]
        return events

    def _client_comments(self, client: Client, issue: dict, notes: list[dict], now: float) -> list[dict]:
        authors = [n["author"] for n in reversed(notes) if self._is_client(client, issue["project_id"], n["author"]["id"])]
        if not authors:
            return []
        names = list(dict.fromkeys(a.get("name") or a["username"] for a in authors))
        path = reference_path(issue, "#")
        project = project_name(path)
        count = len(authors)
        return [{
            "id": f"issue-{issue['project_id']}-{issue['iid']}-{max(n['id'] for n in notes)}", "kind": "client_comment",
            "body": f"{project} · #{issue['iid']} · {', '.join(names)}\n{issue['title']}",
            "at": now, "active": True,
            "path": path, "iid": issue["iid"], "title": issue["title"], "names": names,
            "url": f"{issue.get('web_url', '')}#note_{max(n['id'] for n in notes)}" if issue.get("web_url") else "",
        }]

    def _is_client(self, client: Client, project_id: int, user_id: int) -> bool:
        key = (project_id, user_id)
        cached = self._roles.get(key)
        if cached is None or time.time() - cached[1] > ROLE_CACHE_SECONDS:
            try:
                level = client.get(f"/projects/{project_id}/members/all/{user_id}").get("access_level", 0)
            except GitLabError as exc:
                if exc.status != 404:
                    raise  # unknown role: better no alert than a colleague shown as client
                level = 0  # not a member: someone from outside the team
            cached = self._roles[key] = (level, time.time())
        return cached[0] < DEVELOPER_ACCESS

    def _check_pipelines(self, client: Client, projects: set[int], me: dict, seen: dict, first: bool, now: float) -> tuple:
        events: list[dict] = []
        recovered: set[tuple[int, str, int]] = set()
        seen_pipes = seen.setdefault("pipes", {})
        since = seen.get("last_poll", now - FIRST_POLL_WINDOW) - 120
        for pid in projects:
            params = {
                "username": me["username"], "per_page": 20, "order_by": "id", "sort": "asc",
                "updated_after": datetime.fromtimestamp(since).astimezone().isoformat(),
            }
            for pipe in client.get(f"/projects/{pid}/pipelines", params):
                pipe_key = f"{pid}-{pipe['id']}"
                if seen_pipes.get(pipe_key) == pipe["status"]:
                    continue
                seen_pipes[pipe_key] = pipe["status"]
                self._remember_today(seen, pipe_key, pipe, self._project_path(client, pid), now)
                if pipe["status"] == "success":
                    recovered.add((pid, pipe["ref"], pipe["id"]))
                if pipe["status"] == "success" and not first:
                    events.append(self._success_event(client, pid, pipe))
                if pipe["status"] == "failed":
                    events.append(self._pipeline_event(client, pid, pipe))
        if len(seen_pipes) > 500:
            for key in sorted(seen_pipes, key=lambda k: int(k.split("-")[1]))[:-300]:
                del seen_pipes[key]
        return events, recovered

    @staticmethod
    def _remember_today(seen: dict, pipe_key: str, pipe: dict, path: str, now: float) -> None:
        """Today's pipelines of mine: 'x/y groen vandaag' on the overview and the pipeline screen."""
        today = datetime.fromtimestamp(now).date().isoformat()
        day = seen.get("today", {})
        if day.get("date") != today:
            day = seen["today"] = {"date": today, "pipes": {}}
        day["pipes"][pipe_key] = {"status": pipe["status"], "ref": pipe.get("ref", ""), "path": path,
                                  "at": parse_time(pipe.get("updated_at")) or now, "url": pipe.get("web_url", "")}

    def _check_deploys(self, client: Client, projects: set[int], me: dict, now: float) -> list[dict]:
        """My deploys that are underway, with their progress from the jobs: one pipelines call per project."""
        deploys = []
        for pid in projects:
            params = {"username": me["username"], "order_by": "id", "sort": "desc", "per_page": 10}
            for pipe in client.get(f"/projects/{pid}/pipelines", params):
                if not (is_deploy(pipe) and deploy_active(pipe, now)):
                    continue
                jobs = client.get(f"/projects/{pid}/pipelines/{pipe['id']}/jobs", {"per_page": 100})
                pct, stage, job = deploy_progress(jobs)
                deploys.append({"id": f"deploy-{pid}-{pipe['id']}", "project": pid, "pipeline": pipe["id"],
                                "path": self._project_path(client, pid), "ref": pipe["ref"], "pct": pct,
                                "stage": stage, "job": job, "url": pipe.get("web_url", ""),
                                "started": parse_time(pipe.get("created_at"))})
        return sorted(deploys, key=lambda d: d["started"])

    def _check_running(self, client: Client, projects: set[int], me: dict, now: float) -> list[dict]:
        """Pipelines running now on my projects, mine and my colleagues', with their progress from the jobs."""
        running = []
        recent = datetime.fromtimestamp(now - RUNNING_STALE).astimezone().isoformat()
        for pid in projects:
            params = {"status": "running", "updated_after": recent, "order_by": "id", "sort": "desc",
                      "per_page": RUNNING_PER_PROJECT}
            for pipe in client.get(f"/projects/{pid}/pipelines", params):
                jobs = client.get(f"/projects/{pid}/pipelines/{pipe['id']}/jobs", {"per_page": 100})
                pct, stage, _job = deploy_progress(jobs)
                user = next((j["user"] for j in jobs if j.get("user")), {})  # who started it
                running.append({"id": f"{pid}-{pipe['id']}", "path": self._project_path(client, pid),
                                "ref": pipe["ref"], "pct": pct, "stage": stage, "by": user.get("name", ""),
                                "mine": user.get("username") == me["username"], "url": pipe.get("web_url", ""),
                                "started": parse_time(pipe.get("created_at"))})
        return sorted(running, key=lambda r: r["started"])

    def _success_event(self, client: Client, pid: int, pipe: dict) -> dict:
        path = self._project_path(client, pid)
        return {
            "id": f"pipeok-{pid}-{pipe['id']}", "kind": kind_for(pipe, "success"),
            "body": f"{project_name(path)}\n{pipe['ref']}",
            "path": path, "ref": pipe["ref"], "url": pipe.get("web_url", ""),
            "at": parse_time(pipe.get("updated_at")) or time.time(), "active": True,
        }

    def _project_path(self, client: Client, pid: int) -> str:
        if pid not in self._project_labels:
            self._project_labels[pid] = client.get(f"/projects/{pid}")["path_with_namespace"]
        return self._project_labels[pid]

    def _pipeline_event(self, client: Client, pid: int, pipe: dict) -> dict:
        jobs = client.get(f"/projects/{pid}/pipelines/{pipe['id']}/jobs", [("scope[]", "failed")])
        failed = f"{pipe['ref']} · job {jobs[0]['name']} faalt in {jobs[0]['stage']}" if jobs else f"{pipe['ref']} faalt"
        path = self._project_path(client, pid)
        body = f"{project_name(path)}\n{failed}"
        return {
            "id": f"pipe-{pid}-{pipe['id']}", "kind": kind_for(pipe, "failed"), "body": body,
            "project": pid, "ref": pipe["ref"], "pipeline": pipe["id"], "path": path,
            "job": jobs[0]["name"] if jobs else "",
            "url": jobs[0].get("web_url", "") if jobs else pipe.get("web_url", ""),
            "at": parse_time(pipe.get("updated_at")), "active": True,
        }

    def _commit(self, new_events: list[dict], active_changes: set[str], recovered: set, summary: dict,
                listing: list[dict], seen: dict, now: float, deploys: list[dict], running: list[dict]) -> None:
        with self.store.lock:
            gitlab = self.store.data["gitlab"]
            gitlab["seen"] = seen
            events = {e["id"]: e for e in gitlab["events"]}
            before = {e["id"]: e["active"] for e in events.values()}
            for event in new_events:
                events.setdefault(event["id"], event)
            for event in events.values():
                self._update_active(event, active_changes, recovered, now)
            gitlab["events"] = [e for e in events.values() if e["active"] or now - e["at"] < EVENT_RETENTION]
            summary["pipelines_failed"] = sum(
                1 for e in gitlab["events"] if e["kind"] in FAILED_KINDS and e["active"])
            day = seen.get("today", {})
            current = day.get("date") == datetime.fromtimestamp(now).date().isoformat()
            today = [p["status"] if isinstance(p, dict) else p for p in day.get("pipes", {}).values()] if current else []
            summary["pipelines_today"] = sum(1 for status in today if status in ("success", "failed"))
            summary["pipelines_ok"] = today.count("success")
            pipes = [p for p in day.get("pipes", {}).values() if isinstance(p, dict)] if current else []
            after = {e["id"]: e["active"] for e in gitlab["events"]}
            changed = (before != after or gitlab["summary"] != summary or gitlab.get("mrs") != listing
                       or gitlab.get("pipes") != pipes or gitlab.get("deploys", []) != deploys
                       or gitlab.get("running", []) != running or not gitlab["ok"])
            gitlab.update(summary=summary, mrs=listing, pipes=pipes, deploys=deploys, running=running, configured=True,
                          ok=True, error="", last_poll=now)
        if changed:
            self.store.changed(significant=before != after)

    @staticmethod
    def _update_active(event: dict, active_changes: set[str], recovered: set, now: float) -> None:
        if not event["active"]:
            return
        if event["kind"] == "client_comment":
            event["active"] = now - event["at"] < CLIENT_COMMENT_SECONDS
        if event["kind"] == "mr_changes_requested" or event["kind"] in THREAD_KINDS:
            event["active"] = event["id"] in active_changes
        if event["kind"] not in FAILED_KINDS:
            return
        for pid, ref, pipeline_id in recovered:
            if (pid, ref) == (event["project"], event["ref"]) and pipeline_id > event["pipeline"]:
                event["active"] = False
