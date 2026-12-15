"""Bluetooth LE link to the board via BlueZ over D-Bus. Runs on the GLib main loop.

The board is a GATT peripheral with one service:
- STATE (write): the bridge writes the frame as JSON, split in chunks of [seq, index, count, data...]
- EVENT (notify): the board reports taps and swipes as small JSON messages
- UPDATE (write, also without response): firmware updates, see ota.py
"""

from __future__ import annotations

import json
import logging
from collections.abc import Callable

from gi.repository import Gio, GLib

log = logging.getLogger("bliep.ble")

SERVICE_UUID = "6b1e0001-4c1a-4b8e-9f2a-6c3d2a1b0e01"
STATE_UUID = "6b1e0002-4c1a-4b8e-9f2a-6c3d2a1b0e01"
EVENT_UUID = "6b1e0003-4c1a-4b8e-9f2a-6c3d2a1b0e01"
UPDATE_UUID = "6b1e0004-4c1a-4b8e-9f2a-6c3d2a1b0e01"

BLUEZ = "org.bluez"
DEVICE_IFACE = "org.bluez.Device1"
ADAPTER_IFACE = "org.bluez.Adapter1"
CHAR_IFACE = "org.bluez.GattCharacteristic1"
PROPS_IFACE = "org.freedesktop.DBus.Properties"
HEADER = 3
DISCOVERY_SECONDS = 20


def system_bus() -> Gio.DBusConnection:
    return Gio.bus_get_sync(Gio.BusType.SYSTEM, None)


def managed_objects(bus: Gio.DBusConnection) -> dict:
    result = bus.call_sync(BLUEZ, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects",
                           None, None, Gio.DBusCallFlags.NONE, 5000, None)
    return result.unpack()[0]


def adapter_path(objects: dict) -> str | None:
    return next((path for path, ifaces in objects.items() if ADAPTER_IFACE in ifaces), None)


def find_boards(objects: dict) -> list[dict]:
    """Devices that advertise the Bliep service or carry a Bliep name."""
    boards = []
    for path, ifaces in objects.items():
        dev = ifaces.get(DEVICE_IFACE)
        if not dev:
            continue
        uuids = [u.lower() for u in dev.get("UUIDs", [])]
        name = dev.get("Name") or dev.get("Alias") or ""
        if SERVICE_UUID in uuids or name.startswith("Bliep"):
            boards.append({"path": path, "address": dev["Address"], "name": name,
                           "paired": bool(dev.get("Paired")), "connected": bool(dev.get("Connected")),
                           "rssi": dev.get("RSSI")})
    return boards


def chunk(payload: bytes, seq: int, size: int) -> list[bytes]:
    body = max(size - HEADER, 20)
    parts = [payload[i:i + body] for i in range(0, len(payload), body)] or [b""]
    if len(parts) > 255:
        raise ValueError("frame te groot")
    return [bytes([seq & 0xFF, index, len(parts)]) + part for index, part in enumerate(parts)]


class BleLink:
    def __init__(self, get_address: Callable[[], str], on_message: Callable[[dict], None]) -> None:
        self.get_address = get_address
        self.on_message = on_message
        self.bus = system_bus()
        self.device_path = ""
        self.address = ""  # the board device_path belongs to
        self.state_char = ""
        self.event_char = ""
        self.update_char = ""
        self.connecting = False
        self.notifying = False
        self.repair = False  # the laptop was bonded already: pair again once the board is found anew
        self.board_pairing = False  # the board says its pairing window is open (long press)
        self.discovering_until = 0.0
        self.pending: bytes | None = None
        self.last_payload: bytes | None = None
        self.mtu = 185
        self.seq = 0
        self.status = "geen bordje gekozen"
        self.connected = False
        self.last_error = ""
        self.bus.signal_subscribe(BLUEZ, PROPS_IFACE, "PropertiesChanged", None, None,
                                  Gio.DBusSignalFlags.NONE, self._on_props, None)

    def start(self) -> None:
        GLib.timeout_add_seconds(3, self._tick)
        GLib.idle_add(lambda: self._tick() and False)  # once now; the timeout above repeats it

    def send(self, payload: bytes) -> bool:
        self.pending = payload
        self.last_payload = payload
        self._flush()
        return False

    def pair(self) -> None:
        """Explicit pairing, used from the companion app via the bridge."""
        if not self.device_path:
            return
        self._call_async(self.device_path, DEVICE_IFACE, "Pair", None, self._after_pair, 60000)

    def _call(self, path: str, iface: str, method: str, args: GLib.Variant | None = None, timeout: int = 5000):
        return self.bus.call_sync(BLUEZ, path, iface, method, args, None, Gio.DBusCallFlags.NONE, timeout, None)

    def _call_async(self, path: str, iface: str, method: str, args, done: Callable, timeout: int = 30000) -> None:
        def finish(bus, result, _data) -> None:
            try:
                bus.call_finish(result)
                done(None)
            except GLib.Error as exc:
                done(exc)
        self.bus.call(BLUEZ, path, iface, method, args, None, Gio.DBusCallFlags.NONE, timeout, None, finish, None)

    def _tick(self) -> bool:
        try:
            self._step()
        except GLib.Error as exc:
            self.last_error = exc.message
            log.debug("BLE-stap mislukt: %s", exc.message)
        return True

    def _step(self) -> None:
        address = (self.get_address() or "").upper()
        if not address:
            self._reset("geen bordje gekozen")
            return
        if self.connected and address == self.address:
            return  # a drop comes in as PropertiesChanged or a failed write: nothing to look up
        objects = managed_objects(self.bus)
        path = next((p for p, i in objects.items() if i.get(DEVICE_IFACE, {}).get("Address", "").upper() == address), "")
        if not path:
            self._discover(objects)
            self._reset("zoeken…")
            return
        self.device_path = path
        self.address = address
        if self.repair:
            self.repair = False
            self.pair()
            return
        dev = objects[path][DEVICE_IFACE]
        if not dev.get("Connected"):
            self._reset("verbinden…")
            self._connect()
            return
        if not dev.get("ServicesResolved"):
            self.status = "services ophalen…"
            return
        if not self.connected and not self.notifying:
            self._resolve_chars(objects)

    def _discover(self, objects: dict) -> None:
        adapter = adapter_path(objects)
        now = GLib.get_monotonic_time() / 1e6
        if not adapter or now < self.discovering_until:
            return
        self.discovering_until = now + DISCOVERY_SECONDS
        filt = GLib.Variant("(a{sv})", ({"UUIDs": GLib.Variant("as", [SERVICE_UUID]),
                                         "Transport": GLib.Variant("s", "le")},))
        try:
            self._call(adapter, ADAPTER_IFACE, "SetDiscoveryFilter", filt)
            self._call(adapter, ADAPTER_IFACE, "StartDiscovery")
        except GLib.Error as exc:
            if "InProgress" not in exc.message:
                raise
        GLib.timeout_add_seconds(DISCOVERY_SECONDS, self._stop_discovery, adapter)

    def _stop_discovery(self, adapter: str) -> bool:
        try:
            self._call(adapter, ADAPTER_IFACE, "StopDiscovery")
        except GLib.Error:
            pass
        return False

    def _connect(self) -> None:
        if self.connecting:
            return
        self.connecting = True
        self._call_async(self.device_path, DEVICE_IFACE, "Connect", None, self._after_connect)

    def _after_connect(self, error: GLib.Error | None) -> None:
        self.connecting = False
        if error:
            self.last_error = error.message
            # BlueZ is connecting already (InProgress): the next tick sees the outcome, no need to log it
            (log.debug if "InProgress" in error.message else log.info)("Verbinden mislukt: %s", error.message)

    def _after_pair(self, error: GLib.Error | None) -> None:
        if error and "AlreadyExists" in error.message and self.board_pairing:
            self._forget_bond()
            return
        if error:
            self.last_error = error.message
            log.warning("Koppelen mislukt: %s", error.message)
            return
        self._set_trusted()
        self._flush()

    def _forget_bond(self) -> None:
        """The board is in pairing mode while the laptop is bonded already: drop the old bond, find the board again
        and pair then. Never without that pairing mode: the board would refuse and the working bond would be gone."""
        adapter = adapter_path(managed_objects(self.bus))
        if not adapter:
            self.last_error = "geen Bluetooth-adapter"
            log.warning("Opnieuw koppelen kan niet: geen Bluetooth-adapter")
            return
        log.info("Al gekoppeld: oude koppeling weg, opnieuw koppelen")
        self._reset("opnieuw koppelen…")
        self.repair = True
        try:
            self._call(adapter, ADAPTER_IFACE, "RemoveDevice", GLib.Variant("(o)", (self.device_path,)))
        except GLib.Error as exc:
            self.repair = False
            self.last_error = exc.message
            log.warning("Oude koppeling niet te verwijderen: %s", exc.message)

    def _set_trusted(self) -> None:
        args = GLib.Variant("(ssv)", (DEVICE_IFACE, "Trusted", GLib.Variant("b", True)))
        try:
            self._call(self.device_path, PROPS_IFACE, "Set", args)
        except GLib.Error as exc:
            log.debug("Trusted zetten mislukt: %s", exc.message)

    def _resolve_chars(self, objects: dict) -> None:
        for path, ifaces in objects.items():
            char = ifaces.get(CHAR_IFACE)
            if not char or not path.startswith(self.device_path + "/"):
                continue
            if char["UUID"].lower() == STATE_UUID:
                self.state_char = path
                self.mtu = int(char.get("MTU", 185))
            if char["UUID"].lower() == EVENT_UUID:
                self.event_char = path
            if char["UUID"].lower() == UPDATE_UUID:
                self.update_char = path
        if not self.state_char or not self.event_char:
            self.status = "geen Bliep-service gevonden"
            return
        self.notifying = True
        self._call_async(self.event_char, CHAR_IFACE, "StartNotify", None, self._after_notify)

    def _after_notify(self, error: GLib.Error | None) -> None:
        self.notifying = False
        already = error is not None and ("InProgress" in error.message or "lready" in error.message)
        if error and not already:
            log.info("Notify aanzetten mislukt, opnieuw proberen: %s", error.message)
            self.last_error = error.message
            return
        self.connected = True
        self.status = "verbonden"
        log.info("Verbonden met bordje %s", self.get_address())
        # The board waits for a frame after (re)connecting before it says hello: always give it one.
        if self.pending is None:
            self.pending = self.last_payload
        self._flush()

    def _reset(self, status: str) -> None:
        if self.connected:
            log.info("Verbinding met bordje verbroken")
        self.connected = False
        self.state_char = ""
        self.event_char = ""
        self.update_char = ""
        self.status = status

    def _flush(self) -> None:
        if not self.connected or not self.state_char or self.pending is None:
            return
        payload = self.pending
        self.seq = (self.seq + 1) & 0xFF
        try:
            for part in chunk(payload, self.seq, self.mtu - 3):
                args = GLib.Variant("(aya{sv})", (part, {"type": GLib.Variant("s", "request")}))
                self._call(self.state_char, CHAR_IFACE, "WriteValue", args)
        except GLib.Error as exc:
            self._write_failed(exc)
            return
        self.pending = None

    def write_update(self, packet: bytes, with_response: bool) -> None:
        """One write on the update characteristic; raises GLib.Error when it fails."""
        if not self.connected or not self.update_char:
            raise GLib.Error("geen update-kanaal: firmware op het bordje is te oud voor draadloos bijwerken")
        kind = "request" if with_response else "command"
        args = GLib.Variant("(aya{sv})", (packet, {"type": GLib.Variant("s", kind)}))
        self._call(self.update_char, CHAR_IFACE, "WriteValue", args, timeout=10000)

    def packet_size(self) -> int:
        return self.mtu - 3

    def _write_failed(self, exc: GLib.Error) -> None:
        self.last_error = exc.message
        log.info("Schrijven naar bordje mislukt: %s", exc.message)
        needs_pairing = any(word in exc.message for word in ("NotPermitted", "NotAuthorized", "Authentication", "Insufficient"))
        if needs_pairing:
            self.status = "koppelen…"
            self.pair()
            return
        self._reset("verbinding verbroken")

    def _on_props(self, _bus, _sender, path, _iface, _signal, params, _data) -> None:
        iface, changed, _invalid = params.unpack()
        if iface == DEVICE_IFACE and path == self.device_path and changed.get("Connected") is False:
            self._reset("verbinding verbroken")
            return
        if iface == CHAR_IFACE and path == self.event_char and "Value" in changed:
            self._handle_value(bytes(changed["Value"]))

    def _handle_value(self, raw: bytes) -> None:
        try:
            message = json.loads(raw.decode())
        except (UnicodeDecodeError, ValueError):
            log.debug("Onleesbaar bericht van bordje: %r", raw)
            return
        self.on_message(message)
