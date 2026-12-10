"""What happens at the desk: a locked screen (GNOME's screensaver over the session bus) and a webcam in use (a
process of mine with /dev/video* open, the browser itself or PipeWire on its behalf)."""

from __future__ import annotations

import logging
import os
import re
from collections.abc import Callable
from pathlib import Path

from gi.repository import Gio, GLib

log = logging.getLogger("bliep.desk")

SCREENSAVER = "org.gnome.ScreenSaver"
SCREENSAVER_PATH = "/org/gnome/ScreenSaver"
CAMERA_DEVICE = re.compile(r"/dev/video\d+")
PROC = Path("/proc")


def camera_in_use(proc: Path = PROC) -> bool:
    """True while one of my processes has a video device open. Processes of other users are not readable: skipped.

    On laptops whose camera runs through libcamera (MIPI/IPU6) PipeWire may keep the device open all the time; then
    this reads as always on."""
    return any(_holds_camera(fd_dir) for fd_dir in proc.glob("[0-9]*/fd"))


def _holds_camera(fd_dir: Path) -> bool:
    try:
        fds = list(fd_dir.iterdir())
    except OSError:  # gone in the meantime, or not mine
        return False
    return any(CAMERA_DEVICE.fullmatch(_target(fd)) for fd in fds)


def _target(fd: Path) -> str:
    try:
        return os.readlink(fd)
    except OSError:  # closed between listing and reading
        return ""


def is_return(key: str, before: bool | None, value: bool) -> bool:
    """Unlocking the screen or ending a call means I am back at my desk: that counts as activity (not the first
    reading after a start)."""
    return key in ("locked", "camera") and before is True and not value


class ScreenLock:
    """Calls on_change(locked) at start and whenever the screen locks or unlocks. Without GNOME's screensaver on the
    bus it is called with False: the screen counts as unlocked."""

    def __init__(self, on_change: Callable[[bool], None]) -> None:
        self.on_change = on_change
        self.bus: Gio.DBusConnection | None = None

    def start(self) -> None:
        try:
            self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        except GLib.Error as exc:
            log.warning("Schermvergrendeling niet te volgen: %s", exc.message)
            return
        self.bus.signal_subscribe(SCREENSAVER, SCREENSAVER, "ActiveChanged", SCREENSAVER_PATH, None,
                                  Gio.DBusSignalFlags.NONE, self._changed)
        # Ask again whenever the screensaver (re)appears; when it goes away the screen no longer counts as locked.
        Gio.bus_watch_name_on_connection(self.bus, SCREENSAVER, Gio.BusNameWatcherFlags.NONE, self._appeared,
                                         self._vanished)

    def _vanished(self, _bus: Gio.DBusConnection, _name: str) -> None:
        self.on_change(False)

    def _appeared(self, bus: Gio.DBusConnection, _name: str, _owner: str) -> None:
        bus.call(SCREENSAVER, SCREENSAVER_PATH, SCREENSAVER, "GetActive", None, GLib.VariantType("(b)"),
                 Gio.DBusCallFlags.NONE, 2000, None, self._first)

    def _first(self, bus: Gio.DBusConnection, result: Gio.AsyncResult) -> None:
        try:
            locked = bus.call_finish(result).unpack()[0]
        except GLib.Error as exc:
            log.warning("Schermvergrendeling niet op te vragen: %s", exc.message)
            return
        self.on_change(bool(locked))

    def _changed(self, _bus: Gio.DBusConnection, _sender: str, _path: str, _interface: str, _signal: str,
                 params: GLib.Variant) -> None:
        self.on_change(bool(params.unpack()[0]))
