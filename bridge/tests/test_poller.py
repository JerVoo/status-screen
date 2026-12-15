import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import poller  # noqa: E402
from bliep.store import Store  # noqa: E402


class PollerTest(unittest.TestCase):
    def test_failure_keeps_data_and_pushes_once(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            store = Store(Path(tmp) / "state.json")
            store.data["weather"] = {"ok": True, "temp": 7}
            pushes = []
            store.on_change(lambda: pushes.append(1))
            worker = poller.Poller(store, dict)
            worker._failed("weather", "timeout")
            worker._failed("weather", "timeout")  # the same failure again: nothing new to save or show
            self.assertEqual(store.data["weather"], {"ok": False, "temp": 7, "error": "timeout"})
            self.assertEqual(len(pushes), 1)
            worker._failed("weather", "HTTP 500")
            self.assertEqual(len(pushes), 2)


if __name__ == "__main__":
    unittest.main()
