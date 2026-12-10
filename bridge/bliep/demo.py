"""Mock data so every screen can be shown on the board without Claude Code or GitLab activity."""

from __future__ import annotations

import os
from datetime import datetime
from zoneinfo import ZoneInfo

from .config import DEFAULTS
from .screen import IDLE_BORED, IDLE_CAMERA, IDLE_NIGHT, IDLE_NONE, IDLE_REST, build_frame
from .store import empty_state

SCREENS = {
    "overview": "Overzicht",
    "sessions": "Lopende sessies",
    "mrs": "Mijn MR's",
    "pipes": "Pipelines vandaag",
    "weather": "Weer",
    "usage": "Claude usage",
    "limit": "Claude-limiet bijna op",
    "pipeline_failed": "Pipeline gefaald",
    "mr_changes_requested": "Wijzigingen gevraagd",
    "client_comment": "Klant reageert",
    "claude_waiting": "Claude wacht",
    "permission": "Claude vraagt toestemming",
    "mr_approved": "MR goedgekeurd",
    "threads_resolved": "Threads opgelost",
    "senor_resolved": "Threads opgelost door Señor Code",
    "claude_done": "Claude klaar",
    "pipeline_success": "Pipeline geslaagd",
    "toast": "Toast: agent gestart",
    "agenda": "Agenda: afspraak over 14 min",
    "meeting": "Agenda: afspraak over 3 min",
    "deploy": "Deploy: loopt",
    "deploy_agenda": "Deploy: loopt, met afspraak",
    "deploy_success": "Deploy: live op productie",
    "deploy_failed": "Deploy: mislukt",
    "site_down": "Oh Dear: site plat",
    "site_up": "Oh Dear: site weer online",
    "tired": "Werkdag: Bliep wordt moe",
    "break": "Werkdag: tijd voor pauze",
    "day_done": "Werkdag: klaar voor vandaag",
    "level": "Level: Bliep met kroon",
    "level_up": "Level: level up",
    "webcam": "Webcam aan",
    "rest": "Rustscherm",
    "bored": "Verveeld",
    "night": "Nacht",
    "connect": "Verbinden: zoeken",
    "connected": "Verbinden: verbonden",
    "connect_lost": "Verbinden: verbinding kwijt",
    "battery": "Batterij bijna leeg",
}
# Screens the board draws on its own (no bridge data needed); the frame only asks for them.
MEET = "https://meet.google.com/"
# What a tap opens in the demos: the Meet button of the demo appointment, as alert and as agenda tile.
DEPLOY_URL = "https://gitlab.com/"
LINKS = {"demo-meeting": MEET, "demo-standup": MEET, "demo-deploy-run": DEPLOY_URL, "demo-site_down": "https://ohdear.app/"}
BOARD_SCREENS = {"connect", "connected", "connect_lost", "battery"}
WORKSPACE = os.path.expanduser(DEFAULTS["clients"]["root"])


def _agent(agent_id: str, name: str, model: str, tokens: int, running: bool) -> dict:
    return {"id": agent_id, "name": name, "model": model, "tokens": tokens, "running": running}


def _sessions(now: float) -> dict:
    return {
        "a": {"project": "acme/magento2", "folder": f"{WORKSPACE}/acme/magento2", "name": "Prijzen in zoekresultaten",
              "status": "waiting", "detail": "wil een commando uitvoeren", "since": now - 30, "files": [],
              "agents": [_agent("main", "hoofdagent", "Opus 5.5", 48200, True),
                         _agent("x1", "Explore", "Haiku 5.5", 12400, False),
                         _agent("x2", "Plan", "Sonnet 5.5", 21000, True)]},
        "b": {"project": "globex/magento2", "folder": f"{WORKSPACE}/globex/magento2", "name": "Migratie-scripts",
              "status": "working", "detail": "", "since": now - 400, "files": [],
              "agents": [_agent("main", "hoofdagent", "Sonnet 5.5", 31700, True),
                         _agent("x3", "general-purpose", "Sonnet 5.5", 9800, True)]},
        "c": {"project": "werkdisplay", "folder": f"{WORKSPACE}/werkdisplay", "name": "docs-update", "status": "done",
              "detail": "", "since": now - 900, "files": [],
              "agents": [_agent("main", "hoofdagent", "Opus 5.5", 6100, False)]},
    }


def _base(now: float) -> dict:
    state = empty_state()
    state["last_change"] = now
    state["usage"] = {
        "five_hour": {"pct": 42, "resets_at": int(now + 47 * 60)},
        "seven_day": {"pct": 41, "resets_at": int(now + 2 * 86400)},
    }
    state["gitlab"].update(configured=True, ok=True)
    state["gitlab"]["summary"] = {"my_open_mrs": 2, "approved": 1, "changes": 0, "pipelines_failed": 0,
                                  "pipelines_today": 5, "pipelines_ok": 5}
    state["gitlab"]["mrs"] = [
        {"project": "acme/magento2", "path": "acme/magento2", "iid": 482, "title": "Caching voor zoekresultaten",
         "ticket": 1234, "status": "approved"},
        {"project": "globex/magento2", "path": "globex/magento2", "iid": 479, "title": "Login-flow opschonen",
         "ticket": 877, "status": "denied"},
        {"project": "initech/magento2", "path": "initech/magento2", "iid": 51, "title": "Checkout: bezorgmomenten tonen",
         "ticket": 310, "status": "open"},
    ]
    state["gitlab"]["pipes"] = [
        {"status": "running", "ref": "feature/1234-caching", "path": "acme/magento2", "at": now - 120},
        {"status": "success", "ref": "main", "path": "acme/zoekdienst", "at": now - 1500},
        {"status": "success", "ref": "feature/877-login", "path": "globex/magento2", "at": now - 3600},
        {"status": "success", "ref": "develop", "path": "initech/magento2", "at": now - 7200},
    ]
    state["weather"] = {"temp": 7, "code": 2, "is_day": True, "min": 3, "max": 8, "precip_pct": 20, "wind_bft": 3,
                        "rain": _lunch_rain(now), "updated": now, **_forecast(now)}
    return state


def _forecast(now: float) -> dict:
    """Hourly strip, a shower in the next two hours and today's sun for the weather screen."""
    hour = int(now // 3600 * 3600)
    codes = [2, 3, 80, 61, 3, 2, 1, 1]
    hours = [[hour + 3600 * i, code, True, 7 + (i % 3) - 1, [10, 20, 60, 70, 30, 10, 5, 0][i]]
             for i, code in enumerate(codes)]
    slot = int(now // 900 * 900) + 900
    shower = [0.0, 0.0, 0.0, 0.2, 0.6, 1.1, 0.4, 0.1]
    tz = ZoneInfo(DEFAULTS["work"]["tz"])
    day = datetime.fromtimestamp(now, tz)
    return {"hours": hours, "rain_next": [[slot + 900 * i, mm] for i, mm in enumerate(shower)],
            "sunrise": day.replace(hour=8, minute=31).timestamp(), "sunset": day.replace(hour=16, minute=29).timestamp()}


def _lunch_rain(now: float) -> list[list[float]]:
    """Rain around 13:00 today: the demos show the lunch line until the lunch window has passed."""
    tz = ZoneInfo(DEFAULTS["work"]["tz"])
    lunch = datetime.fromtimestamp(now, tz).replace(hour=13, minute=0, second=0, microsecond=0)
    return [[lunch.timestamp() - 900 * i, 0.4] for i in range(2)]


def _event(kind: str, now: float, **fields) -> dict:
    return {"id": f"demo-{kind}", "kind": kind, "at": now - 180, "active": True, **fields}


def _gitlab_events(name: str, now: float) -> list[dict]:
    if name == "pipeline_failed":
        return [_event(name, now, path="acme/zoekdienst", ref="main", job="unit-tests")]
    if name == "mr_changes_requested":
        return [_event(name, now, path="globex/magento2", iid=479, title="Login-flow opschonen", ticket=877)]
    if name == "client_comment":
        return [_event(name, now, path="acme/magento2", iid=1234, title="Zoekresultaten tonen geen prijzen",
                       names=["Sanne de Vries"])]
    if name == "pipeline_success":
        return [_event(name, now - 20, path="acme/zoekdienst", ref="main") | {"at": now - 20}]
    if name == "deploy_success":
        return [_event(name, now - 20, path="acme/magento2", ref="master") | {"at": now - 20}]
    if name == "deploy_failed":
        return [_event(name, now, path="acme/magento2", ref="master", job="deploy:production")]
    if name in ("threads_resolved", "senor_resolved"):
        by = "Señor Code" if name == "senor_resolved" else "Sanne de Vries"
        return [_event(name, now - 60, path="globex/magento2", iid=512, title="Voorraad per filiaal tonen", ticket=903,
                       threads=3, by=by) | {"at": now - 60}]
    if name == "mr_approved":
        return [_event(name, now - 20, path="acme/magento2", iid=482, title="Caching voor zoekresultaten",
                       ticket=1234, approvals="2/2", mergeable=True) | {"at": now - 20}]
    return []


def state_for(name: str, now: float) -> dict:
    state = _base(now)
    state["gitlab"]["events"] = _gitlab_events(name, now)
    if name == "pipeline_failed":
        state["gitlab"]["summary"].update(pipelines_failed=1, pipelines_ok=4)
    if name in {"sessions", "claude_waiting", "toast"}:
        state["sessions"] = _sessions(now)
    if name in {"sessions", "toast"}:
        state["sessions"]["a"]["status"] = "working"  # no waiting alert on top of these screens
    if name == "claude_waiting":
        state["sessions"]["b"].update(status="waiting", detail="heeft een vraag voor je", since=now - 120)
        state["sessions"]["a"]["question"] = ("Zal ik de migratie meteen ook op de staging-database draaien, of wil "
                                              "je eerst de SQL zien?")
    if name == "permission":
        state["sessions"] = {"a": {**_sessions(now)["a"], "permission": "demo-permission",
                                   "question": "$ bin/magento cache:flush && rm -rf generated/code/Acme"}}
    if name == "claude_done":
        state["sessions"] = {"c": {**_sessions(now)["c"], "since": now - 10, "files": ["a", "b", "c", "d"]}}
    if name in {"usage", "limit"}:
        state["usage"]["five_hour"]["pct"] = 86
    state["weather"]["rain"] = sorted(state["weather"]["rain"] + state["weather"].pop("rain_next"))
    if name == "site_down":
        state["ohdear"] = {"down": {"1": {"label": "acme.nl", "url": "https://acme.nl", "since": now - 240}}, "up": {}}
    if name == "site_up":
        state["ohdear"] = {"down": {}, "up": {"1": {"label": "acme.nl", "url": "https://acme.nl", "since": now - 420,
                                                    "at": now - 5}}}
    if name in {"deploy", "deploy_agenda"}:
        state["gitlab"]["deploys"] = [{"id": "demo-deploy-run", "path": "acme/magento2", "ref": "master", "pct": 62,
                                       "stage": "deploy", "job": "deploy:production", "url": DEPLOY_URL,
                                       "started": now - 240}]
        state["sessions"] = _sessions(now)
        state["sessions"]["a"]["status"] = "working"
    if name in {"agenda", "meeting", "deploy_agenda", "webcam"}:
        start = now + (3 if name == "meeting" else 14) * 60 + 30
        state["calendar"]["events"] = [{"id": "demo-standup", "title": "Stand-up team Magento", "start": start,
                                        "end": start + 15 * 60, "meet": MEET}]
    if name in {"tired", "break"}:
        worked = (100 if name == "tired" else 122) * 60
        state["streak"] = {"since": now - worked, "seen": now}
    if name == "day_done":
        state["day"] = {"date": "demo", "start": now - 8 * 3600 - 120, "sessions": [str(i) for i in range(9)],
                        "files": [f"/demo/{i}.php" for i in range(63)]}
        state["gitlab"]["events"] = [  # earlier today: their own alerts are long gone
            _event("deploy_success", now, path="acme/magento2", ref="master") | {"at": now - 3 * 3600},
            _event("mr_approved", now, path="acme/magento2", iid=482, title="Caching") | {"at": now - 2 * 3600}]
    if name == "level":  # level 8, crown unlocked today; 2840 XP = 2800 for level 8 + 40
        state["level"] = {"xp": 2840, "seen": {}, "up": {"level": 8, "at": now - 3600}}
    if name == "webcam":
        state["desk"] = {"camera": True, "camera_since": now - 12 * 60}
    if name == "level_up":  # just reached level 4: headphones
        state["level"] = {"xp": 620, "seen": {}, "up": {"level": 4, "at": now - 20}}
    if name == "toast":
        state["toasts"] = [{"kind": "agent", "sid": "b", "name": "general-purpose", "at": now - 1}]
    if name in {"rest", "bored"}:
        state["last_change"] = now - 25 * 60
    return state


def frame_for(name: str, cfg: dict, now: float) -> dict:
    frame = build_frame(state_for(name, now), cfg, now)
    levels = {"rest": IDLE_REST, "bored": IDLE_BORED, "night": IDLE_NIGHT, "webcam": IDLE_CAMERA}
    frame["idle"] = levels.get(name, IDLE_NONE)
    if name in {"sessions", "mrs", "pipes", "weather", "usage"}:
        frame["s"] = name
    if name == "usage":  # the bars only, without the limit card
        frame.pop("lm", None)
        frame["al"] = 0
    if name in BOARD_SCREENS:
        frame["dm"] = name
    if frame.get("ev", {}).get("pm"):  # a swipe answers the demo: it ends it
        frame["ev"]["pm"] = f"demo-{name}"
    # A stable demo id: the board pulses when the demo is chosen, not on every repeated frame.
    frame["ack"] = f"demo-{name}" if frame.get("al") else ""
    return frame

