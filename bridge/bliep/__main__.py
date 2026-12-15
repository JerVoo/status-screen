"""Bliep bridge: combines Claude Code and GitLab into one frame and sends it to the board over BLE."""

from __future__ import annotations

import argparse
import json
import logging
import signal
import threading
import time

from gi.repository import GLib

from . import agenda, claude, config, demo, desk, gitlab, level, links, ohdear, ota, permission, weather, workday
from .agents import Scanner
from .ble import BleLink
from . import screen
from .screen import build_frame, encode
from .server import make_server
from .store import Store

log = logging.getLogger("bliep")

HEARTBEAT = 60
TICK = 5
SAVE_EVERY = 10
CAMERA_EVERY = 15  # seconds; a scan of /proc costs about 15 ms


class Bridge:
    def __init__(self) -> None:
        self.cfg = config.load()
        self.cfg_mtime = config.mtime()
        self.store = Store()
        self.scanner = Scanner()
        self.poller = gitlab.Poller(self.store, lambda: self.cfg)
        self.weather = weather.Poller(self.store, lambda: self.cfg)
        self.agenda = agenda.Poller(self.store, lambda: self.cfg)
        self.ohdear = ohdear.Poller(self.store, lambda: self.cfg)
        self.pollers = {"gitlab": self.poller, "weather": self.weather, "agenda": self.agenda, "ohdear": self.ohdear}
        self.link = BleLink(lambda: self.cfg["device"].get("address", ""), self.on_board_message)
        self.updater = ota.Updater(self.link.write_update, self.link.packet_size, lambda: self.link.connected)
        self.demo_name = ""
        self.demo_until = 0.0
        self.last_payload = b""
        self.last_sent = 0.0
        self.dirty = False
        self.last_save = 0.0
        self.board: dict = {}
        self.idle = workday.IdleMonitor()
        self.permissions = permission.Permissions(self.store, lambda: self.cfg["work"]["start"])
        self.last_idle_check = 0.0
        self.last_camera_check = 0.0
        self.levelled_poll = None  # the GitLab poll whose events earned XP already
        self.screen_lock = desk.ScreenLock(lambda locked: self.set_desk("locked", locked))
        self.store.on_change(self.schedule_push)

    # --- frame ---------------------------------------------------------
    def frame(self) -> dict:
        now = time.time()
        if self.demo_name and now < self.demo_until:
            return demo.frame_for(self.demo_name, self.cfg, now)
        self.demo_name = ""
        return build_frame(self.store.snapshot(), self.cfg, now)

    def schedule_push(self) -> None:
        self.dirty = True
        GLib.idle_add(self.push)

    def push(self, force: bool = False) -> bool:
        if self.updater.active:
            return False  # the board only does the update now
        frame = self.frame()
        payload = json.dumps({k: v for k, v in frame.items() if k != "t"}, ensure_ascii=False, separators=(",", ":"))
        now = time.time()
        stale = now - self.last_sent >= HEARTBEAT
        if force or stale or payload.encode() != self.last_payload:
            self.last_payload = payload.encode()
            self.last_sent = now
            self.link.send(encode(frame))
        return False

    # --- board messages ----------------------------------------------------
    def on_board_message(self, message: dict) -> None:
        kind = message.get("t")
        log.log(logging.DEBUG if kind == "ota" else logging.INFO, "Bordje: %s", message)
        if kind == "ack":
            self.handle_ack(str(message.get("id", "")), open_page=True)
        if kind == "dismiss":  # swiped away, or tapped next to its button: close without opening anything
            self.handle_ack(str(message.get("id", "")), open_page=False)
        if kind in ("allow", "deny"):  # swiped right or left on a permission prompt
            self.answer_permission(str(message.get("id", "")), kind == "allow")
        if kind == "ota":
            self.updater.on_message(message)
        if kind == "open":  # the Meet button of the appointment in the middle row
            self.open_link(str(message.get("id", "")))
        if kind == "touch":
            self.store.touch()
        if kind == "bat":
            self.board["battery"] = {k: message.get(k) for k in ("present", "pct", "chg", "usb")}
            self.board["battery"]["at"] = time.time()
        if kind in ("hello", "pairing"):  # the board's pairing window: only then may the bridge pair anew
            self.link.board_pairing = bool(message.get("pairing" if kind == "hello" else "open"))
        if kind == "hello":
            self.board["fw"] = message.get("fw", "")
            self.board["part"] = message.get("part", "")
            self.updater.on_hello(message)
            self.push(force=True)

    def handle_ack(self, event_id: str, open_page: bool) -> None:
        """A tap on the board (opens the GitLab page) or the close button in the companion (does not)."""
        if event_id.startswith("demo-"):
            self.end_demo()  # closing a demo alert ends the demo
            if open_page:
                self.open_link(event_id)
            return
        if open_page and not self.store.is_acked(event_id):  # a second tap before the next frame: no second tab
            self.open_link(event_id)
        self.store.ack(event_id)

    def end_demo(self) -> None:
        self.demo_name = ""
        GLib.idle_add(self.push, True)

    def answer_permission(self, key: str, allow: bool) -> None:
        if key.startswith("demo-"):
            self.end_demo()
            return
        if not self.permissions.answer(key, allow):
            log.info("Geen openstaande toestemming meer voor %s", key)

    def open_link(self, event_id: str) -> None:
        """Tapping an alert opens its page: MR, ticket comment, failed job or the Meet of an appointment."""
        snapshot = self.store.snapshot()
        pages = {e["id"]: e.get("url", "") for e in snapshot["gitlab"]["events"]}
        meetings = snapshot.get("calendar", {}).get("events", [])
        pages.update({screen.meeting_id(e): e.get("meet", "") for e in meetings})
        pages.update({e["id"]: e.get("meet", "") for e in meetings})  # the agenda tile names the appointment itself
        pages.update({d["id"]: d.get("url", "") for d in snapshot["gitlab"].get("deploys") or []})
        sites = snapshot.get("ohdear") or {}
        for kind in ("down", "up"):
            pages.update({screen.site_alert_id(kind, k, s): s.get("url", "") for k, s in (sites.get(kind) or {}).items()})
        pages.update(demo.LINKS)
        links.open_web(pages.get(event_id, ""))

    # --- periodic housekeeping ----------------------------------------------
    def tick(self) -> bool:
        # An exception would make GLib drop this timer for good: no heartbeat, agents or saving any more.
        try:
            self._tick()
        except Exception:  # noqa: BLE001
            log.exception("Tick mislukt")
        return True

    def _tick(self) -> None:
        if config.mtime() != self.cfg_mtime:
            self.reload()
        claude.prune(self.store)
        claude.refresh_agents(self.store, self.scanner)
        now = time.time()
        with self.store.lock:
            earned, self.levelled_poll = level.from_poll(self.store.data, now, self.levelled_poll)
        if earned:
            self.store.changed()
        if now - self.last_camera_check >= CAMERA_EVERY:
            self.last_camera_check = now
            self.set_desk("camera", desk.camera_in_use())
        if now - self.last_idle_check >= workday.CHECK_EVERY:
            self.last_idle_check = now
            self.idle.ask(lambda idle: workday.check(self.store, idle, time.time()))
        self.push()
        if self.dirty and time.time() - self.last_save >= SAVE_EVERY:
            self.store.save()
            self.dirty = False
            self.last_save = time.time()

    def set_desk(self, key: str, value: bool) -> None:
        """A locked screen or a webcam in use changed (not kept on disk: the store only loads its known keys)."""
        with self.store.lock:
            state = self.store.data.setdefault("desk", {})
            before = state.get(key)
            if before == value:
                return
            state[key] = value
            if key == "camera" and value:
                state["camera_since"] = time.time()
        if before is not None:
            log.info("Bureau: %s %s", key, "aan" if value else "uit")
        self.store.changed(significant=desk.is_return(key, before, value))

    def reload(self) -> bool:
        self.cfg = config.load()
        self.cfg_mtime = config.mtime()
        log.info("Instellingen opnieuw geladen")
        self.wake_pollers()
        GLib.idle_add(self.push, True)
        return False

    def wake_pollers(self) -> None:
        for poller in self.pollers.values():
            poller.wakeup.set()

    # --- HTTP routes -----------------------------------------------------------
    def status(self, _payload: dict) -> dict:
        snapshot = self.store.snapshot()
        frame = self.frame()
        gl = snapshot["gitlab"]
        return {
            "ble": {"status": self.link.status, "connected": self.link.connected, "error": self.link.last_error,
                    "address": self.cfg["device"].get("address", "")},
            "board": self.board,
            "update": self.updater.state,
            "gitlab": {k: gl.get(k) for k in ("configured", "ok", "error", "last_poll", "summary", "mrs")},
            "events": [e for e in gl["events"] if e.get("active")],
            "screen": frame.get("ev", {}).get("ti", "").replace("\n", " ") or frame["s"],
            "idle": frame["idle"],
            "demo": self.demo_name,
            "sessions": snapshot["sessions"],
            "usage": snapshot["usage"],
            "weather": {k: v for k, v in snapshot["weather"].items() if k not in ("rain", "hours")} | {"frame": frame.get("wx")},
            "agenda": {k: snapshot.get("calendar", {}).get(k) for k in ("ok", "error", "configured", "events")},
            "ohdear": {k: snapshot.get("ohdear", {}).get(k) for k in ("ok", "error", "configured", "sites", "down")},
            "day": snapshot.get("day", {}) | {"worked": round(workday.work_streak(snapshot, time.time()))},
            "level": dict(zip(("level", "xp", "need"), level.current(snapshot))),
            "frame": {k: frame.get(k) for k in ("ack", "ov", "ss", "us", "ev", "to", "mr", "pl", "wx", "wd", "lm")},
        }

    def state(self, _payload: dict) -> dict:
        snapshot = self.store.snapshot()
        snapshot["gitlab"].pop("seen", None)
        return snapshot

    def set_demo(self, payload: dict) -> dict:
        name = payload.get("screen", "")
        if name and name not in demo.SCREENS:
            raise ValueError(f"onbekend demo-scherm: {name}")
        self.demo_name = name
        self.demo_until = time.time() + int(payload.get("seconds", 120))
        GLib.idle_add(self.push, True)
        return {"ok": True, "screens": demo.SCREENS}

    def ack(self, payload: dict) -> dict:
        self.handle_ack(str(payload["id"]), open_page=False)
        return {"ok": True}

    def start_update(self, payload: dict) -> dict:
        """Reads and checks the image here (HTTP thread); the sending runs on the main loop."""
        image = ota.read_image(str(payload.get("path", "")))
        self.updater.prepare(image, self.board)
        GLib.idle_add(self.updater.begin)
        return {"ok": True, "version": image.version}

    def routes(self) -> tuple[dict, dict]:
        get = {
            "/status": self.status,
            "/state": self.state,
            "/frame": lambda _p: self.frame(),
            "/demo": lambda _p: {"screens": demo.SCREENS},
        }
        post = {
            "/claude/event": lambda p: claude.handle_event(self.store, p, work_start=self.cfg["work"]["start"]),
            "/claude/usage": lambda p: claude.handle_usage(self.store, p),
            "/claude/permission": self.permissions.request,
            "/ack": self.ack,
            "/reload": lambda _p: {"ok": bool(GLib.idle_add(self.reload))},
            "/demo": self.set_demo,
            "/pair": lambda _p: {"ok": bool(GLib.idle_add(self.link.pair))},
            "/gitlab/poll": lambda _p: self.poller.wakeup.set(),
            "/firmware": self.start_update,
            "/firmware/abort": lambda _p: {"ok": bool(GLib.idle_add(self.updater.abort))},
        }
        return get, post

    # --- run -------------------------------------------------------------------
    def run(self) -> None:
        stop = threading.Event()
        get, post = self.routes()
        server = make_server(int(self.cfg["port"]), get, post)
        threading.Thread(target=server.serve_forever, name="http", daemon=True).start()
        for name, poller in self.pollers.items():
            threading.Thread(target=poller.run, args=(stop,), name=name, daemon=True).start()
        self.link.start()
        self.screen_lock.start()
        GLib.timeout_add_seconds(TICK, self.tick)
        loop = GLib.MainLoop()
        for sig in (signal.SIGINT, signal.SIGTERM):
            GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, sig, loop.quit)
        log.info("Bliep-bridge luistert op http://127.0.0.1:%s", self.cfg["port"])
        loop.run()
        stop.set()
        self.wake_pollers()
        server.shutdown()
        self.store.save()


def main() -> None:
    parser = argparse.ArgumentParser(prog="bliep-bridge")
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args()
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(asctime)s %(name)s %(levelname)s %(message)s")
    Bridge().run()


if __name__ == "__main__":
    main()
