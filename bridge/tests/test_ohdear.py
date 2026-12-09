import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import ohdear, screen  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402
from bliep.store import empty_state  # noqa: E402


def monitor(result: str, snoozed: bool = False, enabled: bool = True) -> dict:
    return {"id": 7, "label": "acme.nl", "url": "https://acme.nl",
            "checks": [{"type": "certificate_health", "latest_run_result": "failed"},
                       {"type": "uptime", "enabled": enabled, "latest_run_result": result,
                        "active_snooze": {"ends_at": "x"} if snoozed else None}]}


class OhDearTest(unittest.TestCase):
    def test_down_means_a_failed_enabled_unsnoozed_uptime_check(self) -> None:
        self.assertTrue(ohdear.is_down(monitor("failed")))
        self.assertFalse(ohdear.is_down(monitor("succeeded")))
        self.assertFalse(ohdear.is_down(monitor("failed", snoozed=True)))
        self.assertFalse(ohdear.is_down(monitor("failed", enabled=False)))
        self.assertFalse(ohdear.is_down({"id": 8, "checks": []}))

    def test_down_and_back_up(self) -> None:
        down = ohdear.update({}, [monitor("failed")], 100)
        self.assertEqual(down["down"]["7"]["since"], 100)
        still = ohdear.update(down, [monitor("failed")], 160)
        self.assertEqual(still["down"]["7"]["since"], 100)  # down since the first poll that saw it
        up = ohdear.update(still, [monitor("succeeded")], 400)
        self.assertEqual((up["down"], up["up"]["7"]["at"], up["up"]["7"]["since"]), ({}, 400, 100))
        later = ohdear.update(up, [monitor("succeeded")], 400 + ohdear.UP_KEPT)
        self.assertEqual(later["up"], {})

    def test_alerts(self) -> None:
        state = empty_state()
        state["ohdear"] = ohdear.update({}, [monitor("failed")], 1000)
        cfg = DEFAULTS
        frame = screen.build_frame(state, cfg, 1000 + 120)
        self.assertEqual((frame["s"], frame["ev"]["tag"], frame["ev"]["cd"][0][0]), ("alert", "OHDEAR//DOWN", "acme.nl"))
        state["ohdear"] = ohdear.update(state["ohdear"], [monitor("succeeded")], 1300)
        frame = screen.build_frame(state, cfg, 1310)
        self.assertEqual((frame["ev"]["tag"], frame["ev"]["cd"][0][1]), ("OHDEAR//UP", "was 5 min plat"))
        self.assertEqual(screen.build_frame(state, cfg, 1300 + screen.AUTO_DISMISS + 1)["s"], "overview")


if __name__ == "__main__":
    unittest.main()
