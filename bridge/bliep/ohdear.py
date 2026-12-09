"""Uptime of the sites monitored in Oh Dear (https://ohdear.app/api, token in .env as OHDEAR_TOKEN).

One call per poll: GET /monitors, page by page. A monitor is down when its enabled uptime check has
latest_run_result "failed" and is not snoozed. The bridge only tracks down and back up again.
"""

from __future__ import annotations

import http.client
import json
import logging
import threading
import time
import urllib.error
import urllib.request
from collections.abc import Callable

from .store import Store

log = logging.getLogger("bliep.ohdear")

API_URL = "https://ohdear.app/api/monitors"
POLL_SECONDS = 60  # Oh Dear checks uptime every minute
RETRY_SECONDS = 120
TIMEOUT = 20
MAX_PAGES = 20
UP_KEPT = 10 * 60  # how long a "back up" stays in the state for its alert


def fetch(token: str) -> list[dict]:
    monitors: list[dict] = []
    url = API_URL
    for _ in range(MAX_PAGES):
        request = urllib.request.Request(url, headers={"Authorization": f"Bearer {token}", "Accept": "application/json",
                                                       "User-Agent": "bliep-bridge"})
        with urllib.request.urlopen(request, timeout=TIMEOUT) as response:
            page = json.loads(response.read())
        monitors += page.get("data") or []
        url = (page.get("links") or {}).get("next")
        if not url:
            break
    return monitors


def is_down(monitor: dict) -> bool:
    uptime = next((c for c in monitor.get("checks") or [] if c.get("type") == "uptime"), None)
    if not uptime or not uptime.get("enabled", True) or uptime.get("active_snooze"):
        return False
    return uptime.get("latest_run_result") == "failed"


def update(previous: dict, monitors: list[dict], now: float) -> dict:
    """New {"down": {id: site}, "up": {id: site}} from the monitors and the previous state."""
    was_down = previous.get("down") or {}
    down, up = {}, {k: v for k, v in (previous.get("up") or {}).items() if now - v["at"] < UP_KEPT}
    for monitor in monitors:
        key = str(monitor.get("id"))
        site = {"label": monitor.get("label") or monitor.get("sort_url") or monitor.get("url", ""),
                "url": monitor.get("url", "")}
        if is_down(monitor):
            down[key] = {**site, "since": (was_down.get(key) or {}).get("since", now)}
            up.pop(key, None)
            continue
        if key in was_down:
            up[key] = {**site, "at": now, "since": was_down[key]["since"]}
    return {"down": down, "up": up}


class Poller:
    def __init__(self, store: Store, get_config: Callable[[], dict]) -> None:
        self.store = store
        self.get_config = get_config
        self.wakeup = threading.Event()

    def run(self, stop: threading.Event) -> None:
        while not stop.is_set():
            ok = self.poll_once()
            self.wakeup.wait(POLL_SECONDS if ok else RETRY_SECONDS)
            self.wakeup.clear()

    def poll_once(self) -> bool:
        cfg = self.get_config()["ohdear"]
        if not cfg.get("token") or not cfg.get("enabled", True):
            self._store({"configured": False, "ok": True, "error": "", "down": {}, "up": {}, "sites": 0})
            return True
        try:
            monitors = fetch(cfg["token"])
        except (urllib.error.URLError, OSError, http.client.HTTPException, ValueError) as exc:
            log.warning("Oh Dear ophalen mislukt: %s", exc)
            with self.store.lock:
                self.store.data["ohdear"] = {**self.store.data.get("ohdear", {}), "ok": False,
                                             "error": str(exc), "configured": True}
            return False
        with self.store.lock:
            previous = self.store.data.get("ohdear", {})
        fresh = update(previous, monitors, time.time())
        self._store({"configured": True, "ok": True, "error": "", "sites": len(monitors), **fresh})
        return True

    def _store(self, fresh: dict) -> None:
        with self.store.lock:
            before = self.store.data.get("ohdear", {})
            changed = (before.get("down"), before.get("up")) != (fresh["down"], fresh["up"])
            self.store.data["ohdear"] = fresh
        if changed:
            self.store.changed(significant=True)
