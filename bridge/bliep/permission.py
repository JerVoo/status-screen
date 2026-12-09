"""Answers Claude Code permission prompts from the board.

The PermissionRequest hook (claude-hooks/bliep-hook.sh permission) posts the request here and waits for the answer.
Claude Code shows its own prompt in the terminal at the same time: whichever answers first wins. A swipe right on the
board allows, a swipe left denies. When the session moves on (answered in the terminal, interrupted, closed) the
request ends without an answer, so the hook stops right away.
"""

from __future__ import annotations

import itertools
import logging
import threading
import time
from collections.abc import Callable

from . import claude
from .store import Store

log = logging.getLogger("bliep.permission")

WAIT_SECONDS = 570  # below the hook's curl limit (590 s) and the hook timeout in settings.json (600 s)
CHECK_EVERY = 1.0
NOT_ON_BOARD = {"AskUserQuestion", "ExitPlanMode"}  # more than yes or no: answered in the terminal only
DENY_MESSAGE = "De gebruiker heeft dit afgewezen op het Bliep-bordje."


def decision(allow: bool) -> dict:
    """The hook output Claude Code reads for a PermissionRequest."""
    answer = {"behavior": "allow"} if allow else {"behavior": "deny", "message": DENY_MESSAGE}
    return {"hookSpecificOutput": {"hookEventName": "PermissionRequest", "decision": answer}}


class Permissions:
    """Open requests by id. Every request gets its own id, so an answer never reaches an older or newer one."""

    def __init__(self, store: Store, work_start: Callable[[], str]) -> None:
        self.store = store
        self.work_start = work_start
        self.changed = threading.Condition()
        self.waiting: set[str] = set()
        self.answers: dict[str, bool | None] = {}  # None: ended without an answer (a newer request took over)
        self.count = itertools.count(1)
        with store.lock:  # left by a previous run: no hook waits for those any more
            for session in store.data["sessions"].values():
                session.pop("permission", None)

    def request(self, payload: dict, wait: float = WAIT_SECONDS) -> dict:
        """Called on an HTTP thread by the hook: blocks until the board answers, or returns {} for no answer."""
        claude.handle_event(self.store, payload, work_start=self.work_start())
        sid = str(payload.get("session_id") or "")
        if not sid or payload.get("agent_id") or payload.get("tool_name") in NOT_ON_BOARD:
            return {}
        key = self._open(sid)
        if not key:
            return {}
        try:
            allow = self._wait(key, sid, wait)
        finally:
            self._close(key, sid)
        if allow is None:
            return {}
        claude.answered(self.store, sid, time.time())
        log.info("Toestemming %s op het bordje", "gegeven" if allow else "geweigerd")
        return decision(allow)

    def answer(self, key: str, allow: bool) -> bool:
        """A swipe on the board; False when nothing waits for this alert (any more)."""
        with self.changed:
            if key not in self.waiting or key in self.answers:
                return False
            self.answers[key] = allow
            self.changed.notify_all()
        return True

    def _open(self, sid: str) -> str:
        key = f"pm-{sid[:8]}-{next(self.count)}"
        with self.store.lock:
            session = self.store.data["sessions"].get(sid)
            if not session or session.get("status") != "waiting":
                return ""
            older = session.get("permission")
            session["permission"] = key
        with self.changed:
            self.waiting.add(key)
            if older in self.waiting:  # its prompt was closed in the terminal without a tool run: stop that wait
                self.answers.setdefault(older, None)
                self.changed.notify_all()
        self.store.changed(significant=False)
        return key

    def _wait(self, key: str, sid: str, wait: float) -> bool | None:
        deadline = time.monotonic() + wait
        with self.changed:
            while time.monotonic() < deadline:
                if key in self.answers:
                    return self.answers[key]
                if not self._still_asking(key, sid):
                    return None
                self.changed.wait(min(CHECK_EVERY, max(0.0, deadline - time.monotonic())))
        return None

    def _still_asking(self, key: str, sid: str) -> bool:
        with self.store.lock:
            session = self.store.data["sessions"].get(sid)
            return bool(session) and session.get("status") == "waiting" and session.get("permission") == key

    def _close(self, key: str, sid: str) -> None:
        with self.changed:
            self.waiting.discard(key)
            self.answers.pop(key, None)
        with self.store.lock:
            session = self.store.data["sessions"].get(sid)
            if session and session.get("permission") == key:
                session.pop("permission")
        self.store.changed(significant=False)
