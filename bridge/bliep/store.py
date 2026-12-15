"""In-memory state of the bridge, persisted to a JSON file so a restart keeps acks and baselines."""

from __future__ import annotations

import copy
import json
import threading
import time
from collections.abc import Callable
from pathlib import Path

from . import config

ACK_TTL = 7 * 24 * 3600


def empty_state() -> dict:
    return {
        "sessions": {},
        "usage": {},
        "gitlab": {
            "configured": False,
            "ok": True,
            "error": "",
            "last_poll": 0,
            "events": [],
            "summary": {"my_open_mrs": 0, "approved": 0, "changes": 0, "pipelines_failed": 0},
            "seen": {},
        },
        "weather": {},
        "calendar": {"ok": True, "error": "", "events": []},
        "ohdear": {"down": {}, "up": {}},
        "toasts": [],
        "acked": {},
        "snoozed": {},  # alert id -> until when it stays away (a swipe down on the board)
        "last_change": time.time(),
        "last_touch": 0,
    }


class Store:
    def __init__(self, path: Path | None = None) -> None:
        self.path = path or (config.STATE_DIR / "state.json")
        self.lock = threading.RLock()
        self.data = empty_state()
        self._listeners: list[Callable[[], None]] = []
        self._load()

    def _load(self) -> None:
        try:
            stored = json.loads(self.path.read_text())
        except (OSError, ValueError):
            return
        base = empty_state()
        base.update({k: v for k, v in stored.items() if k in base})
        base["gitlab"] = {**empty_state()["gitlab"], **stored.get("gitlab", {})}
        self.data = base

    def save(self) -> None:
        with self.lock:
            now = time.time()
            self.data["acked"] = {k: v for k, v in self.data["acked"].items() if now - v < ACK_TTL}
            self.data["snoozed"] = {k: v for k, v in self.data["snoozed"].items() if v > now}
            payload = json.dumps(self.data, ensure_ascii=False)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(payload)
        tmp.replace(self.path)

    def snapshot(self) -> dict:
        with self.lock:
            return copy.deepcopy(self.data)

    def on_change(self, callback: Callable[[], None]) -> None:
        self._listeners.append(callback)

    def changed(self, significant: bool = True) -> None:
        """Call after a mutation. A significant change resets the idle timer."""
        if significant:
            with self.lock:
                self.data["last_change"] = time.time()
        for callback in self._listeners:
            callback()

    def ack(self, event_id: str) -> None:
        if not event_id:
            return
        with self.lock:
            for part in event_id.split("|"):  # one alert can stand for several sessions
                self.data["acked"][part] = time.time()
        self.changed()

    def snooze(self, event_id: str, until: float) -> None:
        if not event_id:
            return
        with self.lock:
            self.data["snoozed"][event_id] = until
        self.changed()

    def is_acked(self, event_id: str) -> bool:
        with self.lock:
            return bool(event_id) and all(part in self.data["acked"] for part in event_id.split("|"))

    def touch(self) -> None:
        with self.lock:
            self.data["last_touch"] = time.time()
        self.changed()
