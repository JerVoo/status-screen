import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import desk  # noqa: E402


class CameraTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.proc = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def process(self, pid: int, *targets: str) -> None:
        fds = self.proc / str(pid) / "fd"
        fds.mkdir(parents=True)
        for number, target in enumerate(targets):
            os.symlink(target, fds / str(number))

    def test_a_process_with_a_video_device_open(self) -> None:
        self.process(10, "/dev/null", "socket:[1]")
        self.assertFalse(desk.camera_in_use(self.proc))
        self.process(11, "/dev/video0")
        self.assertTrue(desk.camera_in_use(self.proc))

    def test_only_video_devices_count(self) -> None:
        self.process(13, "/dev/video-loopback-config")
        self.assertFalse(desk.camera_in_use(self.proc))

    def test_unreadable_processes_are_skipped(self) -> None:
        (self.proc / "12").mkdir()  # no fd folder to read
        self.assertFalse(desk.camera_in_use(self.proc))


class ReturnTest(unittest.TestCase):
    def test_only_a_real_unlock_or_end_of_a_call_counts_as_being_back(self) -> None:
        self.assertTrue(desk.is_return("locked", True, False))
        self.assertFalse(desk.is_return("locked", None, False))  # first reading after a start
        self.assertFalse(desk.is_return("locked", False, True))
        self.assertTrue(desk.is_return("camera", True, False))  # a call ended
        self.assertFalse(desk.is_return("camera", False, True))
        self.assertFalse(desk.is_return("other", True, False))


if __name__ == "__main__":
    unittest.main()
