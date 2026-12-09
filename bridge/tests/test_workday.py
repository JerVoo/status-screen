import sys
import tempfile
import unittest
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import claude, demo, screen, workday  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402
from bliep.store import Store, empty_state  # noqa: E402

TZ = ZoneInfo(DEFAULTS["work"]["tz"])
MORNING = datetime(2026, 12, 8, 8, 45, tzinfo=TZ).timestamp()
HOUR = 3600


def prompt(sid: str) -> dict:
    return {"hook_event_name": "UserPromptSubmit", "session_id": sid, "cwd": "/ws/acme/magento2"}


def edit(sid: str, path: str) -> dict:
    return {"hook_event_name": "PostToolUse", "session_id": sid, "cwd": "/ws/acme/magento2", "tool_name": "Edit",
            "tool_input": {"file_path": path}}


class DayTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_first_prompt_starts_the_day_and_counts(self) -> None:
        claude.handle_event(self.store, prompt("s1"), now=MORNING)
        claude.handle_event(self.store, edit("s1", "/a.php"), now=MORNING + 60)
        claude.handle_event(self.store, edit("s1", "/a.php"), now=MORNING + 70)  # same file in the same turn
        claude.handle_event(self.store, prompt("s2"), now=MORNING + HOUR)
        claude.handle_event(self.store, prompt("s1"), now=MORNING + 2 * HOUR)
        claude.handle_event(self.store, edit("s1", "/a.php"), now=MORNING + 2 * HOUR + 60)  # same file, next turn
        claude.handle_event(self.store, edit("s1", "/b.php"), now=MORNING + 2 * HOUR + 70)
        day = self.store.data["day"]
        self.assertEqual((day["start"], day["sessions"], day["files"]), (MORNING, ["s1", "s2"], ["/a.php", "/b.php"]))

    def test_prompts_before_work_start_do_not_start_the_day(self) -> None:
        early = datetime(2026, 12, 8, 0, 15, tzinfo=TZ).timestamp()
        claude.handle_event(self.store, prompt("s1"), now=early, work_start="08:30")
        self.assertEqual(self.store.data["day"]["start"], 0)
        claude.handle_event(self.store, prompt("s1"), now=MORNING, work_start="08:30")
        self.assertEqual(self.store.data["day"]["start"], MORNING)

    def test_a_new_date_starts_a_new_day(self) -> None:
        claude.handle_event(self.store, prompt("s1"), now=MORNING)
        claude.handle_event(self.store, prompt("s1"), now=MORNING + 24 * HOUR)
        self.assertEqual((self.store.data["day"]["start"], self.store.data["day"]["sessions"]), (MORNING + 24 * HOUR, ["s1"]))


class StreakTest(unittest.TestCase):
    def test_work_continues_the_streak(self) -> None:
        streak = workday.next_streak({}, 5, 1000)
        self.assertEqual(streak, {"since": 995, "seen": 1000, "idle": 5})
        self.assertEqual(workday.next_streak(streak, 300, 1030)["since"], 995)

    def test_break_that_ended_between_two_checks(self) -> None:
        streak = workday.next_streak({"since": 100, "seen": 1000, "idle": workday.BREAK_GAP - 15}, 5, 1030)
        self.assertEqual(streak["since"], 1025)

    def test_check_stores_the_streak(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            store = Store(Path(tmp) / "state.json")
            workday.check(store, 5, 1000)
            workday.check(store, 2, 1030)
            self.assertEqual(store.data["streak"], {"since": 995, "seen": 1030, "idle": 2})

    def test_long_idle_is_a_break(self) -> None:
        streak = workday.next_streak({"since": 995, "seen": 1000}, workday.BREAK_GAP, 1630)
        self.assertEqual(streak["since"], 0)
        self.assertEqual(workday.next_streak(streak, 2, 1660)["since"], 1658)

    def test_unchecked_gap_is_a_break(self) -> None:
        """The laptop slept or the bridge was stopped: the idle time starts over, but it was a break."""
        streak = workday.next_streak({"since": 995, "seen": 1000}, 30, 1000 + workday.BREAK_GAP + 60)
        self.assertEqual(streak["since"], 1000 + workday.BREAK_GAP + 30)

    def test_unchecked_streak_goes_stale(self) -> None:
        """No idle monitor for a while: the streak is not trusted any more."""
        streak = {"since": 100, "seen": 1000}
        self.assertEqual(workday.work_streak({"streak": streak}, 1030), 930)
        self.assertEqual(workday.work_streak({"streak": streak}, 1000 + workday.BREAK_GAP), 0)


def state_with(now: float, worked: float = 0, seen: float | None = None) -> dict:
    state = empty_state()
    state["last_change"] = now
    if worked:
        state["streak"] = {"since": now - worked, "seen": now if seen is None else seen}
    return state


class BreakScreenTest(unittest.TestCase):
    def frame(self, state: dict, now: float) -> dict:
        return screen.build_frame(state, DEFAULTS, now)

    def test_tired_bliep_before_the_break_alert(self) -> None:
        now = MORNING + 3 * HOUR
        frame = self.frame(state_with(now, worked=95 * 60), now)
        self.assertEqual((frame["s"], frame["ov"]["mood"], frame["ov"]["su"]), ("overview", "yawn", "1u 35m zonder pauze"))

    def test_tired_bliep_wins_over_a_working_session(self) -> None:
        now = MORNING + 3 * HOUR
        state = state_with(now, worked=95 * 60)
        state["sessions"]["s1"] = {"project": "acme/magento2", "status": "working", "since": now - 60, "files": []}
        self.assertEqual(self.frame(state, now)["ov"]["mood"], "yawn")

    def test_break_alert_after_two_hours(self) -> None:
        now = MORNING + 3 * HOUR
        frame = self.frame(state_with(now, worked=2 * HOUR + 60), now)
        self.assertEqual((frame["s"], frame["ev"]["tag"], frame["ev"]["cd"][0][0]), ("alert", "BLIEP//PAUZE", "2u 01m bezig"))
        self.assertEqual(frame["ack"], f"break-{int(now - 2 * HOUR - 60)}-1")

    def test_break_alert_leaves_after_a_while_and_comes_back(self) -> None:
        now = MORNING + 5 * HOUR
        self.assertEqual(self.frame(state_with(now, worked=2 * HOUR + screen.BREAK_SHOWN), now)["s"], "overview")
        frame = self.frame(state_with(now, worked=4 * HOUR + 60), now)
        self.assertTrue(frame["ack"].endswith("-2"))

    def test_tapped_away_break_alert_stays_away(self) -> None:
        now = MORNING + 3 * HOUR
        state = state_with(now, worked=2 * HOUR + 60)
        state["acked"][f"break-{int(now - 2 * HOUR - 60)}-1"] = now
        self.assertEqual(self.frame(state, now)["s"], "overview")

    def test_stale_streak_is_ignored(self) -> None:
        now = MORNING + 3 * HOUR
        frame = self.frame(state_with(now, worked=2 * HOUR + 60, seen=now - workday.BREAK_GAP), now)
        self.assertEqual((frame["s"], frame["ov"]["mood"]), ("overview", "idle"))


class DayDoneScreenTest(unittest.TestCase):
    def state(self, now: float, start: float) -> dict:
        state = state_with(now)
        state["day"] = {"date": "2026-12-08", "start": start, "sessions": ["a", "b"], "files": ["/1", "/2", "/3", "/4", "/5"]}
        return state

    def test_day_done_eight_hours_after_the_first_prompt(self) -> None:
        now = MORNING + 8 * HOUR + 300
        frame = screen.build_frame(self.state(now, MORNING), DEFAULTS, now)
        self.assertEqual((frame["s"], frame["ev"]["tag"], frame["ack"]), ("alert", "SHIFT//COMPLETE", "dayend-2026-12-08"))
        self.assertEqual(frame["ev"]["cd"], [["8u 05m gewerkt", "sinds 08:45"], ["2 sessies", "5 bestanden"]])

    def test_not_before_eight_hours_nor_long_after(self) -> None:
        for now in (MORNING + 8 * HOUR - 60, MORNING + 8 * HOUR + screen.DAY_DONE_SHOWN):
            self.assertEqual(screen.build_frame(self.state(now, MORNING), DEFAULTS, now)["s"], "overview")

    def test_shown_over_the_night_screen(self) -> None:
        late = datetime(2026, 12, 8, 11, 0, tzinfo=TZ).timestamp()
        now = late + 8 * HOUR + 60  # 19:01, after work hours
        frame = screen.build_frame(self.state(now, late), DEFAULTS, now)
        self.assertEqual((frame["s"], frame["idle"]), ("alert", screen.IDLE_NONE))

    def test_wins_of_today_on_a_third_card(self) -> None:
        now = MORNING + 8 * HOUR + 300
        state = self.state(now, MORNING)
        state["gitlab"]["events"] = [
            {"id": "d1", "kind": "deploy_success", "at": MORNING + HOUR, "active": True, "body": "x"},
            {"id": "d2", "kind": "deploy_success", "at": MORNING + 2 * HOUR, "active": True, "body": "x"},
            {"id": "d0", "kind": "deploy_success", "at": MORNING - 12 * HOUR, "active": True, "body": "x"},  # yesterday
        ]
        frame = screen.build_frame(state, DEFAULTS, now)
        self.assertEqual(frame["ev"]["cd"][2], ["2 deploys live", ""])


class DemoTest(unittest.TestCase):
    def test_demo_screens_show_their_screen(self) -> None:
        for hour in (7, 13):  # before 08:02 the demo day starts yesterday
            now = datetime(2026, 12, 8, hour, 30, tzinfo=TZ).timestamp()
            self.assertEqual(demo.frame_for("tired", DEFAULTS, now)["ov"]["mood"], "yawn")
            self.assertEqual(demo.frame_for("break", DEFAULTS, now)["ev"]["tag"], "BLIEP//PAUZE")
            self.assertEqual(demo.frame_for("day_done", DEFAULTS, now)["ev"]["tag"], "SHIFT//COMPLETE")


if __name__ == "__main__":
    unittest.main()
