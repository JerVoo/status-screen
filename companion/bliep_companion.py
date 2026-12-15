#!/usr/bin/python3
"""Bliep companion: GTK app to enter the settings, pick the board and see the bridge status."""

from __future__ import annotations

import functools
import json
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from collections.abc import Callable
from pathlib import Path

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")

from gi.repository import Adw, Gdk, Gio, GLib, GObject, Gtk  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))

from bliep import ble, config, demo, gitlab, level, links, ota  # noqa: E402
from tray import ICONS, Tray  # noqa: E402

APP_ID = "nl.elgentos.Bliep"
TRAY_ICON = f"{APP_ID}-tray"
TRAY_WAIT_SECONDS = 15  # at login GNOME Shell may show its tray later than the app starts
NARROW = "max-width: 620sp"  # below this the tab list folds away behind a back button
DAYS = ["ma", "di", "wo", "do", "vr", "za", "zo"]
SCAN_SECONDS = 8
FIRMWARE_FILE = Path(__file__).resolve().parents[1] / "firmware" / "build" / "bliep.bin"
UPDATE_TEXT = {"starting": "starten…", "sending": "versturen", "checking": "bordje controleert de firmware…",
               "restarting": "bordje start opnieuw…", "done": "klaar: nieuwe versie draait", "error": "mislukt"}
UPDATE_RUNNING = {"starting", "sending", "checking", "restarting"}
UPDATE_IDLE = {"state": "idle", "pct": 0, "error": "", "version": "", "seconds": 0}
SERVICE = "bliep-bridge.service"
GEOCODE_URL = "https://geocoding-api.open-meteo.com/v1/search"
SOUNDS_DIR = Path(__file__).resolve().parents[1] / "design" / "sounds"
SOUNDS = [("battery_low", "Batterij bijna leeg", "Zakt weg en valt stil"),
          ("claude_limit", "Claude-limiet bijna bereikt", "Versnellend getik, dan een vragend belletje"),
          ("site_down", "Website offline", "Twee alarmtonen, dan een haperend signaal dat wegvalt"),
          ("connected", "Bluetooth verbonden", "Drie tonen omhoog"),
          ("disconnected", "Bluetooth verbroken", "Twee tonen omlaag die wegzakken")]


def bridge_url(cfg: dict, path: str) -> str:
    return f"http://127.0.0.1:{cfg['port']}{path}"


def bridge_request(cfg: dict, path: str, payload: dict | None = None) -> dict:
    data = None if payload is None else json.dumps(payload).encode()
    request = urllib.request.Request(bridge_url(cfg, path), data=data, headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=2) as response:
        return json.loads(response.read())


def bridge_error(exc: urllib.error.HTTPError) -> str:
    """The bridge's own reason for a refusal ({"error": ...}), else the HTTP reason."""
    try:
        body = json.loads(exc.read() or b"{}")
    except (ValueError, OSError):
        body = None
    return (body.get("error") if isinstance(body, dict) else "") or str(exc.reason)


CLAUDE_SETTINGS = Path.home() / ".claude" / "settings.json"


def hooks_installed() -> bool:
    try:
        stat = CLAUDE_SETTINGS.stat()
        return _hooks_in(stat.st_mtime_ns, stat.st_size)
    except OSError:
        return False


@functools.lru_cache(maxsize=1)
def _hooks_in(_mtime: int, _size: int) -> bool:
    """Read again only when the file changed (the status refreshes every 2 s)."""
    return "bliep-hook.sh" in CLAUDE_SETTINGS.read_text()


class Window(Adw.ApplicationWindow):
    def __init__(self, app: Adw.Application) -> None:
        super().__init__(application=app, title="Bliep", default_width=860, default_height=720, width_request=360,
                         height_request=400)
        self.cfg = config.load()
        self.sound_player: Gtk.MediaFile | None = None
        self.toasts = Adw.ToastOverlay()
        self.stack = Gtk.Stack(transition_type=Gtk.StackTransitionType.CROSSFADE)
        tabs = [("now", "Nu", "view-list-symbolic", self._now_page()),
                ("status", "Status", "utilities-system-monitor-symbolic", self._status_page()),
                ("board", "Bordje", "bluetooth-symbolic", self._board_page()),
                ("gitlab", "GitLab", "network-server-symbolic", self._gitlab_page()),
                ("work", "Werktijden", "alarm-symbolic", self._work_page()),
                ("places", "Klanten & weer", "weather-few-clouds-symbolic", self._places_page())]
        self.titles = {name: title for name, title, _icon, _page in tabs}
        for name, title, _icon, page in tabs:
            self.stack.add_titled(page, name, title)
        self.split = Adw.NavigationSplitView(sidebar=self._sidebar(tabs), content=self._content())
        self.toasts.set_child(self.split)
        self.set_content(self.toasts)
        narrow = Adw.Breakpoint.new(Adw.BreakpointCondition.parse(NARROW))
        narrow.add_setter(self.split, "collapsed", GObject.Value(GObject.TYPE_BOOLEAN, True))
        self.add_breakpoint(narrow)
        GLib.timeout_add_seconds(2, self.refresh_status)
        self.refresh_status()

    # --- tabs on the left ------------------------------------------------------------
    def _sidebar(self, tabs: list[tuple[str, str, str, Gtk.Widget]]) -> Adw.NavigationPage:
        self.tab_list = Gtk.ListBox(css_classes=["navigation-sidebar"])
        for name, title, icon, _page in tabs:
            line = Gtk.Box(spacing=12, margin_start=6, margin_end=6, margin_top=6, margin_bottom=6)
            line.append(Gtk.Image(icon_name=icon))
            line.append(Gtk.Label(label=title, xalign=0))
            self.tab_list.append(Gtk.ListBoxRow(child=line, name=name))
        self.tab_list.connect("row-activated", self.on_tab)
        self.tab_list.select_row(self.tab_list.get_row_at_index(0))
        view = Adw.ToolbarView(content=Gtk.ScrolledWindow(child=self.tab_list,
                                                          hscrollbar_policy=Gtk.PolicyType.NEVER))
        view.add_top_bar(Adw.HeaderBar())
        return Adw.NavigationPage(title="Bliep", child=view)

    def _content(self) -> Adw.NavigationPage:
        header = Adw.HeaderBar()
        save = Gtk.Button(label="Opslaan", css_classes=["suggested-action"])
        save.connect("clicked", self.on_save)
        header.pack_end(save)
        view = Adw.ToolbarView(content=self.stack)
        view.add_top_bar(header)
        self.content_page = Adw.NavigationPage(title=self.titles[self.stack.get_visible_child_name()], child=view)
        return self.content_page

    def on_tab(self, _list: Gtk.ListBox, row: Gtk.ListBoxRow) -> None:
        self.stack.set_visible_child_name(row.get_name())
        self.content_page.set_title(self.titles[row.get_name()])
        self.split.set_show_content(True)

    def toast(self, text: str) -> None:
        self.toasts.add_toast(Adw.Toast(title=text, timeout=4))

    def bridge_action(self, path: str, payload: dict, done: str = "", refused: str = "Mislukt",
                      failed: Callable[[], None] | None = None) -> None:
        """Posts to the bridge off the main loop (a hanging bridge would freeze the window) and toasts the outcome."""
        def work() -> None:
            message = done
            try:
                bridge_request(self.cfg, path, payload)
            except urllib.error.HTTPError as exc:
                message = f"{refused}: {bridge_error(exc)}"
            except (urllib.error.URLError, OSError) as exc:
                message = f"Bridge niet bereikbaar: {exc}"
            except Exception as exc:  # noqa: BLE001 - a broken answer: still say so instead of failing silently
                message = f"{refused}: {exc}"
            if message is not done and failed:
                GLib.idle_add(failed)
            if message:
                GLib.idle_add(self.toast, message)

        threading.Thread(target=work, daemon=True).start()

    # --- status ------------------------------------------------------------------
    def _status_page(self) -> Adw.PreferencesPage:
        page = Adw.PreferencesPage()
        bridge = Adw.PreferencesGroup(title="Bridge")
        self.row_bridge = Adw.ActionRow(title="Bridge", subtitle="…")
        restart = Gtk.Button(label="Herstarten", valign=Gtk.Align.CENTER)
        restart.connect("clicked", lambda _b: self.systemctl("restart"))
        self.row_bridge.add_suffix(restart)
        self.row_ble = Adw.ActionRow(title="Bluetooth", subtitle="…")
        self.row_battery = Adw.ActionRow(title="Accu bordje", subtitle="…")
        self.row_gitlab = Adw.ActionRow(title="GitLab", subtitle="…")
        self.row_screen = Adw.ActionRow(title="Scherm nu", subtitle="…")
        self.row_weather = Adw.ActionRow(title="Weer", subtitle="…")
        self.row_agenda = Adw.ActionRow(title="Agenda", subtitle="…")
        self.row_ohdear_status = Adw.ActionRow(title="Oh Dear", subtitle="…")
        self.row_level = Adw.ActionRow(title="Bliep", subtitle="…")
        for row in (self.row_bridge, self.row_ble, self.row_battery, self.row_gitlab, self.row_screen, self.row_weather,
                    self.row_agenda, self.row_ohdear_status, self.row_level):
            bridge.add(row)
        page.add(bridge)

        demo_group = Adw.PreferencesGroup(title="Demo", description="Toon een scherm 2 minuten op het bordje.")
        self.demo_keys = list(demo.SCREENS)
        self.demo_row = Adw.ComboRow(title="Scherm", model=Gtk.StringList.new(list(demo.SCREENS.values())))
        show = Gtk.Button(label="Toon", valign=Gtk.Align.CENTER)
        show.connect("clicked", self.on_demo)
        self.demo_row.add_suffix(show)
        demo_group.add(self.demo_row)
        page.add(demo_group)

        claude = Adw.PreferencesGroup(title="Claude Code")
        self.row_hooks = Adw.ActionRow(title="Hooks en statusline")
        claude.add(self.row_hooks)
        page.add(claude)
        return page

    def refresh_status(self) -> bool:
        if self.get_visible():  # hidden in the tray: no need to ask the bridge every 2 s
            threading.Thread(target=self._fetch_status, daemon=True).start()
        return True

    def _fetch_status(self) -> None:
        try:
            status = bridge_request(self.cfg, "/status")
        except (urllib.error.URLError, OSError, ValueError):
            status = None
        GLib.idle_add(self._show_status, status)

    def _show_status(self, status: dict | None) -> bool:
        installed = hooks_installed()
        self.row_hooks.set_subtitle("geïnstalleerd" if installed else "niet geïnstalleerd: draai claude-hooks/install.sh")
        if status is None:
            self.row_bridge.set_subtitle(f"niet bereikbaar op poort {self.cfg['port']}")
            for row in (self.row_ble, self.row_battery, self.row_gitlab, self.row_screen, self.row_weather, self.row_agenda,
                        self.row_ohdear_status, self.row_level):
                row.set_subtitle("—")
            self._show_now(None)
            return False
        self.row_bridge.set_subtitle("draait" + (f" · demo: {status['demo']}" if status["demo"] else ""))
        ble_info = status["ble"]
        self.row_ble.set_subtitle(ble_info["status"] + (f" · {ble_info['error']}" if ble_info["error"] and not ble_info["connected"] else ""))
        self.row_battery.set_subtitle(self._battery_text(status["board"].get("battery")))
        self.row_gitlab.set_subtitle(self._gitlab_text(status["gitlab"]))
        self.row_screen.set_subtitle(f"{status['screen']}" + (f" · {IDLE_TEXT.get(status['idle'], '')}" if status["idle"] else ""))
        self.row_weather.set_subtitle(self._weather_text(status["weather"]))
        self.row_agenda.set_subtitle(GLib.markup_escape_text(self._agenda_text(status.get("agenda") or {})))
        self.row_ohdear_status.set_subtitle(GLib.markup_escape_text(self._ohdear_text(status.get("ohdear") or {})))
        self.row_level.set_subtitle(self._level_text(status.get("level") or {}, (status["frame"].get("ov") or {})))
        self._show_update(status["board"], status.get("update") or UPDATE_IDLE)
        self._show_now(status)
        return False

    @staticmethod
    def _level_text(info: dict, overview: dict) -> str:
        if not info:
            return "—"
        text = f"level {info['level']} · {info['xp']}/{info['need']} XP naar level {info['level'] + 1}"
        worn = (overview.get("acc") or [""])[0]
        return text + (f" · draagt vandaag: {ACCESSORY_TEXT.get(worn, worn)}" if worn else "")

    @staticmethod
    def _ohdear_text(info: dict) -> str:
        if not info.get("configured"):
            return "niet gekoppeld: vul het token in bij GitLab › Oh Dear"
        if not info.get("ok"):
            return f"ophalen mislukt ({info.get('error') or 'onbekend'})"
        down = [s["label"] for s in (info.get("down") or {}).values()]
        if down:
            return f"{len(down)} plat: {', '.join(down)}"
        return f"gekoppeld · {info.get('sites', 0)} sites, alles online"

    @staticmethod
    def _agenda_text(info: dict) -> str:
        if not info.get("configured"):
            return "niet gekoppeld: vul het iCal-adres in bij Klanten & weer"
        if not info.get("ok"):
            return f"ophalen mislukt ({info.get('error') or 'onbekend'})"
        upcoming = [e for e in info.get("events") or [] if e["start"] > time.time()]
        if not upcoming:
            return "gekoppeld · geen afspraken in de komende 36 uur"
        first = upcoming[0]
        return f"gekoppeld · volgende: {first['title']} om {time.strftime('%H:%M', time.localtime(first['start']))}"

    @staticmethod
    def _weather_text(weather: dict) -> str:
        wx = weather.get("frame") or {}
        if not wx:
            return weather.get("error") or "nog geen gegevens"
        parts = [wx["t"], wx["d"], wx["w"], wx["r"], wx.get("l", "")]
        return " · ".join(p for p in parts if p)

    # --- now -----------------------------------------------------------------------
    def _now_page(self) -> Adw.PreferencesPage:
        self.now_page = Adw.PreferencesPage()
        self.now_groups: list[Adw.PreferencesGroup] = []
        self.now_signature = ""
        return self.now_page

    def _show_now(self, status: dict | None) -> None:
        """Rebuilds the overview of what the board knows, only when it changed (no flicker)."""
        frame = (status or {}).get("frame") or {}
        signature = json.dumps([frame.get(k) for k in ("ss", "mr", "pl", "ev", "lm", "ack")] + [(status or {}).get("events")],
                               sort_keys=True, default=str)
        if signature == self.now_signature:
            return
        self.now_signature = signature
        for group in self.now_groups:
            self.now_page.remove(group)
        self.now_groups = []
        if status is None:
            self._now_group("Bridge niet bereikbaar", [])
            return
        self._now_alerts(frame.get("ev"), status.get("events", []), (frame.get("ack") or "").split("|"))
        self._now_limit(frame.get("lm"), frame.get("ack") or "")
        self._now_sessions(frame.get("ss") or {})
        self._now_list(frame.get("mr") or {}, "Geen open MR's")
        self._now_list(frame.get("pl") or {}, "Nog geen pipelines vandaag")

    def _now_group(self, title: str, rows: list[Gtk.Widget], description: str = "") -> None:
        group = Adw.PreferencesGroup(title=GLib.markup_escape_text(title), description=description)
        for row in rows:
            group.add(row)
        self.now_page.add(group)
        self.now_groups.append(group)

    @staticmethod
    def _row(title: str, subtitle: str = "", suffix: str = "") -> Adw.ActionRow:
        row = Adw.ActionRow(title=GLib.markup_escape_text(title), subtitle=GLib.markup_escape_text(subtitle))
        if suffix:
            row.add_suffix(Gtk.Label(label=suffix, css_classes=["dim-label"]))
        return row

    def _now_alerts(self, alert: dict | None, events: list[dict], shown: list[str]) -> None:
        rows = []
        if alert:
            cards = " / ".join(" · ".join(filter(None, card)) for card in alert["cd"])
            rows.append(self._row(alert["ti"].replace("-\n", "").replace("\n", " "), cards, "op het scherm"))
        for event in events:
            if event["id"] in shown:
                continue
            first, _, second = (event.get("body") or "").partition("\n")
            row = self._row(KIND_TEXT.get(event["kind"], event["kind"]), " · ".join(filter(None, [first, second])))
            if links.is_web(event.get("url")):
                button = Gtk.Button(icon_name="web-browser-symbolic", valign=Gtk.Align.CENTER, tooltip_text="Openen")
                button.connect("clicked", lambda _b, url=event["url"]: links.open_web(url))
                row.add_suffix(button)
            rows.append(row)
        self._now_group("Meldingen", rows or [self._row("Geen open meldingen")])

    def _now_limit(self, limit: list | None, ack: str) -> None:
        """The Claude limit card the board shows; closing it here closes it on the board too."""
        if not limit:
            return
        _pct, title, line = limit
        row = self._row(title, line, "op het scherm")
        button = Gtk.Button(icon_name="window-close-symbolic", valign=Gtk.Align.CENTER, tooltip_text="Sluiten")
        button.connect("clicked", lambda _b: self.on_close_limit(ack))
        row.add_suffix(button)
        self._now_group("Claude-limiet", [row])

    def on_close_limit(self, ack: str) -> None:
        self.bridge_action("/ack", {"id": ack})

    def _now_sessions(self, block: dict) -> None:
        rows = []
        for client, title, badge, _color, agents in block.get("r", []):
            expander = Adw.ExpanderRow(title=GLib.markup_escape_text(f"{client} · {title}"),
                                       subtitle=GLib.markup_escape_text(badge.lower()))
            for name, running, model, _model_color, tokens in agents:
                expander.add_row(self._row(name, f"{model} · {'actief' if running else 'klaar'}", f"{tokens} tokens"))
            rows.append(expander)
        footer = " · ".join(filter(None, block.get("f", [])))
        self._now_group(block.get("h", "Claude Code").capitalize(), rows or [self._row("Geen lopende sessies")], footer)

    def _now_list(self, block: dict, empty: str) -> None:
        rows = [self._row(f"{big} {tag}".strip(), line, badge.lower()) for big, tag, line, badge, _color in block.get("r", [])]
        self._now_group(block.get("h", "").capitalize(), rows or [self._row(empty)], block.get("f", ""))

    @staticmethod
    def _battery_text(battery: dict | None) -> str:
        if not battery:
            return "onbekend"
        if not battery.get("present"):
            return "geen accu aangesloten" + (" · USB" if battery.get("usb") else "")
        text = f"{battery.get('pct', '?')}%"
        if battery.get("chg"):
            text += " · laadt op"
        return text + f" · {time.strftime('%H:%M', time.localtime(battery.get('at', 0)))}"

    @staticmethod
    def _gitlab_text(info: dict) -> str:
        if not info["configured"]:
            return "niet ingesteld"
        if not info["ok"]:
            return f"offline · {info['error']}"
        summary = info["summary"]
        when = time.strftime("%H:%M:%S", time.localtime(info["last_poll"])) if info["last_poll"] else "—"
        return f"{summary['my_open_mrs']} open MR's · {summary['pipelines_failed']} gefaalde pipelines · {when}"

    def on_demo(self, _button: Gtk.Button) -> None:
        name = self.demo_keys[self.demo_row.get_selected()]
        self.bridge_action("/demo", {"screen": name}, f"Demo: {demo.SCREENS[name]}")

    def systemctl(self, action: str) -> None:
        result = subprocess.run(["systemctl", "--user", action, SERVICE], capture_output=True, text=True)
        self.toast("Bridge herstart" if result.returncode == 0 else result.stderr.strip() or "Mislukt")

    # --- board -------------------------------------------------------------------
    def _board_page(self) -> Adw.PreferencesPage:
        page = Adw.PreferencesPage()
        group = Adw.PreferencesGroup(title="Bordje",
                                     description="Zet het bordje aan, zoek en kies het. Houd het scherm van het bordje 3 seconden vast "
                                                 "en klik dan op Koppelen.")
        self.row_device = Adw.ActionRow(title="Gekozen bordje", subtitle=self._device_text())
        pair = Gtk.Button(label="Koppelen", valign=Gtk.Align.CENTER)
        pair.connect("clicked", self.on_pair)
        self.row_device.add_suffix(pair)
        group.add(self.row_device)
        self.scan_button = Gtk.Button(label="Zoeken", valign=Gtk.Align.CENTER)
        self.scan_button.connect("clicked", self.on_scan)
        group.set_header_suffix(self.scan_button)
        page.add(group)
        self.found_group = Adw.PreferencesGroup(title="Gevonden")
        self.found_rows: list[Adw.ActionRow] = []
        page.add(self.found_group)

        display = Adw.PreferencesGroup(title="Scherm")
        self.row_brightness = Adw.SpinRow.new_with_range(10, 100, 5)
        self.row_brightness.set_title("Helderheid (%)")
        self.row_brightness.set_value(self.cfg["device"]["brightness"])
        display.add(self.row_brightness)
        page.add(display)
        page.add(self._sounds_group())
        page.add(self._firmware_group())
        return page

    # --- sounds --------------------------------------------------------------------
    def _sounds_group(self) -> Adw.PreferencesGroup:
        group = Adw.PreferencesGroup(title="Geluiden", description="Zo klinken de belangrijke waarschuwingen. Op de "
                                     "kleine luidspreker van het bordje klinken ze iets dunner. Het volume stel je in "
                                     "met de knoppen op het bordje: KEY harder, BOOT zachter. 's Nachts blijft het stil.")
        self.row_sound = Adw.SwitchRow(title="Geluiden op het bordje",
                                       active=self.cfg["device"].get("sound", True))
        group.add(self.row_sound)
        for name, title, subtitle in SOUNDS:
            row = Adw.ActionRow(title=title, subtitle=subtitle)
            play = Gtk.Button(icon_name="media-playback-start-symbolic", valign=Gtk.Align.CENTER,
                              tooltip_text="Afspelen", css_classes=["flat"])
            play.connect("clicked", self.on_play_sound, name)
            row.add_suffix(play)
            row.set_activatable_widget(play)
            group.add(row)
        return group

    def on_play_sound(self, _button: Gtk.Button, name: str) -> None:
        path = SOUNDS_DIR / f"{name}.wav"
        if not path.exists():
            self.toast(f"Geluid ontbreekt: {path.name}")
            return
        if self.sound_player is not None:
            self.sound_player.set_playing(False)
        self.sound_player = Gtk.MediaFile.new_for_filename(str(path))  # kept, or it stops when collected
        self.sound_player.connect("notify::error", self.on_sound_error)
        self.sound_player.play()

    def on_sound_error(self, player: Gtk.MediaFile, _param: GObject.ParamSpec) -> None:
        error = player.get_error()
        if error is not None:
            self.toast(f"Afspelen mislukt: {error.message.splitlines()[0]}")  # GStreamer adds a debug trace

    # --- firmware update ---------------------------------------------------------
    def _firmware_group(self) -> Adw.PreferencesGroup:
        group = Adw.PreferencesGroup(title="Firmware", description="Bijwerken via Bluetooth duurt 1 à 2 minuten; het "
                                     "bordje doet in die tijd niets anders. Mislukt het, dan blijft de huidige versie.")
        self.row_fw_board = Adw.ActionRow(title="Op het bordje", subtitle="—")
        self.firmware_path = FIRMWARE_FILE
        self.firmware_version = ""
        self.row_fw_file = Adw.ActionRow(title="Nieuwe firmware")
        choose = Gtk.Button(label="Kiezen…", valign=Gtk.Align.CENTER)
        choose.connect("clicked", self.on_choose_firmware)
        self.row_fw_file.add_suffix(choose)
        self.row_fw_update = Adw.ActionRow(title="Bijwerken")
        self.fw_progress = Gtk.ProgressBar(valign=Gtk.Align.CENTER, hexpand=True, visible=False)
        self.fw_button = Gtk.Button(label="Bijwerken", valign=Gtk.Align.CENTER, css_classes=["suggested-action"])
        self.fw_button.connect("clicked", self.on_update_firmware)
        self.row_fw_update.add_suffix(self.fw_progress)
        self.row_fw_update.add_suffix(self.fw_button)
        for row in (self.row_fw_board, self.row_fw_file, self.row_fw_update):
            group.add(row)
        self._show_firmware_file()
        return group

    def _show_firmware_file(self) -> None:
        try:
            self.firmware_version = ota.read_image(self.firmware_path).version
            self.row_fw_file.set_subtitle(GLib.markup_escape_text(f"{self.firmware_version} · {self.firmware_path}"))
        except ValueError as exc:
            self.firmware_version = ""
            self.row_fw_file.set_subtitle(GLib.markup_escape_text(f"{exc}"))
        self.fw_button.set_sensitive(bool(self.firmware_version))

    def on_choose_firmware(self, _button: Gtk.Button) -> None:
        dialog = Gtk.FileDialog(title="Firmware kiezen")
        binaries = Gtk.FileFilter(name="Firmware (*.bin)", patterns=["*.bin"])
        filters = Gio.ListStore.new(Gtk.FileFilter)
        filters.append(binaries)
        dialog.set_filters(filters)
        if self.firmware_path.parent.is_dir():
            dialog.set_initial_folder(Gio.File.new_for_path(str(self.firmware_path.parent)))
        dialog.open(self, None, self._firmware_chosen)

    def _firmware_chosen(self, dialog: Gtk.FileDialog, result: Gio.AsyncResult) -> None:
        try:
            chosen = dialog.open_finish(result)
        except GLib.Error:
            return  # cancelled
        self.firmware_path = Path(chosen.get_path())
        self._show_firmware_file()

    def on_update_firmware(self, _button: Gtk.Button) -> None:
        self.fw_button.set_sensitive(False)  # at once: a double click would start a second update
        self.bridge_action("/firmware", {"path": str(self.firmware_path)}, f"Firmware {self.firmware_version} wordt verstuurd",
                           "Bijwerken kan niet", lambda: self.fw_button.set_sensitive(True))

    def _show_update(self, board: dict, update: dict) -> None:
        on_board = board.get("fw") or "onbekend"
        same = on_board == self.firmware_version
        self.row_fw_board.set_subtitle(GLib.markup_escape_text(on_board + (" (zelfde als het bestand)" if same else "")))
        running = update["state"] in UPDATE_RUNNING
        self.fw_progress.set_visible(running)
        self.fw_progress.set_fraction(update["pct"] / 100)
        self.fw_button.set_visible(not running)
        self.fw_button.set_sensitive(not running and bool(self.firmware_version))
        text = UPDATE_TEXT.get(update["state"], "")
        if running and update["state"] == "sending":
            text = f"{text} · {update['pct']}% · {update['seconds']} s"
        if update["state"] == "error":
            text = f"{text}: {update['error']}"
        self.row_fw_update.set_subtitle(GLib.markup_escape_text(text))

    def _device_text(self) -> str:
        device = self.cfg["device"]
        if not device.get("address"):
            return "nog geen bordje gekozen"
        return f"{device.get('name') or 'Bliep'} · {device['address']}"

    def on_scan(self, button: Gtk.Button) -> None:
        button.set_sensitive(False)
        button.set_label("Zoeken…")
        try:
            bus = ble.system_bus()
            adapter = ble.adapter_path(ble.managed_objects(bus))
            if not adapter:
                raise GLib.Error("Geen Bluetooth-adapter gevonden")
            filt = GLib.Variant("(a{sv})", ({"Transport": GLib.Variant("s", "le")},))
            bus.call_sync(ble.BLUEZ, adapter, ble.ADAPTER_IFACE, "SetDiscoveryFilter", filt, None, Gio.DBusCallFlags.NONE, 5000, None)
            bus.call_sync(ble.BLUEZ, adapter, ble.ADAPTER_IFACE, "StartDiscovery", None, None, Gio.DBusCallFlags.NONE, 5000, None)
        except GLib.Error as exc:
            if "InProgress" not in exc.message:
                self.toast(f"Zoeken mislukt: {exc.message}")
                self._scan_done(button)
                return
        GLib.timeout_add_seconds(SCAN_SECONDS, self._scan_finished, button)

    def _scan_finished(self, button: Gtk.Button) -> bool:
        bus = ble.system_bus()
        objects = ble.managed_objects(bus)
        adapter = ble.adapter_path(objects)
        try:
            bus.call_sync(ble.BLUEZ, adapter, ble.ADAPTER_IFACE, "StopDiscovery", None, None, Gio.DBusCallFlags.NONE, 5000, None)
        except GLib.Error:
            pass
        for row in self.found_rows:
            self.found_group.remove(row)
        self.found_rows = []
        boards = ble.find_boards(objects)
        for board in boards:
            row = Adw.ActionRow(title=board["name"] or "Bliep",
                                subtitle=f"{board['address']}" + (" · gekoppeld" if board["paired"] else ""))
            choose = Gtk.Button(label="Kiezen", valign=Gtk.Align.CENTER)
            choose.connect("clicked", self.on_choose, board)
            row.add_suffix(choose)
            self.found_group.add(row)
            self.found_rows.append(row)
        if not boards:
            self.toast("Geen bordje gevonden. Staat het aan en in de buurt?")
        self._scan_done(button)
        return False

    @staticmethod
    def _scan_done(button: Gtk.Button) -> None:
        button.set_sensitive(True)
        button.set_label("Zoeken")

    def on_choose(self, _button: Gtk.Button, board: dict) -> None:
        self.cfg["device"]["address"] = board["address"]
        self.cfg["device"]["name"] = board["name"]
        self.row_device.set_subtitle(self._device_text())
        self.on_save(None)

    def on_pair(self, _button: Gtk.Button) -> None:
        self.bridge_action("/pair", {}, "Koppelen gestart; bevestig eventueel de melding van je systeem")

    # --- GitLab ------------------------------------------------------------------
    def _gitlab_page(self) -> Adw.PreferencesPage:
        page = Adw.PreferencesPage()
        group = Adw.PreferencesGroup(title="GitLab", description="Personal access token met scope read_api.")
        gl = self.cfg["gitlab"]
        self.row_url = Adw.EntryRow(title="URL", text=gl["url"])
        self.row_token = Adw.PasswordEntryRow(title="Token", text=gl.get("token", ""))
        self.row_projects = Adw.EntryRow(title="Extra projecten (pad, kommagescheiden)", text=", ".join(gl["extra_projects"]))
        self.row_poll = Adw.SpinRow.new_with_range(20, 600, 5)
        self.row_poll.set_title("Poll-interval (s)")
        self.row_poll.set_value(gl["poll_seconds"])
        for row in (self.row_url, self.row_token, self.row_projects, self.row_poll):
            group.add(row)
        test = Gtk.Button(label="Test verbinding", valign=Gtk.Align.CENTER)
        test.connect("clicked", self.on_test_gitlab)
        group.set_header_suffix(test)
        self.row_gitlab_test = Adw.ActionRow(title="Resultaat", subtitle="nog niet getest")
        group.add(self.row_gitlab_test)
        page.add(group)
        ohdear = Adw.PreferencesGroup(title="Oh Dear", description="API-token (ohdear.app › API access). Het bordje "
                                      "meldt als een site plat ligt en als hij weer online is.")
        self.row_ohdear = Adw.PasswordEntryRow(title="Token", text=self.cfg["ohdear"].get("token", ""))
        ohdear.add(self.row_ohdear)
        page.add(ohdear)
        return page

    def on_test_gitlab(self, _button: Gtk.Button) -> None:
        url = self.row_url.get_text().strip()
        token = self.row_token.get_text().strip()
        self.row_gitlab_test.set_subtitle("bezig…")

        def work() -> None:
            try:
                result = gitlab.check_connection(url, token)
            except gitlab.GitLabError as exc:
                result = f"Mislukt: {exc}"
            GLib.idle_add(self.row_gitlab_test.set_subtitle, result)

        threading.Thread(target=work, daemon=True).start()

    # --- work hours --------------------------------------------------------------
    def _work_page(self) -> Adw.PreferencesPage:
        page = Adw.PreferencesPage()
        work = self.cfg["work"]
        group = Adw.PreferencesGroup(title="Werktijden", description="Buiten deze tijden slaapt Bliep en is het scherm gedimd.")
        self.row_start = Adw.EntryRow(title="Begin (UU:MM)", text=work["start"])
        self.row_end = Adw.EntryRow(title="Eind (UU:MM)", text=work["end"])
        self.row_tz = Adw.EntryRow(title="Tijdzone", text=work["tz"])
        for row in (self.row_start, self.row_end, self.row_tz):
            group.add(row)
        page.add(group)
        days = Adw.PreferencesGroup(title="Werkdagen")
        self.day_rows = []
        for index, day in enumerate(DAYS):
            row = Adw.SwitchRow(title=day, active=index in work["days"])
            days.add(row)
            self.day_rows.append(row)
        page.add(days)
        return page

    # --- clients and weather --------------------------------------------------------
    def _agenda_group(self) -> Adw.PreferencesGroup:
        group = Adw.PreferencesGroup(
            title="Agenda",
            description="Google Agenda: Instellingen › je agenda › Agenda integreren › Geheim adres in iCal-indeling. "
                        "Afspraken binnen 30 minuten komen op het overzicht, binnen 5 minuten vol in beeld.")
        self.row_ics = Adw.PasswordEntryRow(title="Geheim iCal-adres", text=self.cfg["calendar"].get("url", ""))
        group.add(self.row_ics)
        return group

    def _places_page(self) -> Adw.PreferencesPage:
        page = Adw.PreferencesPage()
        clients = self.cfg["clients"]
        group = Adw.PreferencesGroup(
            title="Klanten",
            description="Klantnaam = map onder de werkmap (~/workspace/&lt;klant&gt;/…) of de GitLab-groep. "
                        "Hieronder kun je per map- of groepsnaam een andere naam opgeven, één per regel: acme = Acme B.V.")
        self.row_root = Adw.EntryRow(title="Werkmap", text=clients["root"])
        group.add(self.row_root)
        self.clients_buffer = Gtk.TextBuffer(text="\n".join(f"{k} = {v}" for k, v in clients["names"].items()))
        view = Gtk.TextView(buffer=self.clients_buffer, monospace=True, top_margin=8, bottom_margin=8,
                            left_margin=8, right_margin=8, height_request=120, css_classes=["card"])
        group.add(view)
        page.add(group)

        weather = self.cfg["weather"]
        wx = Adw.PreferencesGroup(title="Weer", description="Open-Meteo, elke 15 minuten. Regen tijdens de lunch wordt apart getoond.")
        self.row_wx_enabled = Adw.SwitchRow(title="Weer tonen", active=weather["enabled"])
        self.row_place = Adw.EntryRow(title="Plaats", text=weather["place"])
        find = Gtk.Button(icon_name="system-search-symbolic", valign=Gtk.Align.CENTER, tooltip_text="Coördinaten zoeken")
        find.connect("clicked", self.on_geocode)
        self.row_place.add_suffix(find)
        self.row_lat = Adw.EntryRow(title="Breedtegraad", text=str(weather["lat"]))
        self.row_lon = Adw.EntryRow(title="Lengtegraad", text=str(weather["lon"]))
        self.row_lunch_start = Adw.EntryRow(title="Lunch van (UU:MM)", text=weather["lunch_start"])
        page.add(self._agenda_group())
        self.row_lunch_end = Adw.EntryRow(title="Lunch tot (UU:MM)", text=weather["lunch_end"])
        for row in (self.row_wx_enabled, self.row_place, self.row_lat, self.row_lon, self.row_lunch_start,
                    self.row_lunch_end):
            wx.add(row)
        page.add(wx)
        return page

    def on_geocode(self, _button: Gtk.Button) -> None:
        place = self.row_place.get_text().strip()
        if not place:
            return

        def work() -> None:
            query = urllib.parse.urlencode({"name": place, "count": 1, "language": "nl"})
            try:
                with urllib.request.urlopen(f"{GEOCODE_URL}?{query}", timeout=10) as response:
                    found = (json.loads(response.read()).get("results") or [None])[0]
            except (urllib.error.URLError, OSError, ValueError):
                found = None
            GLib.idle_add(self._geocoded, place, found)

        threading.Thread(target=work, daemon=True).start()

    def _geocoded(self, place: str, found: dict | None) -> bool:
        if not found:
            self.toast(f"Geen coördinaten gevonden voor {place}")
            return False
        self.row_lat.set_text(f"{found['latitude']:.4f}")
        self.row_lon.set_text(f"{found['longitude']:.4f}")
        self.toast(f"{found['name']}, {found.get('country', '')}: klik op Opslaan")
        return False

    def _client_names(self) -> dict[str, str]:
        start, end = self.clients_buffer.get_bounds()
        names = {}
        for line in self.clients_buffer.get_text(start, end, False).splitlines():
            key, sep, value = line.partition("=")
            if sep and key.strip() and value.strip():
                names[key.strip()] = value.strip()
        return names

    # --- save --------------------------------------------------------------------
    def _valid_time(self, value: str) -> bool:
        try:
            time.strptime(value, "%H:%M")
        except ValueError:
            return False
        return len(value) == 5

    def on_save(self, _button: Gtk.Button | None) -> None:
        start, end = self.row_start.get_text().strip(), self.row_end.get_text().strip()
        if not (self._valid_time(start) and self._valid_time(end)):
            self.toast("Werktijden moeten als UU:MM, bijvoorbeeld 08:30")
            return
        tz = self.row_tz.get_text().strip()
        if not Path("/usr/share/zoneinfo", tz).is_file():
            self.toast(f"Onbekende tijdzone: {tz}")
            return
        lunch = (self.row_lunch_start.get_text().strip(), self.row_lunch_end.get_text().strip())
        if not all(self._valid_time(t) for t in lunch):
            self.toast("Lunchtijden moeten als UU:MM, bijvoorbeeld 12:30")
            return
        try:
            lat, lon = float(self.row_lat.get_text().replace(",", ".")), float(self.row_lon.get_text().replace(",", "."))
        except ValueError:
            self.toast("Breedte- en lengtegraad moeten getallen zijn")
            return
        ics = self.row_ics.get_text().strip()
        ics = "https://" + ics.removeprefix("webcal://") if ics.startswith("webcal://") else ics
        if ics and not ics.startswith("https://"):
            self.toast("Het iCal-adres begint met https://")
            return
        cfg = self.cfg
        cfg["clients"].update(root=self.row_root.get_text().strip() or "~/workspace", names=self._client_names())
        cfg["weather"].update(enabled=self.row_wx_enabled.get_active(), place=self.row_place.get_text().strip(),
                              lat=lat, lon=lon, lunch_start=lunch[0], lunch_end=lunch[1])
        cfg["gitlab"].update(
            url=self.row_url.get_text().strip().rstrip("/"),
            extra_projects=[p.strip() for p in self.row_projects.get_text().split(",") if p.strip()],
            poll_seconds=int(self.row_poll.get_value()),
        )
        cfg["device"]["brightness"] = int(self.row_brightness.get_value())
        cfg["device"]["sound"] = self.row_sound.get_active()
        cfg["work"].update(start=start, end=end, tz=tz,
                           days=[i for i, row in enumerate(self.day_rows) if row.get_active()])
        config.save(cfg, {"GITLAB_TOKEN": self.row_token.get_text().strip(), "CALENDAR_ICS_URL": ics,
                          "OHDEAR_TOKEN": self.row_ohdear.get_text().strip()})
        self.cfg = config.load()
        self.toast("Opgeslagen; de bridge neemt het binnen enkele seconden over")


IDLE_TEXT = {1: "rustscherm", 2: "verveeld", 3: "nacht", 4: "camera"}
ACCESSORY_TEXT = {name: text for kind, name, text in level.REWARDS.values() if kind == "acc"}
KIND_TEXT = {"pipeline_failed": "Pipeline gefaald", "pipeline_success": "Pipeline geslaagd",
             "deploy_failed": "Deploy mislukt", "deploy_success": "Live op productie",
             "site_down": "Site plat", "site_up": "Site weer online",
             "mr_changes_requested": "Wijzigingen gevraagd", "mr_approved": "MR goedgekeurd",
             "threads_resolved": "Threads opgelost", "senor_resolved": "Señor Code loste je threads op",
             "client_comment": "Klant reageert"}


class App(Adw.Application):
    """Lives in the tray: closing the window hides it, "Afsluiten" in the tray menu quits. --tray starts hidden."""

    def __init__(self) -> None:
        super().__init__(application_id=APP_ID, flags=Gio.ApplicationFlags.DEFAULT_FLAGS)
        self.add_main_option("tray", 0, GLib.OptionFlags.NONE, GLib.OptionArg.NONE,
                             "Start verborgen in de tray (bij het inloggen)", None)
        self.hidden_start = False
        self.window: Window | None = None
        self.tray = Tray("Bliep", TRAY_ICON, self.open_window, self.quit)
        self.tray.on_change = self.on_tray_change

    def do_handle_local_options(self, options: GLib.VariantDict) -> int:
        self.hidden_start = options.contains("tray")
        return -1

    def do_startup(self) -> None:
        Adw.Application.do_startup(self)
        Gtk.IconTheme.get_for_display(Gdk.Display.get_default()).add_search_path(str(ICONS))
        Gtk.Window.set_default_icon_name(APP_ID)
        self.hold()  # keeps running with the window hidden
        self.tray.start()

    def do_activate(self) -> None:
        if not self.hidden_start:
            self.open_window()
            return
        self.hidden_start = False  # a later launch from the app menu opens the window
        # No tray after a while (no AppIndicator extension): show the window, or the app could not be reached.
        GLib.timeout_add_seconds(TRAY_WAIT_SECONDS, self._tray_or_window)

    def _tray_or_window(self) -> bool:
        if not self.tray.available:
            self.open_window()
        return GLib.SOURCE_REMOVE

    def on_tray_change(self, available: bool) -> None:
        if available:
            return
        self.open_window()  # the tray went away (extension off): the window is the only way back in

    def open_window(self, token: str = "") -> None:
        if self.window is None:
            self.window = Window(self)
            self.window.connect("close-request", self.on_close)
        if token:
            self.window.set_startup_id(token)  # Wayland: lets the window take focus after a tray click
        self.window.present()
        self.window.refresh_status()

    def on_close(self, window: Window) -> bool:
        if not self.tray.available:
            self.quit()
            return False
        window.set_visible(False)
        return True


if __name__ == "__main__":
    sys.exit(App().run(sys.argv))
