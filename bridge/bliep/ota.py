"""Firmware update over Bluetooth LE: sends an ESP-IDF app image (firmware/build/bliep.bin) to the board.

The board writes it to its inactive OTA partition and only boots it when the image checks out; a new image
that never reaches the bridge again is rolled back by the board itself. Protocol (see firmware/main/ota.c),
on the update characteristic, little endian:
  BEGIN [0x01, size u32]                      -> {"t": "ota", "st": "ready", "to": partition} or {"st": "error", ...}
  DATA  [0x02, block u16, offset u16, bytes]  -> {"st": "ack", "b": block} once a 4 KB block is written
  END   [0x03]                                -> {"st": "done"}, then the board restarts
  ABORT [0x04]
After the restart the board's hello names the partition it runs from: only the new one means success.
"""

from __future__ import annotations

import logging
import struct
import threading
import time
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

from gi.repository import GLib

log = logging.getLogger("bliep.ota")

BLOCK = 4096
OP_BEGIN, OP_DATA, OP_END, OP_ABORT = 1, 2, 3, 4
DATA_HEADER = 5
IMAGE_MAGIC = 0xE9
APP_DESC_OFFSET = 32  # image header (24) + first segment header (8)
APP_DESC_MAGIC = 0xABCD5432
PROJECT = "bliep"
MAX_SIZE = 6 * 1024 * 1024  # OTA partition size in firmware/partitions.csv
READY_TIMEOUT = 15
ACK_TIMEOUT = 5
DONE_TIMEOUT = 30
RESTART_TIMEOUT = 90
RETRIES = 3
MIN_BATTERY = 25


@dataclass
class Image:
    data: bytes
    version: str
    project: str


def _text(raw: bytes) -> str:
    return raw.split(b"\0", 1)[0].decode(errors="replace")


def read_image(path: str | Path) -> Image:
    """Reads and checks an ESP-IDF app image for the board; raises ValueError when it is not one."""
    file = Path(path).expanduser()
    try:
        if not file.is_file() or file.stat().st_size > MAX_SIZE:
            raise ValueError("geen firmwarebestand, of groter dan de OTA-partitie")
        data = file.read_bytes()
    except OSError as exc:
        raise ValueError(f"kan {path} niet lezen: {exc.strerror}") from exc
    if len(data) < APP_DESC_OFFSET + 112 or data[0] != IMAGE_MAGIC:
        raise ValueError("geen firmware-image van ESP-IDF")
    magic, _secure, _r1, _r2 = struct.unpack_from("<IIII", data, APP_DESC_OFFSET)
    if magic != APP_DESC_MAGIC:
        raise ValueError("image zonder app-beschrijving")
    version = _text(data[APP_DESC_OFFSET + 16:APP_DESC_OFFSET + 48])
    project = _text(data[APP_DESC_OFFSET + 48:APP_DESC_OFFSET + 80])
    if project != PROJECT:
        raise ValueError(f"image is voor '{project}', niet voor Bliep")
    if len(data) > MAX_SIZE:
        raise ValueError("image is groter dan de OTA-partitie")
    return Image(data, version, project)


def data_packets(data: bytes, block: int, size: int) -> list[bytes]:
    """The DATA writes for one 4 KB block, each at most `size` bytes."""
    body = data[block * BLOCK:(block + 1) * BLOCK]
    step = max(size - DATA_HEADER, 20)
    return [struct.pack("<BHH", OP_DATA, block, offset) + body[offset:offset + step]
            for offset in range(0, len(body), step)]


class Updater:
    """Runs on the GLib main loop. `write(packet, with_response)` sends to the update characteristic."""

    def __init__(self, write: Callable[[bytes, bool], None], packet_size: Callable[[], int],
                 connected: Callable[[], bool]) -> None:
        self.write = write
        self.packet_size = packet_size
        self.connected = connected
        self.image: Image | None = None
        self.target = ""  # partition the board writes to, from its "ready"
        self.lock = threading.Lock()
        self.block = 0
        self.tries = 0
        self.timer = 0
        self.started = 0.0
        self.state = {"state": "idle", "pct": 0, "error": "", "version": "", "seconds": 0}

    @property
    def active(self) -> bool:
        """Sending to the board: no frames meanwhile. Not while it restarts, it needs a frame to say hello."""
        return self.state["state"] in ("starting", "sending", "checking")

    @property
    def busy(self) -> bool:
        return self.active or self.state["state"] == "restarting"

    @property
    def blocks(self) -> int:
        return (len(self.image.data) + BLOCK - 1) // BLOCK if self.image else 0

    def prepare(self, image: Image, board: dict) -> None:
        """Checks the link and the battery and claims the updater; raises ValueError when it cannot start.

        Safe from the HTTP thread: the sending itself starts with begin() on the main loop."""
        with self.lock:
            self._claim(image, board)

    def _claim(self, image: Image, board: dict) -> None:
        if self.busy:
            raise ValueError("er loopt al een update")
        if not self.connected():
            raise ValueError("bordje niet verbonden")
        battery = board.get("battery") or {}
        low = battery.get("present") and not battery.get("usb") and (battery.get("pct") or 0) < MIN_BATTERY
        if low:
            raise ValueError(f"batterij onder {MIN_BATTERY}%: sluit eerst de USB-kabel aan")
        self.image = image
        self.target = ""
        self.block = 0
        self.tries = 0
        self.started = time.monotonic()
        self.state = {"state": "starting", "pct": 0, "error": "", "version": image.version, "seconds": 0}

    def begin(self) -> bool:
        log.info("Firmware-update gestart: %s (%d bytes)", self.image.version, len(self.image.data))
        if self._send(struct.pack("<BI", OP_BEGIN, len(self.image.data)), with_response=True):
            self._wait(READY_TIMEOUT)
        return False

    def abort(self, reason: str = "afgebroken") -> None:
        if self.active:
            self._fail(reason)

    def on_message(self, message: dict) -> None:
        """{"t": "ota", ...} from the board."""
        if not self.active:
            return
        status = message.get("st")
        if status == "error":
            self._fail(f"bordje: {message.get('why', 'onbekende fout')}")
            return
        if status == "ready" and self.state["state"] == "starting":
            self.target = str(message.get("to", ""))
            self.state["state"] = "sending"
            self._send_block()
            return
        if status == "ack" and message.get("b") == self.block:
            self._acked()
            return
        if status == "done":
            self._await_restart()

    def on_hello(self, message: dict) -> None:
        """The board is back after its restart: the partition it runs from tells whether the update took."""
        if self.state["state"] not in ("checking", "restarting"):
            return
        part = str(message.get("part", ""))
        took = part == self.target if part and self.target else message.get("fw") == self.image.version
        if took:
            self._finish()
            return
        self._fail("bordje draait nog de vorige versie: de nieuwe is teruggedraaid")

    def _await_restart(self) -> None:
        self.state["state"] = "restarting"
        self._wait(RESTART_TIMEOUT)

    def _acked(self) -> None:
        self.block += 1
        self.tries = 0
        self.state["pct"] = min(99, self.block * 100 // self.blocks)
        self.state["seconds"] = int(time.monotonic() - self.started)
        if self.block < self.blocks:
            self._send_block()
            return
        self.state["state"] = "checking"
        self._send(bytes([OP_END]), with_response=True)
        self._wait(DONE_TIMEOUT)

    def _finish(self) -> None:
        self._stop_timer()
        self.state.update(state="done", pct=100, seconds=int(time.monotonic() - self.started))
        log.info("Firmware-update klaar in %d s, bordje start opnieuw", self.state["seconds"])

    def _send_block(self) -> None:
        for packet in data_packets(self.image.data, self.block, self.packet_size()):
            if not self._send(packet, with_response=False):
                return
        self._wait(ACK_TIMEOUT)

    def _send(self, packet: bytes, with_response: bool) -> bool:
        try:
            self.write(packet, with_response)
        except GLib.Error as exc:
            self._fail(f"versturen mislukt: {exc.message}")
            return False
        return True

    def _wait(self, seconds: int) -> None:
        self._stop_timer()
        self.timer = GLib.timeout_add_seconds(seconds, self._timed_out)

    def _stop_timer(self) -> None:
        if self.timer:
            GLib.source_remove(self.timer)
            self.timer = 0

    def _timed_out(self) -> bool:
        self.timer = 0
        if self.state["state"] == "restarting":
            self._fail("bordje kwam niet terug na de herstart")
            return False
        restarting = self.state["state"] == "checking" and not self.connected()
        if restarting:  # the board restarts right after "done": that message may not have made it
            self._await_restart()
            return False
        if not self.connected():
            self._fail("verbinding verbroken")
            return False
        if self.state["state"] != "sending" or self.tries >= RETRIES:
            self.abort("bordje reageert niet")
            return False
        self.tries += 1
        log.info("Blok %d opnieuw (poging %d)", self.block, self.tries + 1)
        self._send_block()
        return False

    def _fail(self, reason: str) -> None:
        """Gives up and tells the board, so it never stays on its update screen waiting for blocks."""
        self._stop_timer()
        self.state.update(state="error", error=reason)
        log.warning("Firmware-update mislukt: %s", reason)
        if not self.connected():
            return
        try:
            self.write(bytes([OP_ABORT]), True)
        except GLib.Error:
            pass  # the board gives up by itself after its own timeout
