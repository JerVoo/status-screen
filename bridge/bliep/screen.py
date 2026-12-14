"""Chooses what the board shows and builds the display-ready frame (format v2). Pure functions, no I/O.

Layout, colours and texts follow design/screens/*.dc.html; the firmware only renders what is here.
"""

from __future__ import annotations

import json
import logging
import math
import time
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import PurePosixPath
from zoneinfo import ZoneInfo

from . import clients, level, workday
from .config import posix_tz

log = logging.getLogger("bliep.screen")

FRAME_VERSION = 2

# Dashboard colours: the cyberpunk neon palette (black screens).
DIM = "5B4E86"
LABEL = "8E7FC0"
RED = "FF2E63"
ORANGE = "FF8A00"
YELLOW = "F9F002"
GREEN = "39FF88"
SKY = "00F0FF"
BLUE = "00C8FF"
PURPLE = "B36BFF"
MAGENTA = "FF2A6D"
EVENT = "4D7CFF"  # appointments: electric blue, not a colour of danger
VIOLET = "7B5CFF"
SAND = "F7C873"  # Señor Code's alert: a warm desert yellow, so his orange sombrero and dark moustache show
SOMBRERO = "E84A0A"
MOUSTACHE = "54463F"
MOOD_COLOR = {
    "idle": SKY, "sweat": ORANGE, "blink": SKY, "whistle": SKY, "yawn": SKY,
    "working": BLUE, "waiting": YELLOW, "happy": MAGENTA, "party": GREEN, "worried": ORANGE, "failed": RED,
    "sleep": VIOLET, "wink": SKY, "smirk": SKY,
}
CALM_MOODS = {"idle", "wink", "smirk"}
MODEL_COLOR = {"Opus": PURPLE, "Sonnet": BLUE, "Haiku": GREEN}


@dataclass(frozen=True)
class AlertStyle:
    bg: str
    ink: str
    mood: str
    tag: str
    title: str
    priority: int  # lower wins
    pulses: int  # brightness pulses on the board: more for more urgent alerts
    effect: str = ""
    wear: tuple[tuple[str, str], ...] = ()  # accessories (name, colour) Bliep wears on this alert instead of today's
    face: str = ""  # Bliep's colour on this alert; empty = the ink


ALERTS = {
    "pipeline_failed": AlertStyle(RED, "1A0010", "failed", "PIPELINE//FAILED", "Pipeline\ngefaald", 1, 3, "tape"),
    "mr_changes_requested": AlertStyle(ORANGE, "1F0E00", "worried", "MR//CHANGES_REQUESTED", "Wijzigingen\ngevraagd", 2, 2),
    "client_comment": AlertStyle(PURPLE, "14062A", "waiting", "TICKET//CLIENT_REPLY", "Klant\nreageert", 2, 2),
    "claude_waiting": AlertStyle(YELLOW, "1A1A00", "waiting", "CLAUDE//INPUT_REQUIRED", "Wacht\nop jou", 3, 2),
    "threads_resolved": AlertStyle(BLUE, "001A20", "happy", "MR//THREADS_RESOLVED", "Threads\nopgelost", 3, 2),
    "senor_resolved": AlertStyle(SAND, "2B1A10", "idle", "SENOR_CODE//RESOLVED", "¡Opgelost,\namigo!", 3, 2, "",
                                 (("sombrero", SOMBRERO), ("moustache", MOUSTACHE)), SOMBRERO),
    "mr_approved": AlertStyle(GREEN, "00200F", "party", "MR//APPROVED", "Goed-\ngekeurd!", 4, 1, "confetti"),
    "claude_done": AlertStyle(SKY, "001A20", "happy", "CLAUDE//DONE", "Klaar!", 5, 1),
    "pipeline_success": AlertStyle(GREEN, "00200F", "happy", "PIPELINE//PASSED", "Pipeline\ngeslaagd", 5, 1),
    "meeting": AlertStyle(EVENT, "000A2A", "waiting", "AGENDA//MEETING", "Begint\nzo", 0, 2),
    "site_down": AlertStyle(RED, "1A0010", "failed", "OHDEAR//DOWN", "Site\nplat", 0, 3, "tape"),
    "site_up": AlertStyle(GREEN, "00200F", "happy", "OHDEAR//UP", "Weer\nonline", 5, 1),
    "deploy_failed": AlertStyle(RED, "1A0010", "failed", "DEPLOY//FAILED", "Deploy\nmislukt", 1, 3, "tape"),
    "deploy_success": AlertStyle(GREEN, "00200F", "party", "DEPLOY//LIVE", "Live op\nproductie", 4, 2, "confetti"),
    "break": AlertStyle(VIOLET, "0A0420", "yawn", "BLIEP//PAUZE", "Tijd voor\npauze", 5, 1),
    "day_done": AlertStyle(MAGENTA, "1A0010", "party", "SHIFT//COMPLETE", "Klaar voor\nvandaag", 6, 1, "confetti"),
    "level_up": AlertStyle(GREEN, "00200F", "party", "BLIEP//LEVEL_UP", "Level\nup!", 6, 2, "confetti"),
}
AFTER_HOURS_KINDS = {"break", "day_done"}  # also shown outside work hours, over the night screen
AUTO_DISMISS_KINDS = {"mr_approved", "pipeline_success", "deploy_success"}
MR_BADGE = {"denied": ("AFGEKEURD", ORANGE), "approved": ("GOEDGEKEURD", GREEN), "open": ("OPEN", LABEL)}
PIPE_BADGE = {"success": ("GESLAAGD", GREEN), "failed": ("GEFAALD", RED), "canceled": ("GESTOPT", LABEL)}
LIST_MAX = 5
SESSION_BADGE = {"waiting": ("WACHT", YELLOW), "working": ("BEZIG", BLUE), "done": ("KLAAR", SKY)}
SESSION_ORDER = ("waiting", "working", "done")

AUTO_DISMISS = 120
DONE_DISMISS = 30  # "Claude klaar" only needs a glance
MEETING_SOON = 30 * 60  # in the middle row of the overview from this long before
MEETING_FULL = 5 * 60  # the whole screen from this long before the start
MEETING_AFTER = 2 * 60  # until this long after it
USAGE_WARN = 80
USAGE_URGENT = 95  # a limit card tapped away at 80 % comes back here
LIMIT_NAMES = {"five_hour": "5-uurslimiet", "seven_day": "Weeklimiet"}
WINDOW_SECONDS = {"five_hour": 5 * 3600, "seven_day": 7 * 86400}
REST_AFTER = 10 * 60
BORED_AFTER = 30 * 60
SWAP_EVERY = 5 * 60
TOUCH_AWAKE = 60
TOAST_SECONDS = 8
ALERT_CARDS = 3
CARD_BIG = 22
CARD_SMALL = 46
SESSIONS_MAX = 3
AGENTS_PER_SESSION = 3
RAIN_MM = 0.1
SLOT = 15 * 60
WEATHER_MAX_AGE = 2 * 3600
FRAME_BYTES = 4000  # the board drops frames over 4096 bytes; keep some room
TRIM_LOG_EVERY = 600
WEATHER_HOURS = 6
RAIN_SLOTS = 8  # two hours of 15-minute slots
BREAK_AFTER = 120 * 60  # work without a break this long and Bliep suggests one, again after every next stretch
BREAK_SHOWN = 15 * 60
TIRED_AFTER = workday.LONG_STRETCH  # Bliep yawns on the overview from here
LEVEL_UP_SHOWN = 10 * 60
EXPRESSION_EVERY = 5 * 60  # an unlocked expression takes turns with the idle face
ACCESSORY_COLOR = {"cap": MAGENTA, "shades": YELLOW, "headphones": MAGENTA, "antenna": YELLOW, "scarf": MAGENTA,
                   "crown": YELLOW}
DAY_LENGTH = 8 * 3600  # "klaar voor vandaag" this long after the first Claude prompt of the day
DAY_DONE_SHOWN = 60 * 60

IDLE_NONE, IDLE_REST, IDLE_BORED, IDLE_NIGHT, IDLE_CAMERA = 0, 1, 2, 3, 4

WEEKDAYS = ["maandag", "dinsdag", "woensdag", "donderdag", "vrijdag", "zaterdag", "zondag"]
MONTHS = ["januari", "februari", "maart", "april", "mei", "juni", "juli", "augustus", "september", "oktober",
          "november", "december"]
WEATHER_TEXT = [
    ((0,), "zonnig"), ((1,), "licht bewolkt"), ((2,), "half bewolkt"), ((3,), "bewolkt"), ((45, 48), "mist"),
    (range(51, 58), "motregen"), (range(61, 68), "regen"), (range(71, 78), "sneeuw"), (range(80, 83), "buien"),
    ((85, 86), "sneeuwbuien"), (range(95, 100), "onweer"),
]


@dataclass
class Alert:
    kind: str
    at: float
    event_id: str
    cards: list[list[str]]
    ago: str = ""  # replaces the relative time, e.g. "2 sessies"
    until: float = 0.0  # auto-dismiss moment, 0 = stays until tapped or resolved
    title: str = ""  # replaces the style's title, e.g. "Begint\nover 3 min"
    button: str = ""  # a button on the board, e.g. "Open Meet"; a tap anywhere does the same
    question: str = ""  # what Claude asks, shown under the cards
    permission: str = ""  # alert id to answer with a swipe: right allows, left denies
    shown_for: int = 0  # seconds between appearing and 'until'
    footer: list[str] = field(default_factory=lambda: ["Tik om te sluiten", ""])

    @property
    def style(self) -> AlertStyle:
        return ALERTS[self.kind]


def shorten(text: str, limit: int) -> str:
    """Cuts text to a fixed number of characters so it fits on one line of the board."""
    text = " ".join(str(text).split())
    return text if len(text) <= limit else text[:limit - 1].rstrip() + "…"


def relative(seconds: float) -> str:
    minutes = int(max(seconds, 0) // 60)
    if minutes < 1:
        return "zojuist"
    if minutes < 60:
        return f"{minutes} min geleden"
    return f"{minutes // 60} uur geleden"


def tokens_text(tokens: int) -> str:
    """48200 -> '48,2k', 1250000 -> '1,3M'."""
    if tokens >= 1_000_000:
        return f"{tokens / 1_000_000:.1f}M".replace(".", ",")
    if tokens >= 1000:
        return f"{tokens / 1000:.1f}k".replace(".", ",")
    return str(tokens)


def plural(count: int, one: str, many: str) -> str:
    return f"{count} {one if count == 1 else many}"


def _card(big: str, small: str) -> list[str]:
    return [shorten(big, CARD_BIG), shorten(small, CARD_SMALL)]


def _joined(*parts: object) -> str:
    return " · ".join(str(p) for p in parts if p)


def session_status(session: dict) -> str:
    """The session's status, but 'working' while a subagent still runs after the main agent's turn ended."""
    status = session.get("status", "")
    agents_running = any(agent.get("running") for agent in (session.get("agents") or [])[1:])
    if status != "waiting" and agents_running:
        return "working"
    return status


def duration_text(seconds: float) -> str:
    """2u 05m, or 45 min below an hour."""
    minutes = int(seconds // 60)
    return f"{minutes // 60}u {minutes % 60:02d}m" if minutes >= 60 else f"{minutes} min"


def _counts(sessions: dict) -> dict[str, int]:
    counts = {"working": 0, "waiting": 0, "done": 0}
    for session in sessions.values():
        status = session_status(session)
        if status in counts:
            counts[status] += 1
    return counts


# --- names -------------------------------------------------------------------------------------------------


def session_client(session: dict, cfg: dict) -> str:
    folder = session.get("folder") or ""
    if folder:
        return clients.from_folder(folder, cfg)
    return clients.from_project_path(session.get("project") or "claude", cfg)


def session_title(session: dict) -> str:
    """Session name, else the project folder (without the client part)."""
    return session.get("name") or PurePosixPath(session.get("project", "")).name


def _event_lines(event: dict) -> list[str]:
    """Events stored before format v2 only have a two-line body."""
    lines = (event.get("body") or "").split("\n")
    return [lines[0], lines[1] if len(lines) > 1 else ""]


def _event_client(event: dict, cfg: dict) -> str:
    return clients.from_project_path(event["path"], cfg) if event.get("path") else ""


# --- alerts ------------------------------------------------------------------------------------------------


def _gitlab_cards(event: dict, cfg: dict) -> list[list[str]]:
    kind = event["kind"]
    if not event.get("path"):
        first, second = _event_lines(event)
        return [_card(second or first, first)]
    client = _event_client(event, cfg)
    ticket = f"#{event['ticket']}" if event.get("ticket") else ""
    if kind in ("pipeline_failed", "deploy_failed"):
        return [_card(clients.label(client, event["path"]), _joined(event.get("ref"), event.get("job")))]
    if kind in ("pipeline_success", "deploy_success"):
        return [_card(clients.label(client, event["path"]), event.get("ref", ""))]
    if kind == "client_comment":
        return [_card(f"#{event['iid']} {event['title']}", _joined(client, ", ".join(event.get("names", []))))]
    if kind in ("threads_resolved", "senor_resolved"):
        threads = plural(event.get("threads", 0), "thread", "threads")
        mr = _card(f"!{event['iid']} {event['title']}", _joined(threads, client, ticket))
        if kind == "senor_resolved":
            return [mr, _card("Jouw beurt", "kijk je weer even?")]
        return [mr, _card(event.get("by", ""), "loste ze op")]
    merge = "klaar om te mergen" if event.get("mergeable") else ""
    extra = _joined(event.get("approvals"), merge) if kind == "mr_approved" else ""
    return [_card(f"!{event['iid']} {event['title']}", _joined(client, ticket, extra))]


def _gitlab_alerts(state: dict, cfg: dict, now: float) -> list[Alert]:
    result = []
    for event in state["gitlab"].get("events", []):
        if not event.get("active") or event["id"] in state["acked"] or event["kind"] not in ALERTS:
            continue
        until = event["at"] + AUTO_DISMISS if event["kind"] in AUTO_DISMISS_KINDS else 0.0
        if until and now >= until:
            continue
        footer = ["Tik om te openen" if event.get("url") else "Tik om te sluiten", ""]
        result.append(Alert(event["kind"], event["at"], event["id"], _gitlab_cards(event, cfg), until=until,
                            shown_for=AUTO_DISMISS, footer=footer))
    return result


def session_event_id(sid: str, session: dict) -> str:
    """Short id, so a combined alert for several sessions still fits the board's ack buffer."""
    return f"c{session.get('status', '')[:2]}-{sid[:8]}-{int(session.get('since', 0))}"


def _files_text(count: int) -> str:
    if count == 0:
        return ""
    return plural(count, "bestand", "bestanden")


def _claude_alerts(state: dict, cfg: dict, now: float) -> list[Alert]:
    waiting, done = [], []
    for sid, session in state["sessions"].items():
        event_id = session_event_id(sid, session)
        if event_id in state["acked"]:
            continue
        if session.get("status") == "waiting":
            waiting.append((session, event_id))
        # Not done while a background agent runs: the turn still waits for it.
        if session_status(session) == "done" and now - session.get("since", 0) < DONE_DISMISS:
            done.append((session, event_id))
    result = []
    if waiting:
        waiting.sort(key=lambda item: -item[0]["since"])
        newest = waiting[0][0]
        # A permission to answer on the board: only its session, so it is clear what a swipe answers (or closes).
        shown = waiting[:1] if newest.get("permission") else waiting[:ALERT_CARDS]
        cards = [_card(session_client(s, cfg), _joined(session_title(s), s.get("detail"))) for s, _ in shown]
        footer = ["Swipe om te kiezen" if newest.get("permission") else "Ga naar je terminal", "tot je reageert"]
        result.append(Alert("claude_waiting", newest["since"], "|".join(i for _, i in shown),
                            cards, ago=plural(len(waiting), "sessie", "sessies"), footer=footer,
                            question=newest.get("question", ""), permission=newest.get("permission", "")))
    if done:
        done.sort(key=lambda item: -item[0]["since"])
        cards = [_card(session_client(s, cfg), _joined(session_title(s), _files_text(len(s.get("files", [])))))
                 for s, _ in done[:ALERT_CARDS]]
        result.append(Alert("claude_done", done[0][0]["since"], "|".join(i for _, i in done[:ALERT_CARDS]), cards,
                            until=done[0][0]["since"] + DONE_DISMISS, shown_for=DONE_DISMISS))
    return result


# --- calendar ----------------------------------------------------------------------------------------------


def _minutes_text(seconds: float) -> str:
    minutes = math.ceil(seconds / 60)
    return "nu" if minutes <= 0 else f"over {minutes} min"


def _event_times(event: dict, tz: ZoneInfo) -> str:
    start = datetime.fromtimestamp(event["start"], tz)
    end = datetime.fromtimestamp(event["end"], tz)
    return f"{start:%H:%M}–{end:%H:%M}"


def meeting_id(event: dict) -> str:
    return f"meet-{event['id']}"


def _calendar_alerts(state: dict, now: float, tz: ZoneInfo) -> list[Alert]:
    """An appointment from MEETING_FULL before its start until MEETING_AFTER after it gets the whole screen."""
    result = []
    for event in state.get("calendar", {}).get("events", []):
        near = -MEETING_AFTER < event["start"] - now <= MEETING_FULL
        if not near or meeting_id(event) in state["acked"]:
            continue
        place = "Google Meet" if event.get("meet") else event.get("place", "")
        result.append(Alert(
            "meeting", event["start"] - MEETING_FULL, meeting_id(event),
            [_card(event["title"], place)],
            ago=_event_times(event, tz), until=event["start"] + MEETING_AFTER, shown_for=MEETING_FULL + MEETING_AFTER,
            title=f"Begint\n{_minutes_text(event['start'] - now)}",
            button="Open Meet" if event.get("meet") else "",
            footer=["Tik om de Meet te openen" if event.get("meet") else "Tik om te sluiten", ""]))
    return result


def _agenda_block(state: dict, now: float, tz: ZoneInfo) -> dict:
    """The next appointment within MEETING_SOON, for the middle row of the overview."""
    upcoming = [e for e in state.get("calendar", {}).get("events", [])
                if 0 < e["start"] - now <= MEETING_SOON and f"agenda-{e['id']}" not in state["acked"]]
    if not upcoming:
        return {}
    event = min(upcoming, key=lambda e: e["start"])
    return {"ag": {"t": shorten(event["title"], 40), "w": _event_times(event, tz),
                   "in": _minutes_text(event["start"] - now), "m": int(bool(event.get("meet"))), "id": event["id"]}}


# --- Oh Dear ---------------------------------------------------------------------------------------------


def site_alert_id(kind: str, key: str, site: dict) -> str:
    return f"{kind}-{key}-{int(site['since'])}"


def _site_alerts(state: dict, now: float, tz: ZoneInfo) -> list[Alert]:
    """A site that is down stays on screen until it is up again (or tapped away); back up is shown briefly."""
    ohdear = state.get("ohdear") or {}
    result = []
    for key, site in (ohdear.get("down") or {}).items():
        event_id = site_alert_id("down", key, site)
        if event_id in state["acked"]:
            continue
        since = datetime.fromtimestamp(site["since"], tz)
        result.append(Alert("site_down", site["since"], event_id, [_card(site["label"], f"plat sinds {since:%H:%M}")],
                            footer=["Tik om de site te openen", "tot hij weer online is"]))
    for key, site in (ohdear.get("up") or {}).items():
        until = site["at"] + AUTO_DISMISS
        event_id = site_alert_id("up", key, site)
        if now >= until or event_id in state["acked"]:
            continue
        minutes = max(1, round((site["at"] - site["since"]) / 60))
        result.append(Alert("site_up", site["at"], event_id, [_card(site["label"], f"was {minutes} min plat")],
                            until=until, shown_for=AUTO_DISMISS))
    return result


# --- working day -----------------------------------------------------------------------------------------


def _break_alerts(state: dict, now: float, tz: ZoneInfo) -> list[Alert]:
    """After every BREAK_AFTER of work without a break, a suggestion to take one; a break ends it."""
    worked = workday.work_streak(state, now)
    rounds = int(worked // BREAK_AFTER)
    if not rounds:
        return []
    since = state["streak"]["since"]
    shown_at = since + rounds * BREAK_AFTER
    event_id = f"break-{int(since)}-{rounds}"
    if now >= shown_at + BREAK_SHOWN or event_id in state["acked"]:
        return []
    start = datetime.fromtimestamp(since, tz)
    return [Alert("break", shown_at, event_id, [_card(f"{duration_text(worked)} bezig", f"sinds {start:%H:%M}")],
                  until=shown_at + BREAK_SHOWN, shown_for=BREAK_SHOWN, question="Even de benen strekken?")]


def _today_count(state: dict, kind: str, midnight: float) -> int:
    return sum(1 for e in state["gitlab"].get("events", []) if e["kind"] == kind and e["at"] >= midnight)


def _day_alerts(state: dict, now: float, tz: ZoneInfo) -> list[Alert]:
    """DAY_LENGTH after the first Claude prompt of the day: time to call it a day, with what the day held."""
    day = state.get("day") or {}
    start = day.get("start", 0)
    if not start:
        return []
    begun = datetime.fromtimestamp(start, tz)
    moment = datetime.fromtimestamp(now, tz)
    shown_at = start + DAY_LENGTH
    event_id = f"dayend-{day.get('date', '')}"
    if not shown_at <= now < shown_at + DAY_DONE_SHOWN or event_id in state["acked"]:
        return []
    midnight = begun.replace(hour=0, minute=0, second=0, microsecond=0).timestamp()
    cards = [
        _card(f"{duration_text(now - start)} gewerkt", f"sinds {begun:%H:%M}"),
        _card(plural(len(day.get("sessions", [])), "sessie", "sessies"), _files_text(len(day.get("files", [])))),
    ]
    deploys = _today_count(state, "deploy_success", midnight)
    approved = _today_count(state, "mr_approved", midnight)
    wins = [text for count, text in ((deploys, plural(deploys, "deploy live", "deploys live")),
                                     (approved, plural(approved, "MR goedgekeurd", "MR's goedgekeurd"))) if count]
    if wins:
        cards.append(_card(wins[0], wins[1] if len(wins) > 1 else ""))
    date = f"{WEEKDAYS[moment.weekday()][:2]} {moment.day} {MONTHS[moment.month - 1][:3]}"
    return [Alert("day_done", shown_at, event_id, cards, ago=date, until=shown_at + DAY_DONE_SHOWN, shown_for=DAY_DONE_SHOWN)]


def _level_alerts(state: dict, now: float) -> list[Alert]:
    up = (state.get("level") or {}).get("up") or {}
    if not up.get("level") or now >= up["at"] + LEVEL_UP_SHOWN or f"level-{up['level']}" in state["acked"]:
        return []
    current, xp, need = level.current(state)
    cards = [_card(f"Level {up['level']}", level.reward_text(up["level"])),
             _card(f"{xp}/{need} XP", f"naar level {current + 1}")]
    return [Alert("level_up", up["at"], f"level-{up['level']}", cards, until=up["at"] + LEVEL_UP_SHOWN,
                  shown_for=LEVEL_UP_SHOWN)]


def _level_block(state: dict, now: float, tz: ZoneInfo) -> dict:
    """Level and XP on the Bliep tile, and the accessory Bliep wears today."""
    current, xp, need = level.current(state)
    block = {"lv": current, "xp": xp * 100 // need}
    worn = level.worn(state, now, tz)
    return {**block, "acc": [worn, ACCESSORY_COLOR.get(worn, MAGENTA)]} if worn else block


# --- deploys -----------------------------------------------------------------------------------------------


def _deploy_block(state: dict, cfg: dict) -> dict:
    """A running deploy of mine to production: it takes the middle row of the overview."""
    deploys = state["gitlab"].get("deploys") or []
    if not deploys:
        return {}
    deploy = deploys[0]
    client = clients.from_project_path(deploy["path"], cfg)
    return {"dp": {"t": shorten(clients.label(client, deploy["path"]), 30), "r": deploy["ref"], "pct": deploy["pct"],
                   "st": shorten(deploy["stage"], 20), "j": shorten(deploy["job"], 30), "id": deploy["id"]}}


def pick(state: dict, cfg: dict, now: float) -> Alert | None:
    tz = ZoneInfo(cfg["work"]["tz"])
    alerts = (_gitlab_alerts(state, cfg, now) + _claude_alerts(state, cfg, now) + _calendar_alerts(state, now, tz)
              + _site_alerts(state, now, tz) + _break_alerts(state, now, tz) + _day_alerts(state, now, tz) + _level_alerts(state, now))
    if not alerts:
        return None
    return min(alerts, key=lambda a: (a.style.priority, -a.at))


ALERT_SOUNDS = {"site_down": "site_down"}  # alerts the board plays a sound for, by kind


def _alert_block(alert: Alert, now: float) -> dict:
    style = alert.style
    right = alert.footer[1]
    if alert.until:
        left = alert.until - now
        right = "verdwijnt zo" if left < 60 else f"verdwijnt over {math.ceil(left / 60)} min"
    if not right:
        right = "blijft staan"
    block = {
        "bg": style.bg,
        "ink": style.ink,
        "mood": style.mood,
        "tag": style.tag,
        "ti": alert.title or style.title,
        "ago": alert.ago or relative(now - alert.at),
        "cd": alert.cards,
        "ft": [alert.footer[0], right],
        # Progress bar: the board fills it from 'at' over 'du' seconds; du 0 = full bar (stays).
        "at": int(alert.until - alert.shown_for) if alert.until else 0,
        "du": alert.shown_for if alert.until else 0,
        "fx": style.effect,
    }
    if alert.button:
        block["bt"] = alert.button
    if alert.question:
        block["q"] = alert.question
    if alert.permission:
        block["pm"] = alert.permission
    if style.wear:
        block["acc"] = [list(item) for item in style.wear]
    if style.face:
        block["fc"] = style.face
    if alert.kind in ALERT_SOUNDS:
        block["snd"] = ALERT_SOUNDS[alert.kind]
    return block


def usage_level(pct: int) -> int:
    if pct >= USAGE_URGENT:
        return USAGE_URGENT
    return USAGE_WARN if pct >= USAGE_WARN else 0


def pending_limit(state: dict, now: float) -> tuple[str, str]:
    """(event id, window) of the first limit warning not tapped away yet; ('', '') when there is none.

    One id per window, level and reset moment: a card tapped away at 80 % comes back at 95 %, and again in the
    next window. Without a reset moment from Claude Code, a fixed block of the window's length stands in for it."""
    for window in ("five_hour", "seven_day"):
        entry = state["usage"].get(window)
        level = usage_level(entry["pct"]) if entry else 0
        period = (entry or {}).get("resets_at") or f"b{int(now // WINDOW_SECONDS[window])}"
        event_id = f"usage-{window}-{level}-{period}" if level else ""
        if event_id and event_id not in state["acked"]:
            return event_id, window
    return "", ""


def _limit_block(state: dict, window: str, now: float, tz: ZoneInfo) -> list:
    """[pct, title, line] for the board's limit card."""
    entry = state["usage"][window]
    reset = _reset_text(window, entry["resets_at"], now, tz)
    return [entry["pct"], f"{LIMIT_NAMES[window]} bijna op", _joined(f"{entry['pct']}% gebruikt", reset)]


# --- usage -------------------------------------------------------------------------------------------------


def _reset_text(window: str, resets_at: int, now: float, tz: ZoneInfo) -> str:
    if not resets_at:
        return ""
    left = resets_at - now
    if window == "five_hour" or left < 3600:
        minutes = max(int(left // 60), 0)
        if minutes < 60:
            return f"reset over {minutes} min"
        return f"reset over {minutes // 60} u {minutes % 60} min"
    moment = datetime.fromtimestamp(resets_at, tz)
    return f"reset {WEEKDAYS[moment.weekday()][:2]} {moment:%H:%M}"


def _bar(entry: dict | None, window: str, now: float, tz: ZoneInfo) -> list:
    if not entry:
        return [-1, "geen data", 0]
    return [entry["pct"], _reset_text(window, entry["resets_at"], now, tz), int(entry["pct"] >= USAGE_WARN)]


def _usage_block(state: dict, now: float, tz: ZoneInfo) -> dict:
    five = state["usage"].get("five_hour")
    week = state["usage"].get("seven_day")
    msg, mood = "Alles onder controle", "idle"
    if week and week["pct"] >= USAGE_WARN:
        msg, mood = f"Rustig aan: nog {max(0, 100 - week['pct'])}% deze week", "sweat"
    if five and five["pct"] >= USAGE_WARN:
        msg, mood = f"Rustig aan: nog {max(0, 100 - five['pct'])}% in dit venster", "sweat"
    if not five and not week:
        msg = "Nog geen usage ontvangen"
    return {"a": _bar(five, "five_hour", now, tz), "b": _bar(week, "seven_day", now, tz), "m": msg, "mood": mood}


# --- sessions ----------------------------------------------------------------------------------------------


def _agent_rows(session: dict) -> list[list]:
    agents = session.get("agents") or [{"name": "hoofdagent", "model": "", "tokens": 0,
                                        "running": session.get("status") in ("working", "waiting")}]
    main, subs = agents[0], agents[1:]
    subs = sorted(subs, key=lambda a: not a["running"])  # running first, otherwise start order
    rows = []
    for agent in [main, *subs][:AGENTS_PER_SESSION]:
        family = agent["model"].split(" ")[0]
        rows.append([shorten(agent["name"], 18), int(bool(agent["running"])), agent["model"],
                     MODEL_COLOR.get(family, BLUE), tokens_text(int(agent["tokens"] or 0))])
    return rows


def _sessions_block(state: dict, cfg: dict) -> dict:
    sessions = sorted((s for s in state["sessions"].values() if session_status(s) in SESSION_ORDER),
                      key=lambda s: (SESSION_ORDER.index(session_status(s)), -s.get("since", 0)))
    agents = [a for s in sessions for a in (s.get("agents") or [])]
    total = sum(int(a.get("tokens") or 0) for a in agents)
    rows = []
    for session in sessions[:SESSIONS_MAX]:
        badge, color = SESSION_BADGE[session_status(session)]
        rows.append([shorten(session_client(session, cfg), 16), shorten(session_title(session), 26), badge, color,
                     _agent_rows(session)])
    running = sum(1 for a in agents if a.get("running"))
    footer = [f"{plural(len(agents), 'agent', 'agents')} · {running} actief", f"totaal {tokens_text(total)} tokens"]
    head = f"CLAUDE CODE · {plural(len(sessions), 'SESSIE', 'SESSIES')}"
    return {"h": head, "f": footer if sessions else ["", ""], "r": rows}


# --- MR and pipeline lists (opened by tapping the overview tiles) ---------------------------------------------


def _mr_block(state: dict, cfg: dict) -> dict:
    """{h, r: [[client, ticket, line, badge, badge colour], ...]}"""
    mrs = sorted(state["gitlab"].get("mrs", []), key=lambda m: ("denied", "approved", "open").index(m["status"]))
    rows = []
    for mr in mrs[:LIST_MAX]:
        client = clients.from_project_path(mr.get("path") or mr["project"], cfg)
        badge, color = MR_BADGE[mr["status"]]
        ticket = f"#{mr['ticket']}" if mr.get("ticket") else ""
        rows.append([shorten(client, 16), ticket, shorten(f"!{mr['iid']} {mr['title']}", 44), badge, color])
    return {"h": f"MIJN MR'S · {len(mrs)} OPEN", "r": rows}


def _pipe_badge(status: str) -> tuple[str, str]:
    return PIPE_BADGE.get(status, ("BEZIG", BLUE))


def _pipe_block(state: dict, cfg: dict, tz: ZoneInfo) -> dict:
    """{h, f, r: [[client · project, time, ref, badge, badge colour], ...]}, newest first."""
    pipes = sorted(state["gitlab"].get("pipes", []), key=lambda p: -p.get("at", 0))
    rows = []
    for pipe in pipes[:LIST_MAX]:
        client = clients.from_project_path(pipe["path"], cfg)
        badge, color = _pipe_badge(pipe["status"])
        moment = datetime.fromtimestamp(pipe.get("at", 0), tz)
        rows.append([shorten(clients.label(client, pipe["path"]), 22), f"{moment:%H:%M}", shorten(pipe["ref"], 44),
                     badge, color])
    statuses = [p["status"] for p in pipes]
    foot = f"{statuses.count('success')} geslaagd · {statuses.count('failed')} gefaald"
    return {"h": f"PIPELINES · {len(pipes)} VANDAAG", "f": foot if pipes else "", "r": rows}


# --- overview ----------------------------------------------------------------------------------------------


def _claude_tile(counts: dict[str, int]) -> list[str]:
    active = counts["working"] + counts["waiting"]
    if counts["waiting"]:
        return [str(active), f"{counts['waiting']} wacht", YELLOW]
    if counts["working"]:
        return [str(active), f"{counts['working']} bezig", BLUE]
    if counts["done"]:
        return ["0", f"{counts['done']} klaar", SKY]
    return ["0", "geen sessies", DIM]


def _mr_tile(gitlab: dict) -> list[str]:
    if not gitlab.get("configured"):
        return ["–", "niet ingesteld", DIM]
    if not gitlab.get("ok"):
        return ["–", "GitLab offline", DIM]
    summary = gitlab["summary"]
    count = str(summary["my_open_mrs"])
    if summary["changes"]:
        return [count, f"{summary['changes']} afgekeurd", ORANGE]
    if summary["approved"]:
        return [count, f"{summary['approved']} goedgekeurd", GREEN]
    return [count, "open" if summary["my_open_mrs"] else "geen open", DIM]


def _pipeline_tile(gitlab: dict) -> list[str]:
    if not gitlab.get("configured") or not gitlab.get("ok"):
        return ["–", "onbekend", DIM]
    summary = gitlab["summary"]
    total = summary.get("pipelines_today", 0)
    ok = f"{summary.get('pipelines_ok', 0)}/{total}"
    if summary["pipelines_failed"]:
        return [ok if total else "–", f"{summary['pipelines_failed']} gefaald", RED]
    if total:
        return [ok, "groen vandaag", GREEN]
    return ["–", "nog geen vandaag", DIM]


def _bliep(state: dict, counts: dict[str, int], now: float) -> tuple[str, str, str]:
    """Mood, title and sub line of the Bliep tile."""
    summary = state["gitlab"]["summary"]
    usage_high = any(e and e["pct"] >= USAGE_WARN for e in (state["usage"].get("five_hour"),
                                                             state["usage"].get("seven_day")))
    agents = sum(1 for s in state["sessions"].values() for a in (s.get("agents") or [])[1:] if a.get("running"))
    if counts["waiting"]:
        return "waiting", "Wacht op jou", f"{plural(counts['waiting'], 'sessie wacht', 'sessies wachten')}"
    if summary.get("pipelines_failed"):
        return "failed", "Pipeline is rood", plural(summary["pipelines_failed"], "pipeline gefaald", "pipelines gefaald")
    if summary.get("changes"):
        return "worried", "Wijzigingen", plural(summary["changes"], "MR afgekeurd", "MR's afgekeurd")
    worked = workday.work_streak(state, now)
    if worked >= TIRED_AFTER:  # also while Claude works: that is when a break is easily skipped
        return "yawn", "Beetje moe", f"{duration_text(worked)} zonder pauze"
    if counts["working"]:
        sub = plural(counts["working"], "sessie", "sessies")
        return "working", "Druk aan het werk", sub + (f" · {agents} agents bezig" if agents else "")
    if usage_high:
        return "sweat", "Rustig aan", "usage boven 80%"
    faces = ["idle"] + level.unlocked(level.current(state)[0], "face")
    return faces[int(now // EXPRESSION_EVERY) % len(faces)], "Alles rustig", "geen actieve sessies"


def _overview(state: dict, counts: dict[str, int], now: float, tz: ZoneInfo) -> dict:
    mood, title, sub = _bliep(state, counts, now)
    calm = "alles rustig" if mood in CALM_MOODS else "aan het werk" if mood == "working" else "let op"
    return {
        "cl": calm,
        "c": _claude_tile(counts),
        "m": _mr_tile(state["gitlab"]),
        "p": _pipeline_tile(state["gitlab"]),
        "mood": mood,
        "col": MOOD_COLOR[mood],
        "ti": title,
        "su": sub,
        **_level_block(state, now, tz),
    }


def _head(now: float, tz: ZoneInfo) -> str:
    moment = datetime.fromtimestamp(now, tz)
    return f"{WEEKDAYS[moment.weekday()][:2].upper()} {moment.day} {MONTHS[moment.month - 1][:3].upper()} · WK " \
           f"{moment.isocalendar().week}"


# --- weather -----------------------------------------------------------------------------------------------


def weather_icon(code: int, is_day: bool) -> str:
    """WMO weather code -> Weather Icons name (without the 'wi-' prefix); the firmware has these glyphs."""
    if code in (0, 1):
        return "day-sunny" if is_day else "night-clear"
    if code == 2:
        return "day-cloudy" if is_day else "night-alt-cloudy"
    if code in (45, 48):
        return "fog"
    if 71 <= code <= 77 or code in (85, 86):
        return "snow"
    if code >= 95:
        return "thunderstorm"
    if 51 <= code <= 57:
        return "showers"
    if 80 <= code <= 82 and is_day:
        return "day-rain"
    if 61 <= code <= 67 or 80 <= code <= 82:
        return "rain"
    return "cloudy"


def lunch_rain(weather: dict, cfg: dict, now: float, tz: ZoneInfo) -> str:
    """'Regen 12:45–13:15' when rain falls in today's lunch window that has not passed yet, else ''."""
    today = datetime.fromtimestamp(now, tz)
    start = datetime.combine(today.date(), datetime.strptime(cfg["lunch_start"], "%H:%M").time(), tz).timestamp()
    end = datetime.combine(today.date(), datetime.strptime(cfg["lunch_end"], "%H:%M").time(), tz).timestamp()
    if now >= end:
        return ""
    # Each slot holds the rain of the 15 minutes before its timestamp.
    wet = [t for t, mm in weather.get("rain", []) if start < t <= end and mm >= RAIN_MM]
    if not wet:
        return ""
    return f"Regen {datetime.fromtimestamp(wet[0] - SLOT, tz):%H:%M}–{datetime.fromtimestamp(wet[-1], tz):%H:%M}"


def _hour_rows(weather: dict, now: float, tz: ZoneInfo) -> list[list[str]]:
    upcoming = [h for h in weather.get("hours", []) if h[0] > now][:WEATHER_HOURS]
    return [[f"{datetime.fromtimestamp(t, tz):%H:%M}", weather_icon(code, day), f"{temp}°",
             "–" if pct is None else f"{pct}%"] for t, code, day, temp, pct in upcoming]


def _rain_note(slots: list[list[float]], lunch: str, tz: ZoneInfo) -> str:
    if lunch:
        return f"Lunch: {lunch.lower()}"
    wet = [t for t, mm in slots if mm >= RAIN_MM]
    if not wet:
        return "Droog"
    if wet[0] == slots[0][0]:
        return "Het regent nu"
    return f"Regen vanaf {datetime.fromtimestamp(wet[0] - SLOT, tz):%H:%M}"


def _sun_text(weather: dict, tz: ZoneInfo) -> str:
    rise, down = weather.get("sunrise"), weather.get("sunset")
    if not rise or not down:
        return ""
    return f"Zon {datetime.fromtimestamp(rise, tz):%H:%M}–{datetime.fromtimestamp(down, tz):%H:%M}"


def _weather_detail(weather: dict, lunch: str, now: float, tz: ZoneInfo) -> dict:
    """Weather screen opened from the overview: the next hours, rain per 15 minutes (0.1 mm) and the sun."""
    slots = [[t, mm] for t, mm in weather.get("rain", []) if t > now][:RAIN_SLOTS]
    return {
        "h": _hour_rows(weather, now, tz),
        "q": [round(mm * 10) for _, mm in slots],
        "n": _rain_note(slots, lunch, tz),
        "s": _sun_text(weather, tz),
    }


def _degrees(value: object) -> str:
    return "–" if value is None else f"{value}°"


def _weather_block(state: dict, cfg: dict, now: float, tz: ZoneInfo) -> dict:
    weather = state.get("weather") or {}
    if "temp" not in weather or now - weather.get("updated", 0) > WEATHER_MAX_AGE:
        return {}
    text = next((text for codes, text in WEATHER_TEXT if weather["code"] in codes), "")
    chance = weather.get("precip_pct")
    block = {
        "i": weather_icon(weather["code"], weather["is_day"]),
        "t": f"{weather['temp']}°",
        "p": "–" if chance is None else f"{chance}%",
        "w": f"{weather.get('wind_bft', 0)} Bft",
        "r": f"{_degrees(weather.get('min'))} / {_degrees(weather.get('max'))}",
        "d": _joined(text, "" if chance is None else f"{chance}% regen"),
    }
    rain = lunch_rain(weather, cfg["weather"], now, tz)
    if rain:
        block["l"] = f"Lunch: {rain.lower()}"
    return {"wx": block, "wd": _weather_detail(weather, rain, now, tz)}


# --- idle --------------------------------------------------------------------------------------------------


def in_work_hours(work: dict, now: float) -> bool:
    moment = datetime.fromtimestamp(now, ZoneInfo(work["tz"]))
    if moment.weekday() not in work["days"]:
        return False
    return work["start"] <= f"{moment:%H:%M}" < work["end"]


def camera_on(state: dict) -> bool:
    return bool((state.get("desk") or {}).get("camera"))


def idle_level(state: dict, cfg: dict, now: float, busy: bool, alerting: bool = False) -> int:
    """Rest screen after 10 quiet minutes, bored after 30, then they swap every 5 minutes. A locked screen means I am
    away: the rest screen straight away; my webcam on: the camera screen. Not over an alert or a card."""
    if now - state.get("last_touch", 0) < TOUCH_AWAKE:
        return IDLE_NONE
    if not in_work_hours(cfg["work"], now):
        return IDLE_NIGHT
    if alerting:
        return IDLE_NONE
    if (state.get("desk") or {}).get("locked"):
        return IDLE_REST
    if camera_on(state):
        return IDLE_CAMERA
    if busy:
        return IDLE_NONE
    quiet = now - state.get("last_change", now)
    if quiet < REST_AFTER:
        return IDLE_NONE
    if quiet < BORED_AFTER:
        return IDLE_REST
    return IDLE_BORED if int((quiet - BORED_AFTER) // SWAP_EVERY) % 2 == 0 else IDLE_REST


def rest_block(state: dict, now: float, tz: ZoneInfo, weather: dict) -> dict:
    moment = datetime.fromtimestamp(now, tz)
    since = datetime.fromtimestamp(state.get("last_change", now), tz)
    return {
        "since": f"{since:%H:%M}",
        "d": f"{WEEKDAYS[moment.weekday()]} {moment.day} {MONTHS[moment.month - 1]}",
        "w": weather.get("d", ""),
    }


# --- toasts ------------------------------------------------------------------------------------------------


def _toast(state: dict, cfg: dict, now: float) -> list[str] | None:
    fresh = [t for t in state.get("toasts", []) if 0 <= now - t["at"] < TOAST_SECONDS]
    if not fresh:
        return None
    toast = fresh[-1]
    session = state["sessions"].get(toast.get("sid", ""), {})
    client = session_client(session, cfg) if session else ""
    if toast["kind"] == "agent":
        text = _joined("Agent gestart", toast.get("name"), client)
    else:
        text = _joined("Sessie gestart", client, session_title(session) if session else "")
    return [shorten(text, 44), f"{toast['kind']}-{int(toast['at'])}"]


# --- frame -------------------------------------------------------------------------------------------------


def encode(frame: dict) -> bytes:
    """The frame as sent to the board."""
    return json.dumps(frame, ensure_ascii=False, separators=(",", ":")).encode()


_last_trim_log = 0.0


def fit_frame(frame: dict) -> dict:
    """Drops list rows (longest list first), then the weather detail, until the frame fits the board's buffer.

    Titles are cut in characters, but non-ASCII text (accents, emoji) takes up to 4 bytes per character."""
    global _last_trim_log
    size = len(encode(frame))
    dropped = 0
    while size > FRAME_BYTES:
        lists = [frame[key]["r"] for key in ("pl", "mr", "ss") if frame.get(key, {}).get("r")]
        if not lists and "wd" not in frame:
            break
        if lists:
            max(lists, key=len).pop()
        if not lists:
            frame.pop("wd")
        dropped += 1
        size = len(encode(frame))
    if dropped and time.monotonic() - _last_trim_log > TRIM_LOG_EVERY:
        _last_trim_log = time.monotonic()
        log.warning("Frame te groot voor het bordje: %d onderdelen weggelaten, nu %d bytes", dropped, size)
    if size > FRAME_BYTES:
        log.warning("Frame past niet op het bordje (%d bytes)", size)
    return frame


def build_frame(state: dict, cfg: dict, now: float) -> dict:
    tz = ZoneInfo(cfg["work"]["tz"])
    counts = _counts(state["sessions"])
    frame = {
        "v": FRAME_VERSION,
        "t": int(now),
        "tz": posix_tz(cfg["work"]["tz"]),
        "br": int(cfg["device"].get("brightness", 60)),
        "sn": 1 if cfg["device"].get("sound", True) else 0,
        "hd": _head(now, tz),
        "s": "overview",
        "ack": "",
        "al": 0,
        "ov": _overview(state, counts, now, tz),
        "us": _usage_block(state, now, tz),
        "ss": _sessions_block(state, cfg),
        "mr": _mr_block(state, cfg),
        "pl": _pipe_block(state, cfg, tz),
        **_weather_block(state, cfg, now, tz),
        **_agenda_block(state, now, tz),
        **_deploy_block(state, cfg),
    }
    alert = pick(state, cfg, now)
    limit_id, window = pending_limit(state, now)
    if alert:
        frame.update(s="alert", ack=alert.event_id, al=alert.style.pulses, ev=_alert_block(alert, now))
    elif limit_id:
        # A card over the current screen, like the low-battery one; tapping it away acks it.
        limit = _limit_block(state, window, now, tz)
        frame.update(ack=limit_id, al=2 if usage_level(limit[0]) == USAGE_URGENT else 1, lm=limit)
    busy = bool(alert or limit_id or counts["working"] or counts["waiting"])
    frame["idle"] = idle_level(state, cfg, now, busy, alerting=bool(alert or limit_id))
    if alert and alert.kind in AFTER_HOURS_KINDS:
        frame["idle"] = IDLE_NONE  # working late: break and end-of-day alerts are meant for exactly then
    frame["rs"] = rest_block(state, now, tz, frame.get("wx", {}))  # also for the rest screen opened by a swipe up
    toast = _toast(state, cfg, now)
    if toast:
        frame["to"] = toast
    if camera_on(state):
        since = (state.get("desk") or {}).get("camera_since", now)
        frame["cs"] = f"{datetime.fromtimestamp(since, tz):%H:%M}"  # on the camera screen: on since
    return fit_frame(frame)
