"""Upcoming appointments from a calendar's secret iCal address (Google Calendar: "Geheim adres in iCal-indeling").

Only what the board needs: timed events of the next hours with title, start, end and Google Meet link. Recurring
events are expanded (python3-dateutil), with their exceptions (EXDATE) and moved or changed instances
(RECURRENCE-ID). All-day and cancelled events are left out.
"""

from __future__ import annotations

import http.client
import logging
import re
import threading
import time
import urllib.error
import urllib.request
from collections.abc import Callable
from datetime import date, datetime, timedelta, timezone
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from dateutil.rrule import rrulestr

from .store import Store

log = logging.getLogger("bliep.agenda")

POLL_SECONDS = 5 * 60
RETRY_SECONDS = 60
TIMEOUT = 20
AHEAD = 36 * 3600
BEHIND = 3600
MEET = re.compile(r"https://meet\.google\.com/[a-z]{3}-[a-z]{4}-[a-z]{3}")
DURATION = re.compile(r"P(?:(\d+)W)?(?:(\d+)D)?(?:T(?:(\d+)H)?(?:(\d+)M)?(?:(\d+)S)?)?")


def fetch(url: str) -> str:
    request = urllib.request.Request(url, headers={"User-Agent": "bliep-bridge"})
    with urllib.request.urlopen(request, timeout=TIMEOUT) as response:
        return response.read().decode("utf-8", errors="replace")


def _unfold(text: str) -> list[str]:
    """RFC 5545 lines: a line that starts with a space or tab continues the previous one."""
    lines: list[str] = []
    for raw in text.replace("\r\n", "\n").split("\n"):
        if raw[:1] in (" ", "\t") and lines:
            lines[-1] += raw[1:]
            continue
        lines.append(raw)
    return lines


def _unescape(value: str) -> str:
    return value.replace("\\n", "\n").replace("\\N", "\n").replace("\\,", ",").replace("\\;", ";").replace("\\\\", "\\")


def _split(line: str) -> tuple[str, dict[str, str], str]:
    """'DTSTART;TZID=Europe/Amsterdam:20261209T090000' -> ('DTSTART', {'TZID': ...}, '20261209T090000')."""
    head, _, value = line.partition(":")
    name, *params = head.split(";")
    return name.upper(), dict(p.split("=", 1) for p in params if "=" in p), value


def _zone(name: str | None, local: ZoneInfo) -> ZoneInfo:
    try:
        return ZoneInfo(name) if name else local
    except (ZoneInfoNotFoundError, ValueError):
        return local


def _moment(value: str, params: dict[str, str], local: ZoneInfo) -> datetime | date:
    """A date (all-day) or an aware datetime."""
    if params.get("VALUE") == "DATE" or len(value) == 8:
        return datetime.strptime(value[:8], "%Y%m%d").date()
    stamp = datetime.strptime(value.rstrip("Z")[:15], "%Y%m%dT%H%M%S")
    if value.endswith("Z"):
        return stamp.replace(tzinfo=timezone.utc)
    return stamp.replace(tzinfo=_zone(params.get("TZID"), local))


def _duration(value: str) -> timedelta:
    match = DURATION.fullmatch(value.lstrip("+"))
    if not match:
        return timedelta(hours=1)
    weeks, days, hours, minutes, seconds = (int(g or 0) for g in match.groups())
    return timedelta(weeks=weeks, days=days, hours=hours, minutes=minutes, seconds=seconds)


def parse_events(text: str, local: ZoneInfo) -> list[dict]:
    """The raw VEVENTs: uid, title, start, end (aware datetimes or dates), rrule, exdates, recurrence_id, meet."""
    events, current = [], None
    for line in _unfold(text):
        if line == "BEGIN:VEVENT":
            current = {"exdates": [], "rrule": "", "status": "", "meet": "", "title": "", "duration": None}
            continue
        if line == "END:VEVENT" and current is not None:
            events.append(current)
            current = None
            continue
        if current is None or ":" not in line:
            continue
        _read_property(current, *_split(line), local)
    return [e for e in events if "start" in e]


def _read_property(event: dict, name: str, params: dict[str, str], value: str, local: ZoneInfo) -> None:
    if name == "UID":
        event["uid"] = value
    if name == "SUMMARY":
        event["title"] = _unescape(value)
    if name == "STATUS":
        event["status"] = value.upper()
    if name == "DTSTART":
        event["start"] = _moment(value, params, local)
    if name == "DTEND":
        event["end"] = _moment(value, params, local)
    if name == "DURATION":
        event["duration"] = _duration(value)
    if name == "RRULE":
        event["rrule"] = value
    if name == "EXDATE":
        event["exdates"] += [_moment(v, params, local) for v in value.split(",") if v]
    if name == "RECURRENCE-ID":
        event["recurrence_id"] = _moment(value, params, local)
    meet = MEET.search(value) if name in ("X-GOOGLE-CONFERENCE", "DESCRIPTION", "LOCATION", "URL") else None
    if meet and not event["meet"]:
        event["meet"] = meet.group(0)


def _end(event: dict) -> datetime:
    return event.get("end") or event["start"] + (event["duration"] or timedelta(hours=1))


def _starts(event: dict, after: datetime, before: datetime) -> list[datetime]:
    """Start moments of one (recurring) event within the window, without its exceptions."""
    start = event["start"]
    if not event["rrule"]:
        return [start] if after <= start <= before else []
    try:
        rule = rrulestr(event["rrule"], dtstart=start)
    except ValueError as exc:  # e.g. an UNTIL without time zone: then only the first occurrence counts
        log.debug("Herhaling niet te lezen (%s): %s", exc, event["rrule"])
        return [start] if after <= start <= before else []
    skipped = {e.astimezone(timezone.utc) for e in event["exdates"] if isinstance(e, datetime)}
    return [s for s in rule.between(after, before, inc=True) if s.astimezone(timezone.utc) not in skipped]


def upcoming(text: str, now: float, local: ZoneInfo) -> list[dict]:
    """Timed appointments from an hour ago until AHEAD: [{id, title, start, end, meet}] by start time."""
    after = datetime.fromtimestamp(now - BEHIND, timezone.utc)
    before = datetime.fromtimestamp(now + AHEAD, timezone.utc)
    raw = [e for e in parse_events(text, local) if isinstance(e["start"], datetime)]
    moved = {(e["uid"], e["recurrence_id"].astimezone(timezone.utc)) for e in raw
             if isinstance(e.get("recurrence_id"), datetime)}
    result = []
    for event in raw:
        if event["status"] == "CANCELLED":
            continue
        length = _end(event) - event["start"]
        series = event["rrule"] and "recurrence_id" not in event
        for start in _starts(event, after, before):
            if series and (event.get("uid"), start.astimezone(timezone.utc)) in moved:
                continue  # this instance has its own VEVENT (moved or changed)
            result.append({"id": f"{event.get('uid', '')[:40]}-{int(start.timestamp())}", "title": event["title"],
                           "start": start.timestamp(), "end": (start + length).timestamp(), "meet": event["meet"]})
    return sorted(result, key=lambda e: e["start"])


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
        cfg = self.get_config()
        url = cfg["calendar"].get("url", "")
        if not url or not cfg["calendar"].get("enabled", True):
            self._store({"ok": True, "error": "", "events": [], "configured": False})
            return True
        try:
            events = upcoming(fetch(url), time.time(), ZoneInfo(cfg["work"]["tz"]))
        except (urllib.error.URLError, OSError, http.client.HTTPException, ValueError) as exc:
            log.warning("Agenda ophalen mislukt: %s", exc)  # the URL is secret: never in the log
            with self.store.lock:
                self.store.data["calendar"] = {**self.store.data.get("calendar", {}), "ok": False,
                                               "error": type(exc).__name__, "configured": True}
            return False
        self._store({"ok": True, "error": "", "events": events, "configured": True, "updated": time.time()})
        return True

    def _store(self, fresh: dict) -> None:
        with self.store.lock:
            before = self.store.data.get("calendar", {}).get("events")
            self.store.data["calendar"] = fresh
        if before != fresh["events"]:
            self.store.changed(significant=False)
