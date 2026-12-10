"""The working day: when it began (the first Claude prompt of the day), what it held, and the time since the last break.

Breaks come from GNOME's idle monitor (keyboard and mouse): BREAK_GAP without input, a locked screen or a sleeping
laptop all count as a break.
"""

from __future__ import annotations

import logging
from collections.abc import Callable
from datetime import datetime

from gi.repository import Gio, GLib

from . import level
from .store import Store

log = logging.getLogger("bliep.workday")

BREAK_GAP = 10 * 60
LONG_STRETCH = 90 * 60  # a break after this much work earns XP; Bliep yawns from here
CHECK_EVERY = 30
IDLE_TIMEOUT_MS = 2000


def today(now: float) -> str:
    return datetime.fromtimestamp(now).date().isoformat()


def _day(state: dict, now: float) -> dict:
    """Today's record, started afresh on a new date. Caller holds the lock."""
    day = state.get("day") or {}
    if day.get("date") != today(now):
        day = {"date": today(now), "start": 0, "sessions": [], "files": []}
        state["day"] = day
    return day


def note_prompt(state: dict, sid: str, now: float, work_start: str) -> None:
    """A prompt to Claude: the first one of the day from work_start (HH:MM) on starts the working day.

    Caller holds the lock."""
    day = _day(state, now)
    if not day["start"] and f"{datetime.fromtimestamp(now):%H:%M}" >= work_start:
        day["start"] = now
    if sid not in day["sessions"]:
        day["sessions"].append(sid)


def note_file(state: dict, path: str, now: float) -> None:
    """Claude changed a file; each file counts once a day. Caller holds the lock."""
    files = _day(state, now)["files"]
    if path not in files:
        files.append(path)


def next_streak(streak: dict, idle: float, now: float) -> dict:
    """{"since": start of the current stretch of work (0 = on a break), "seen": last check, "idle": its idle time}."""
    elapsed = now - streak.get("seen", 0)
    # A break that ended between two checks: the idle time then plus the time since, minus the idle time now.
    rested = streak.get("idle", 0) + elapsed - idle
    since = streak.get("since", 0)
    if idle >= BREAK_GAP:
        since = 0
    elif elapsed >= BREAK_GAP or rested >= BREAK_GAP or not since:  # bridge stopped or laptop asleep, or a break
        since = now - idle
    return {"since": since, "seen": now, "idle": idle}


def work_streak(state: dict, now: float) -> float:
    """Seconds worked since the last break; 0 on a break, or when nobody checked for a while (no idle monitor)."""
    streak = state.get("streak") or {}
    if not streak.get("since") or now - streak.get("seen", 0) >= BREAK_GAP:
        return 0.0
    return now - streak["since"]


def check(store: Store, idle: float, now: float) -> None:
    with store.lock:
        before = store.data.get("streak") or {}
        after = next_streak(before, idle, now)
        store.data["streak"] = after
        ended = before.get("since") and before["since"] != after["since"]
        earned = ended and before.get("seen", 0) - before["since"] >= LONG_STRETCH
        leveled = earned and level.award(store.data, f"break-{int(before['since'])}", "break", now)
    if before.get("since") != after["since"]:
        store.changed(significant=bool(leveled))


class IdleMonitor:
    """Seconds since the last keyboard or mouse input, from GNOME Mutter over the session bus, asked without blocking
    the main loop. A failed call leaves the streak alone: it goes stale on its own when the monitor stays away."""

    def __init__(self) -> None:
        self.bus: Gio.DBusConnection | None = None
        self.failed = False

    def ask(self, on_idle: Callable[[float], None]) -> None:
        try:
            self.bus = self.bus or Gio.bus_get_sync(Gio.BusType.SESSION, None)
        except GLib.Error as exc:
            self._fail(exc)
            return
        self.bus.call(
            "org.gnome.Mutter.IdleMonitor", "/org/gnome/Mutter/IdleMonitor/Core", "org.gnome.Mutter.IdleMonitor",
            "GetIdletime", None, GLib.VariantType("(t)"), Gio.DBusCallFlags.NONE, IDLE_TIMEOUT_MS, None,
            self._done, on_idle)

    def _done(self, bus: Gio.DBusConnection, result: Gio.AsyncResult, on_idle: Callable[[float], None]) -> None:
        try:
            idle = bus.call_finish(result).unpack()[0] / 1000
        except GLib.Error as exc:
            self._fail(exc)
            return
        if self.failed:
            log.info("Idle-tijd weer beschikbaar")
        self.failed = False
        on_idle(idle)

    def _fail(self, exc: GLib.Error) -> None:
        if not self.failed:
            log.warning("Idle-tijd niet beschikbaar, geen pauzetips: %s", exc.message)
        self.failed = True
        self.bus = None  # a closed connection (logged out) is not reused
