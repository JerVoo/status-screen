import sys
import tempfile
import unittest
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import claude, level, screen, workday  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402
from bliep.store import Store, empty_state  # noqa: E402

TZ = ZoneInfo(DEFAULTS["work"]["tz"])
NOW = datetime(2026, 12, 8, 14, 0, tzinfo=TZ).timestamp()
DAY = 86400


def gitlab_event(event_id: str, kind: str) -> dict:
    return {"id": event_id, "kind": kind, "at": NOW, "active": True, "body": "x"}


class LevelTest(unittest.TestCase):
    def test_every_level_costs_more(self) -> None:
        self.assertEqual(level.level_for(0), (1, 0, 100))
        self.assertEqual(level.level_for(99), (1, 99, 100))
        self.assertEqual(level.level_for(100), (2, 0, 200))
        self.assertEqual(level.level_for(300), (3, 0, 300))

    def test_xp_counts_once_and_levels_up(self) -> None:
        state = empty_state()
        self.assertFalse(level.award(state, "d1", "deploy_success", NOW))
        self.assertFalse(level.award(state, "d1", "deploy_success", NOW))  # same deploy again: nothing
        self.assertEqual(state["level"]["xp"], 50)
        self.assertTrue(level.award(state, "d2", "deploy_success", NOW + 1))
        self.assertEqual(state["level"]["up"], {"level": 2, "at": NOW + 1})

    def test_gitlab_events_before_the_first_run_earn_nothing(self) -> None:
        state = empty_state()
        state["gitlab"]["events"] = [gitlab_event("old", "deploy_success")]
        self.assertFalse(level.from_gitlab(state, NOW))
        state["gitlab"]["events"].append(gitlab_event("new", "mr_approved"))
        state["gitlab"]["events"].append(gitlab_event("other", "pipeline_failed"))
        self.assertTrue(level.from_gitlab(state, NOW))
        self.assertEqual(state["level"]["xp"], 30)

    def test_xp_is_only_counted_after_a_new_gitlab_poll(self) -> None:
        state = empty_state()
        earned, poll = level.from_poll(state, NOW, None)  # first tick: sets up the record
        self.assertEqual((earned, poll), (False, 0))
        state["gitlab"]["events"] = [gitlab_event("d1", "deploy_success")]
        self.assertEqual(level.from_poll(state, NOW, poll), (False, 0))  # same poll: not looked at
        state["gitlab"]["last_poll"] = NOW
        self.assertEqual(level.from_poll(state, NOW, poll), (True, NOW))
        self.assertEqual(state["level"]["xp"], 50)

    def test_an_old_success_never_pays_again(self) -> None:
        """GitLab keeps success events: once their key is forgotten they must not count again."""
        state = empty_state()
        state["gitlab"]["events"] = [gitlab_event("seed", "pipeline_success")]
        level.from_gitlab(state, NOW)  # first run
        state["gitlab"]["events"].append(gitlab_event("d1", "deploy_success"))
        level.from_gitlab(state, NOW)
        for day in range(1, 8):
            level.from_gitlab(state, NOW + day * DAY)
        self.assertEqual(state["level"]["xp"], 50)

    def test_an_mr_earns_once_however_many_approvals(self) -> None:
        state = empty_state()
        level.from_gitlab(state, NOW)
        state["gitlab"]["events"] = [gitlab_event("mr-1-approved-1-0", "mr_approved") | {"path": "acme/shop", "iid": 7},
                                     gitlab_event("mr-1-approved-2-0", "mr_approved") | {"path": "acme/shop", "iid": 7}]
        level.from_gitlab(state, NOW)
        self.assertEqual(state["level"]["xp"], 30)

    def test_finished_turns_are_not_remembered(self) -> None:
        state = empty_state()
        level.award(state, None, "claude_done", NOW)
        level.award(state, None, "claude_done", NOW)
        self.assertEqual((state["level"]["xp"], state["level"]["seen"]), (2, {}))

    def test_old_keys_are_forgotten(self) -> None:
        state = empty_state()
        level.award(state, "a", "claude_done", NOW)
        level.award(state, "b", "claude_done", NOW + level.SEEN_KEEP)
        self.assertEqual(list(state["level"]["seen"]), ["b"])

    def test_unlocks_by_level(self) -> None:
        self.assertEqual(level.unlocked(1, "acc"), [])
        self.assertEqual(level.unlocked(8, "acc"), ["cap", "shades", "headphones", "antenna", "scarf", "crown"])
        self.assertEqual(level.unlocked(7, "face"), ["wink"])

    def test_newest_accessory_on_its_day_then_one_per_day(self) -> None:
        state = {"level": {"xp": 300, "up": {"level": 3, "at": NOW - 3600}}}  # level 3: cap and shades
        self.assertEqual(level.worn(state, NOW, TZ), "shades")
        worn = {level.worn(state, NOW + d * DAY, TZ) for d in range(1, 3)}
        self.assertEqual(worn, {"cap", "shades"})
        self.assertEqual(level.worn({"level": {"xp": 50}}, NOW, TZ), "")

    def test_daily_accessory_on_the_day_of_a_new_expression(self) -> None:
        state = {"level": {"xp": 2100, "up": {"level": 7, "at": NOW - 60}}}  # level 7 unlocks the wink, no accessory
        accessories = level.unlocked(7, "acc")
        today = datetime.fromtimestamp(NOW, TZ).date().toordinal()
        self.assertEqual(level.worn(state, NOW, TZ), accessories[today % len(accessories)])


class EarnTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_finished_claude_turn(self) -> None:
        payload = {"hook_event_name": "Stop", "session_id": "s1", "cwd": "/ws/acme/magento2"}
        claude.handle_event(self.store, payload, now=NOW)
        self.assertEqual(self.store.data["level"]["xp"], 1)

    def test_break_after_a_long_stretch(self) -> None:
        start = NOW - 30 - workday.LONG_STRETCH  # worked the whole stretch up to the last check
        self.store.data["streak"] = {"since": start, "seen": NOW - 30, "idle": 0}
        workday.check(self.store, workday.BREAK_GAP, NOW)
        self.assertEqual(self.store.data["level"]["xp"], 10)

    def test_one_break_earns_once(self) -> None:
        self.store.data["streak"] = {"since": NOW - 30 - workday.LONG_STRETCH, "seen": NOW - 30, "idle": 0}
        workday.check(self.store, workday.BREAK_GAP, NOW)
        workday.check(self.store, workday.BREAK_GAP + 30, NOW + 30)
        workday.check(self.store, 5, NOW + 900)
        self.assertEqual(self.store.data["level"]["xp"], 10)

    def test_no_xp_for_a_short_stretch(self) -> None:
        self.store.data["streak"] = {"since": NOW - 1800, "seen": NOW - 30, "idle": 0}
        workday.check(self.store, workday.BREAK_GAP, NOW)
        self.assertFalse(self.store.data["level"])


class LevelScreenTest(unittest.TestCase):
    def state(self, xp: int, up: dict | None = None) -> dict:
        state = empty_state()
        state["last_change"] = NOW
        state["level"] = {"xp": xp, "seen": {}, "up": up or {}}
        return state

    def test_level_and_accessory_on_the_overview(self) -> None:
        frame = screen.build_frame(self.state(450, {"level": 3, "at": NOW - 7200}), DEFAULTS, NOW)
        self.assertEqual((frame["s"], frame["ov"]["lv"], frame["ov"]["xp"]), ("overview", 3, 50))
        self.assertEqual(frame["ov"]["acc"], ["shades", screen.YELLOW])

    def test_level_up_alert(self) -> None:
        frame = screen.build_frame(self.state(310, {"level": 3, "at": NOW - 60}), DEFAULTS, NOW)
        self.assertEqual((frame["s"], frame["ack"]), ("alert", "level-3"))
        self.assertEqual(frame["ev"]["cd"], [["Level 3", "nieuw: zonnebril"], ["10/300 XP", "naar level 4"]])
        later = NOW + screen.LEVEL_UP_SHOWN
        self.assertEqual(screen.build_frame(self.state(310, {"level": 3, "at": NOW - 60}), DEFAULTS, later)["s"],
                         "overview")

    def test_tapped_away_level_up_stays_away(self) -> None:
        state = self.state(310, {"level": 3, "at": NOW - 60})
        state["acked"]["level-3"] = NOW
        self.assertEqual(screen.build_frame(state, DEFAULTS, NOW)["s"], "overview")

    def test_unlocked_expressions_take_turns_when_calm(self) -> None:
        moods = {screen.build_frame(self.state(2100), DEFAULTS, NOW + i * screen.EXPRESSION_EVERY)["ov"]["mood"]
                 for i in range(2)}  # level 7: wink
        self.assertEqual(moods, {"idle", "wink"})
        frame = screen.build_frame(self.state(2100), DEFAULTS, NOW)
        self.assertEqual(frame["ov"]["cl"], "alles rustig")


if __name__ == "__main__":
    unittest.main()
