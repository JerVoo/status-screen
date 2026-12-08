import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import ota  # noqa: E402


def fake_image(size: int, project: str = "bliep", version: str = "abc1234") -> bytes:
    """An ESP-IDF app image as far as the bridge looks at it: magic byte and app description."""
    head = bytearray(size)
    head[0] = ota.IMAGE_MAGIC
    struct.pack_into("<IIII", head, ota.APP_DESC_OFFSET, ota.APP_DESC_MAGIC, 0, 0, 0)
    head[ota.APP_DESC_OFFSET + 16:ota.APP_DESC_OFFSET + 16 + len(version)] = version.encode()
    head[ota.APP_DESC_OFFSET + 48:ota.APP_DESC_OFFSET + 48 + len(project)] = project.encode()
    return bytes(head)


class ImageTest(unittest.TestCase):
    def write(self, data: bytes) -> str:
        path = Path(self.tmp.name, "bliep.bin")
        path.write_bytes(data)
        return str(path)

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_reads_version_of_a_bliep_image(self) -> None:
        image = ota.read_image(self.write(fake_image(5000)))
        self.assertEqual((image.version, image.project, len(image.data)), ("abc1234", "bliep", 5000))

    def test_rejects_other_files(self) -> None:
        for data in (b"hello", fake_image(5000, project="other"), b"\0" * 5000, fake_image(ota.MAX_SIZE + 1)):
            with self.assertRaises(ValueError):
                ota.read_image(self.write(data))
        for path in ("/nope/bliep.bin", "/dev/zero", self.tmp.name):
            with self.assertRaises(ValueError):
                ota.read_image(path)

    def test_packets_cover_a_block_exactly(self) -> None:
        data = bytes(range(256)) * 20  # 5120 bytes: one full block and a short one
        packets = ota.data_packets(data, 1, 505)
        self.assertEqual(struct.unpack_from("<BHH", packets[0]), (ota.OP_DATA, 1, 0))
        self.assertEqual(b"".join(p[ota.DATA_HEADER:] for p in packets), data[ota.BLOCK:])
        self.assertTrue(all(len(p) <= 505 for p in packets))


class UpdaterTest(unittest.TestCase):
    def setUp(self) -> None:
        self.sent: list[tuple[bytes, bool]] = []
        self.link_up = True
        self.updater = ota.Updater(lambda packet, response: self.sent.append((packet, response)),
                                   lambda: 244, lambda: self.link_up)
        self.image = ota.Image(fake_image(ota.BLOCK * 2 + 100), "abc1234", "bliep")

    def tearDown(self) -> None:
        self.updater._stop_timer()

    def test_full_update(self) -> None:
        self.updater.prepare(self.image, {"battery": {"present": True, "pct": 80, "usb": False}})
        self.updater.begin()
        self.assertEqual(self.sent[0], (struct.pack("<BI", ota.OP_BEGIN, len(self.image.data)), True))
        self.updater.on_message({"t": "ota", "st": "ready", "to": "ota_1"})
        for block in range(3):
            packets = [p for p, _ in self.sent if p[0] == ota.OP_DATA and struct.unpack_from("<H", p, 1)[0] == block]
            self.assertTrue(packets, block)
            self.updater.on_message({"t": "ota", "st": "ack", "b": block})
        self.assertEqual(self.sent[-1], (bytes([ota.OP_END]), True))
        self.assertEqual(self.updater.state["state"], "checking")
        self.updater.on_message({"t": "ota", "st": "done"})
        self.assertEqual(self.updater.state["state"], "restarting")
        self.assertFalse(self.updater.active)  # frames again: the board needs one before it says hello
        self.updater.on_hello({"t": "hello", "fw": "abc1234", "part": "ota_1"})
        self.assertEqual((self.updater.state["state"], self.updater.state["pct"]), ("done", 100))

    def test_board_error_and_resend(self) -> None:
        self.updater.prepare(self.image, {})
        self.updater.begin()
        self.updater.on_message({"t": "ota", "st": "ready"})
        before = len(self.sent)
        self.updater._timed_out()  # no ack in time: block 0 again
        self.assertGreater(len(self.sent), before)
        self.updater.on_message({"t": "ota", "st": "error", "why": "ongeldige firmware"})
        self.assertEqual(self.updater.state["error"], "bordje: ongeldige firmware")
        self.assertEqual(self.sent[-1], (bytes([ota.OP_ABORT]), True))  # the board leaves its update screen

    def test_refuses_on_low_battery_or_without_link(self) -> None:
        with self.assertRaises(ValueError):
            self.updater.prepare(self.image, {"battery": {"present": True, "pct": 10, "usb": False}})
        self.link_up = False
        with self.assertRaises(ValueError):
            self.updater.prepare(self.image, {})

    def start(self) -> None:
        self.updater.prepare(self.image, {})
        self.updater.begin()
        self.updater.on_message({"t": "ota", "st": "ready", "to": "ota_0"})

    def test_lost_done_is_settled_by_the_hello_after_the_restart(self) -> None:
        self.start()
        self.updater.state["state"] = "checking"
        self.link_up = False
        self.updater._timed_out()
        self.assertEqual(self.updater.state["state"], "restarting")
        self.updater.on_hello({"t": "hello", "fw": "abc1234", "part": "ota_0"})
        self.assertEqual(self.updater.state["state"], "done")

    def test_rolled_back_image_is_an_error(self) -> None:
        self.start()
        self.updater.state["state"] = "restarting"
        self.updater.on_hello({"t": "hello", "fw": "abc1234", "part": "ota_1"})
        self.assertEqual(self.updater.state["state"], "error")

    def test_board_that_never_returns_is_an_error(self) -> None:
        self.start()
        self.updater.state["state"] = "restarting"
        self.updater._timed_out()
        self.assertEqual(self.updater.state["error"], "bordje kwam niet terug na de herstart")

    def test_retries_run_out_and_abort(self) -> None:
        self.start()
        for _ in range(ota.RETRIES + 1):
            self.updater._timed_out()
        self.assertEqual(self.updater.state["state"], "error")
        self.assertEqual(self.sent[-1], (bytes([ota.OP_ABORT]), True))

    def test_stale_ack_and_second_start_are_ignored(self) -> None:
        self.start()
        self.updater.on_message({"t": "ota", "st": "ack", "b": 5})
        self.assertEqual(self.updater.block, 0)
        with self.assertRaises(ValueError):
            self.updater.prepare(self.image, {})

    def test_disconnect_while_sending_fails_without_abort(self) -> None:
        self.start()
        self.link_up = False
        before = len(self.sent)
        self.updater._timed_out()
        self.assertEqual((self.updater.state["error"], len(self.sent)), ("verbinding verbroken", before))


if __name__ == "__main__":
    unittest.main()
