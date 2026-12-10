import unittest
from unittest import mock

from gi.repository import GLib

from bliep import ble

ADDRESS = "D4:05:92:B7:46:46"
DEVICE = "/org/bluez/hci0/dev_D4_05_92_B7_46_46"
ADAPTER = "/org/bluez/hci0"


def objects(found: bool = True) -> dict:
    found_device = {DEVICE: {ble.DEVICE_IFACE: {"Address": ADDRESS, "Connected": False}}} if found else {}
    return {ADAPTER: {ble.ADAPTER_IFACE: {}}, **found_device}


class RepairTest(unittest.TestCase):
    """Pairing while the laptop is bonded already: only in the board's pairing mode the old bond goes."""

    def setUp(self) -> None:
        with mock.patch.object(ble, "system_bus"):
            self.link = ble.BleLink(lambda: ADDRESS, lambda _message: None)
        self.link.device_path = DEVICE
        self.calls: list[str] = []
        self.link._call = lambda _path, _iface, method, *_args, **_kw: self.calls.append(method)
        self.link._call_async = lambda _path, _iface, method, *_args, **_kw: self.calls.append(method)
        self.objects = objects()
        patcher = mock.patch.object(ble, "managed_objects", side_effect=lambda _bus: self.objects)
        patcher.start()
        self.addCleanup(patcher.stop)

    def already_bonded(self) -> None:
        self.link._after_pair(GLib.Error("GDBus.Error:org.bluez.Error.AlreadyExists: Already Exists"))

    def test_without_pairing_mode_the_bond_stays(self) -> None:
        self.already_bonded()
        self.assertEqual(self.calls, [])
        self.assertFalse(self.link.repair)

    def test_in_pairing_mode_the_old_bond_goes_and_it_pairs_once_found_again(self) -> None:
        self.link.board_pairing = True
        self.already_bonded()
        self.assertEqual(self.calls, ["RemoveDevice"])
        self.objects = objects(found=False)
        self.link._step()  # gone from BlueZ: discover, no pairing yet
        self.assertNotIn("Pair", self.calls)
        self.objects = objects()
        self.link._step()
        self.link._step()
        self.assertEqual(self.calls.count("Pair"), 1)
        self.assertFalse(self.link.repair)


if __name__ == "__main__":
    unittest.main()
