import json
import sys
import unittest
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import demo, screen  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402
from bliep.store import empty_state  # noqa: E402

TZ = ZoneInfo("Europe/Amsterdam")
WORKTIME = datetime(2026, 12, 8, 13, 9, tzinfo=TZ).timestamp()
EVENING = datetime(2026, 12, 8, 21, 0, tzinfo=TZ).timestamp()
CFG = {**DEFAULTS, "clients": {"root": "/ws", "names": {"globex": "Globex B.V."}}}


def state_with(now: float) -> dict:
    state = empty_state()
    state["last_change"] = now
    state["gitlab"].update(configured=True, ok=True)
    return state


def gitlab_event(kind: str, at: float, **extra) -> dict:
    return {"id": f"{kind}-1", "kind": kind, "body": "x", "at": at, "active": True, **extra}


def session(status: str, since: float, folder: str = "/ws/acme/magento2", **extra) -> dict:
    return {"project": "acme/magento2", "folder": folder, "status": status, "detail": "", "since": since,
            "files": [], **extra}


class PriorityTest(unittest.TestCase):
    def test_empty_state_is_overview(self) -> None:
        frame = screen.build_frame(state_with(WORKTIME), CFG, WORKTIME)
        self.assertEqual((frame["v"], frame["s"], frame["ack"], frame["al"]), (2, "overview", "", 0))
        self.assertEqual(frame["hd"], "DI 8 DEC · WK 50")

    def test_pipeline_failure_beats_everything(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [
            gitlab_event("mr_approved", WORKTIME),
            gitlab_event("mr_changes_requested", WORKTIME),
            gitlab_event("pipeline_failed", WORKTIME - 300, path="acme/zoekdienst", ref="main", job="unit-tests"),
        ]
        state["sessions"]["s"] = session("waiting", WORKTIME)
        frame = screen.build_frame(state, CFG, WORKTIME)
        ev = frame["ev"]
        self.assertEqual((frame["s"], frame["al"], frame["ack"]), ("alert", 3, "pipeline_failed-1"))
        self.assertEqual((ev["ly"], ev["bg"], ev["mood"], ev["fx"]), ("center", screen.RED, "failed", ""))
        self.assertEqual(ev["cd"], [["Acme · zoekdienst", "main · unit-tests"]])
        self.assertEqual(ev["ft"], ["Tik om te sluiten", "swipe omlaag: later"])
        self.assertEqual(ev["du"], 0)

    def test_approved_mr_shows_client_ticket_and_countdown(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("mr_approved", WORKTIME - 10, path="globex/magento2", iid=482,
                                                  title="Caching", ticket=1234, approvals="2/2", mergeable=True)]
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual(ev["cd"], [["!482 Caching", "Globex B.V. · #1234 · klaar om te mergen", "2/2"]])
        self.assertEqual((ev["fx"], ev["at"], ev["du"]), ("confetti", int(WORKTIME - 10), 30))
        self.assertEqual(ev["ft"][1], "verdwijnt zo")

    def test_resolved_threads_alert_and_senor_code(self) -> None:
        state = state_with(WORKTIME)
        fields = {"path": "globex/magento2", "iid": 77, "title": "Voorraad", "threads": 2, "url": "https://x/77"}
        state["gitlab"]["events"] = [gitlab_event("threads_resolved", WORKTIME, by="Sanne", **fields)]
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual(ev["cd"], [["!77 Voorraad", "2 threads · Globex B.V."], ["Sanne", "loste ze op"]])
        state["gitlab"]["events"] = [gitlab_event("senor_resolved", WORKTIME, by="Señor Code", **fields)]
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual((ev["tag"], ev["ft"][0]), ("SEÑOR CODE", "Tik om te openen"))

    def test_good_news_leaves_after_half_a_minute_and_a_request_stays(self) -> None:
        state = state_with(WORKTIME)
        for kind in ("threads_resolved", "mr_approved", "pipeline_success"):
            state["gitlab"]["events"] = [gitlab_event(kind, WORKTIME)]
            self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 29)["ev"]["du"], screen.AUTO_DISMISS)
            self.assertNotIn("ev", screen.build_frame(state, CFG, WORKTIME + 31))
        for kind in ("mr_changes_requested", "client_comment", "pipeline_failed"):
            state["gitlab"]["events"] = [gitlab_event(kind, WORKTIME)]
            self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 3600)["ev"]["du"], 0)

    def test_swipe_down_snoozes_an_alert_that_stays(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual((ev["sz"], ev["ft"][1]), (1, "swipe omlaag: later"))
        state["snoozed"] = {"pipeline_failed-1": WORKTIME + screen.SNOOZE}
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 60)["s"], "overview")
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME + screen.SNOOZE)["ack"], "pipeline_failed-1")

    def test_good_news_a_permission_and_a_meeting_cannot_be_snoozed(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("mr_approved", WORKTIME)]
        self.assertNotIn("sz", screen.build_frame(state, CFG, WORKTIME)["ev"])
        state = state_with(WORKTIME)
        state["sessions"]["aaaaaaaa-1"] = session("waiting", WORKTIME, permission="pm-1")
        self.assertNotIn("sz", screen.build_frame(state, CFG, WORKTIME)["ev"])
        state = state_with(WORKTIME)
        start = WORKTIME + 180
        state["calendar"]["events"] = [{"id": "e1", "title": "Stand-up", "start": start, "end": start + 900,
                                        "meet": "https://meet.google.com/abc"}]
        self.assertNotIn("sz", screen.build_frame(state, CFG, WORKTIME)["ev"])

    def test_waiting_combines_sessions_and_acks_them_together(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("mr_approved", WORKTIME)]
        state["sessions"]["aaaaaaaa-1"] = session("waiting", WORKTIME - 60, name="Prijzen", detail="wil iets")
        state["sessions"]["bbbbbbbb-2"] = session("waiting", WORKTIME, folder="/ws/globex/api", question="Welke DB?")
        frame = screen.build_frame(state, CFG, WORKTIME)
        ev = frame["ev"]
        self.assertEqual(ev["q"], "Welke DB?")  # the question of the most recent waiting session
        self.assertEqual((ev["ti"], ev["n"], frame["al"]), ("Claude wacht\nop jou", True, 2))
        self.assertEqual(ev["cd"], [["Globex B.V.", "magento2", "zojuist"], ["Acme", "Prijzen · wil iets", "1 min"]])
        self.assertEqual(frame["ack"], f"cwa-bbbbbbbb-{int(WORKTIME)}|cwa-aaaaaaaa-{int(WORKTIME - 60)}")
        for part in frame["ack"].split("|"):
            state["acked"][part] = WORKTIME
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ev"]["mood"], "party")

    def test_sound_switch_and_site_down_sound(self) -> None:
        state = state_with(WORKTIME)
        state["ohdear"] = {"down": {"1": {"label": "acme.nl", "url": "https://acme.nl", "since": WORKTIME - 60}},
                           "up": {}}
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual((frame["sn"], frame["ev"]["snd"]), (1, "site_down"))
        quiet = {**CFG, "device": {**CFG["device"], "sound": False}}
        self.assertEqual(screen.build_frame(state, quiet, WORKTIME)["sn"], 0)
        state["ohdear"] = {"down": {}, "up": {}}
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        self.assertNotIn("snd", screen.build_frame(state, CFG, WORKTIME)["ev"])

    def test_acked_event_is_skipped(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        state["acked"]["pipeline_failed-1"] = WORKTIME
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["s"], "overview")

    def test_approved_expires_after_two_minutes_and_done_after_thirty_seconds(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("mr_approved", WORKTIME - 121)]
        state["sessions"]["a"] = session("done", WORKTIME - 31)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["s"], "overview")
        state["sessions"]["a"] = session("done", WORKTIME - 10)
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual((ev["at"], ev["du"], ev["ft"][1]), (int(WORKTIME - 10), 30, "verdwijnt zo"))

    def test_done_card_counts_files(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("done", WORKTIME, name="docs", files=["a", "b"])
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual((ev["bg"], ev["cd"]), (screen.VIOLET, [["Acme", "docs · 2 bestanden"]]))

    def test_old_events_without_fields_still_render(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("mr_changes_requested", WORKTIME, body="acme/magento2 · !4\nFix")]
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ev"]["cd"], [["Fix", "acme/magento2 · !4"]])

    def test_limit_card_above_threshold(self) -> None:
        state = state_with(WORKTIME)
        state["usage"]["five_hour"] = {"pct": 86, "resets_at": int(WORKTIME + 47 * 60)}
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual((frame["s"], frame["al"]), ("overview", 1))
        self.assertEqual(frame["lm"], [86, "5-uurslimiet bijna op", "86% gebruikt · reset over 47 min"])
        # 84 % of the window passed: at this pace 102 % by the reset, so it runs out before
        self.assertEqual(frame["us"]["a"], [86, "reset over 47 min", 1, 84, 102, "~102% bij reset",
                                            screen.RED])
        self.assertEqual(frame["us"]["m"], "Op dit tempo is je 5-uurslimiet om 13:50 op")

    def test_usage_pace(self) -> None:
        state = state_with(WORKTIME)
        state["usage"]["five_hour"] = {"pct": 20, "resets_at": int(WORKTIME + 2.5 * 3600)}  # half the window passed
        state["usage"]["seven_day"] = {"pct": 30, "resets_at": int(WORKTIME + 6.9 * 86400)}  # too early to tell
        usage = screen.build_frame(state, CFG, WORKTIME)["us"]
        self.assertEqual(usage["a"][3:], [50, 40, "~40% bij reset", screen.LIME])
        self.assertEqual(usage["b"][3:], [1, -1, "", screen.LABEL])
        self.assertEqual((usage["m"], usage["mood"]), ("Op dit tempo haal je de reset", "idle"))  # week: no pace yet
        state["usage"]["seven_day"] = {"pct": 10, "resets_at": int(WORKTIME + 3.5 * 86400)}  # 20 % at the reset
        usage = screen.build_frame(state, CFG, WORKTIME)["us"]
        self.assertEqual((usage["m"], usage["mood"]), ("Lekker bezig: ruim binnen je limieten", "happy"))
        state["usage"]["five_hour"]["pct"] = 35  # 70 % at the reset: fine, but not easy
        usage = screen.build_frame(state, CFG, WORKTIME)["us"]
        self.assertEqual((usage["m"], usage["mood"]), ("Op dit tempo haal je de reset", "idle"))

    def test_limit_card_returns_at_urgent_level(self) -> None:
        state = state_with(WORKTIME)
        resets = int(WORKTIME + 2 * 86400)
        state["usage"]["seven_day"] = {"pct": 81, "resets_at": resets}
        state["acked"][screen.build_frame(state, CFG, WORKTIME)["ack"]] = WORKTIME
        self.assertNotIn("lm", screen.build_frame(state, CFG, WORKTIME))
        state["usage"]["seven_day"]["pct"] = 96
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual((frame["ack"], frame["al"]), (f"usage-seven_day-95-{resets}", 2))
        self.assertEqual(frame["lm"][1], "Weeklimiet bijna op")

    def test_limit_card_without_reset_moment_returns_in_a_later_block(self) -> None:
        state = state_with(WORKTIME)
        state["usage"]["five_hour"] = {"pct": 85, "resets_at": 0}
        state["acked"][screen.build_frame(state, CFG, WORKTIME)["ack"]] = WORKTIME
        self.assertNotIn("lm", screen.build_frame(state, CFG, WORKTIME + 60))
        self.assertIn("lm", screen.build_frame(state, CFG, WORKTIME + 5 * 3600))

    def test_alert_goes_before_limit_card(self) -> None:
        state = state_with(WORKTIME)
        state["usage"]["five_hour"] = {"pct": 90, "resets_at": int(WORKTIME + 600)}
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual(frame["s"], "alert")
        self.assertNotIn("lm", frame)


class IdleTest(unittest.TestCase):
    def test_rest_after_ten_minutes(self) -> None:
        frame = screen.build_frame(state_with(WORKTIME - 601), CFG, WORKTIME)
        self.assertEqual(frame["idle"], screen.IDLE_REST)
        self.assertEqual(frame["rs"]["since"], "12:58")

    def test_bored_after_thirty_then_swaps_every_five_minutes(self) -> None:
        state = state_with(WORKTIME - 1801)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_BORED)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 300)["idle"], screen.IDLE_REST)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 600)["idle"], screen.IDLE_BORED)

    def test_not_resting_while_claude_works(self) -> None:
        state = state_with(WORKTIME - 1801)
        state["sessions"]["a"] = session("working", 0)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_NONE)

    def test_locked_screen_rests_at_once_even_while_claude_works(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", 0)
        state["desk"] = {"locked": True}
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_REST)
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_NONE)  # an alert still shows

    def test_locked_screen_at_night_stays_night(self) -> None:
        state = state_with(EVENING)
        state["desk"] = {"locked": True}
        self.assertEqual(screen.build_frame(state, CFG, EVENING)["idle"], screen.IDLE_NIGHT)

    def test_webcam_on_shows_the_camera_screen_but_not_over_an_alert(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", 0)
        state["desk"] = {"camera": True, "camera_since": WORKTIME - 600}
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual((frame["idle"], frame["cs"]), (screen.IDLE_CAMERA, "12:59"))
        state["gitlab"]["events"] = [gitlab_event("pipeline_failed", WORKTIME)]
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_NONE)

    def test_camera_beats_the_locked_screen(self) -> None:
        state = state_with(WORKTIME)
        state["desk"] = {"camera": True, "locked": True}
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["idle"], screen.IDLE_CAMERA)

    def test_night_outside_work_hours(self) -> None:
        self.assertEqual(screen.build_frame(state_with(EVENING), CFG, EVENING)["idle"], screen.IDLE_NIGHT)

    def test_touch_wakes_up_at_night(self) -> None:
        state = state_with(EVENING)
        state["last_touch"] = EVENING - 10
        self.assertEqual(screen.build_frame(state, CFG, EVENING)["idle"], screen.IDLE_NONE)


class OverviewTest(unittest.TestCase):
    def test_tiles_reflect_gitlab_offline(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["ok"] = False
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual(frame["ov"]["m"][1], "GitLab offline")

    def test_tiles_and_bliep_follow_sessions(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", 0, agents=[
            {"id": "main", "name": "hoofdagent", "model": "Opus 5.5", "tokens": 1, "running": True},
            {"id": "x", "name": "Explore", "model": "Haiku 5.5", "tokens": 1, "running": True}])
        state["gitlab"]["summary"].update(pipelines_today=5, pipelines_ok=5)
        ov = screen.build_frame(state, CFG, WORKTIME)["ov"]
        self.assertEqual(ov["c"], ["1", "1 bezig", screen.VIOLET])
        self.assertEqual(ov["p"], ["5/5", "groen vandaag", screen.LIME])
        self.assertEqual((ov["mood"], ov["ti"], ov["su"]), ("working", "Druk aan het werk", "1 sessie · 1 agents bezig"))

    def test_background_agent_keeps_a_finished_session_busy(self) -> None:
        state = state_with(WORKTIME)
        agents = [{"name": "hoofdagent", "running": False, "model": "Opus 5.5", "tokens": 1000},
                  {"name": "general-purpose", "running": True, "model": "Opus 5.5", "tokens": 500}]
        state["sessions"]["a"] = session("done", WORKTIME - 600, agents=agents)
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual((frame["ov"]["ti"], frame["ss"]["r"][0][2]), ("Druk aan het werk", "BEZIG"))
        state["sessions"]["a"]["since"] = WORKTIME - 5  # turn just ended, agent still running: no "klaar"
        self.assertNotEqual(screen.build_frame(state, CFG, WORKTIME)["s"], "alert")
        agents[1]["running"] = False
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ov"]["ti"], "Alles rustig")

    def test_waiting_beats_working_in_bliep_tile(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", 0)
        state["sessions"]["b"] = session("waiting", 0)
        ov = screen.build_frame(state, CFG, WORKTIME)["ov"]
        self.assertEqual((ov["mood"], ov["col"], ov["c"][1]), ("waiting", screen.YELLOW, "1 wacht"))

    def test_every_demo_frame_fits_the_board_buffer(self) -> None:
        for name in demo.SCREENS:
            size = len(json.dumps(demo.frame_for(name, DEFAULTS, WORKTIME), ensure_ascii=False).encode())
            self.assertLess(size, 3072, name)  # board buffer is 4096 bytes (firmware main.c FRAME_BUFFER)

    def test_frame_with_wide_characters_is_trimmed_to_fit(self) -> None:
        state = demo.state_for("sessions", WORKTIME)
        wide = "\x01😀" * 40  # control characters become 6-byte JSON escapes
        gitlab = state["gitlab"]
        gitlab["mrs"] = [{**gitlab["mrs"][0], "iid": i, "title": wide} for i in range(6)]
        gitlab["pipes"] = [{**gitlab["pipes"][0], "ref": wide} for _ in range(6)]
        for sid in state["sessions"]:
            state["sessions"][sid]["name"] = wide
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertLessEqual(len(screen.encode(frame)), screen.FRAME_BYTES)
        self.assertTrue(frame["mr"]["r"] and frame["pl"]["r"] and frame["ss"]["r"])


class ListsTest(unittest.TestCase):
    def test_mr_and_pipeline_lists(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["mrs"] = [
            {"project": "a/magento2", "path": "acme/magento2", "iid": 1, "title": "Open", "ticket": 0, "status": "open"},
            {"project": "q/magento2", "path": "globex/magento2", "iid": 2, "title": "Nee", "ticket": 5,
             "status": "denied"},
        ]
        state["gitlab"]["pipes"] = [
            {"status": "success", "ref": "main", "path": "acme/zoekdienst", "at": WORKTIME - 600, "url": ""},
            {"status": "running", "ref": "feature/x", "path": "acme/magento2", "at": WORKTIME, "url": ""},
        ]
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual(frame["mr"]["r"][0], ["Globex B.V.", "#5", "!2 Nee", "AFGEKEURD", screen.ORANGE])
        self.assertEqual(frame["pl"]["r"][0], ["Acme", "13:09", "feature/x", "BEZIG", screen.VIOLET])
        self.assertEqual(frame["pl"]["f"], "1 geslaagd · 0 gefaald")

    def test_running_pipelines_come_first_with_a_bar(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["pipes"] = [
            {"status": "running", "ref": "feature/x", "path": "acme/magento2", "at": WORKTIME, "url": "u1"},
            {"status": "success", "ref": "main", "path": "acme/zoekdienst", "at": WORKTIME - 600, "url": "u2"},
        ]
        state["gitlab"]["running"] = [
            {"path": "acme/magento2", "ref": "feature/x", "pct": 40, "stage": "test", "by": "", "mine": True,
             "url": "u1", "started": WORKTIME - 60},
            {"path": "globex/magento2", "ref": "develop", "pct": 75, "stage": "build", "by": "Mark Jansen",
             "mine": False, "url": "u3", "started": WORKTIME - 30},
        ]
        frame = screen.build_frame(state, CFG, WORKTIME)
        rows = frame["pl"]["r"]
        self.assertEqual(rows[0], ["Acme", "13:08", "feature/x · jij · test", "40%", screen.VIOLET, 40])
        self.assertEqual(rows[1][2], "develop · Mark · build")
        self.assertEqual([r[2] for r in rows[2:]], ["main"])  # mine that runs is not listed twice
        self.assertEqual(frame["pl"]["h"], "PIPELINES · 2 LOPEN NU")
        self.assertEqual(frame["ov"]["p"][1:], ["2 lopen nu", screen.VIOLET])

    def test_success_alert_opens_link_and_disappears(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["events"] = [gitlab_event("pipeline_success", WORKTIME - 10, path="acme/zoekdienst", ref="main",
                                                  url="https://x")]
        ev = screen.build_frame(state, CFG, WORKTIME)["ev"]
        self.assertEqual((ev["ti"], ev["ft"][0], ev["du"]), ("Pipeline\ngeslaagd", "Tik om te openen", 30))
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME + 21)["s"], "overview")


class SessionsTest(unittest.TestCase):
    def test_sessions_block_lists_agents(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", WORKTIME - 360, name="Fix", agents=[
            {"id": "main", "name": "hoofdagent", "model": "Opus 5.5", "tokens": 48200, "running": True},
            {"id": "x", "name": "Explore", "model": "Haiku 5.5", "tokens": 12400, "running": False},
            {"id": "y", "name": "Plan", "model": "Sonnet 5.5", "tokens": 21000, "running": True}])
        ss = screen.build_frame(state, CFG, WORKTIME)["ss"]
        self.assertEqual(ss["h"], "CLAUDE CODE · 1 SESSIE")
        self.assertEqual(ss["f"], ["1 sessie · 1 actief", "81,6k"])
        client, title, badge, color, agents, task, meta, detail = ss["r"][0]
        self.assertEqual((client, title, badge, color, detail), ("Acme", "Fix", "BEZIG", screen.VIOLET, ""))
        self.assertEqual(meta, ["Opus 5.5", screen.MODEL_COLOR["Opus"], "48,2k tokens · al 6 min bezig"])
        # only the subagents that still run: Explore is done
        self.assertEqual(agents, [["Plan", 1, "Sonnet 5.5", screen.MODEL_COLOR["Sonnet"], "21,0k"]])
        state["sessions"]["a"].update(since=WORKTIME - 30, started=WORKTIME - 1800)  # a permission 30 s ago
        meta = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0][6]
        self.assertEqual(meta[2], "48,2k tokens · al 30 min bezig")  # counted from the start of the session
        state["sessions"]["a"].update(status="waiting", detail="wil een commando uitvoeren", since=WORKTIME - 30)
        row = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0]
        self.assertEqual((row[2], row[6][2], row[7]), ("WACHT", "48,2k tokens · wacht net", "wil een commando uitvoeren"))

    def test_subagents_give_way_until_the_cards_fit(self) -> None:
        state = state_with(WORKTIME)
        subs = [{"id": f"x{i}", "name": f"Agent {i}", "model": "Haiku 5.5", "tokens": 1, "running": True}
                for i in range(3)]
        tasks = [{"id": "1", "text": "Stap", "doing": "", "status": "pending", "done_at": None}]
        for key in "abc":
            state["sessions"][key] = session("working", WORKTIME, tasks=tasks, agents=[
                {"id": "main", "name": "hoofdagent", "model": "Opus 5.5", "tokens": 1, "running": True}, *subs])
        rows = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"]
        self.assertEqual([len(row[4]) for row in rows], [1, 0, 0])  # three cards with a task list: room for one
        for key in "abc":
            state["sessions"][key].update(status="waiting", detail="wil een commando uitvoeren")
        rows = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"]
        self.assertEqual([(len(row[4]), bool(row[5])) for row in rows], [(0, True), (0, False), (0, False)])
        self.assertLessEqual(sum(map(screen._card_height, rows)) + 2 * screen.CARD_GAP, screen.CARDS_H)
        del state["sessions"]["c"]
        rows = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"]
        self.assertEqual([len(row[4]) for row in rows], [screen.AGENTS_PER_SESSION] * 2)

    def test_task_list_with_a_guess_of_the_time_left(self) -> None:
        state = state_with(WORKTIME)
        tasks = [{"id": str(i), "text": f"Stap {i}", "doing": f"Doet stap {i}", "status": "pending", "done_at": None}
                 for i in range(1, 6)]
        state["sessions"]["a"] = session("working", WORKTIME, tasks=tasks, tasks_since=WORKTIME - 600)
        task = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0][5]
        self.assertEqual(task, [0, 5, "Stap 1", ""])  # nothing underway yet: the first one to do, no guess
        tasks[0].update(status="completed", done_at=WORKTIME - 300)
        tasks[1].update(status="completed", done_at=WORKTIME)
        tasks[2]["status"] = "in_progress"
        task = screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0][5]
        self.assertEqual(task, [2, 5, "Doet stap 3", "nog ~15 min"])  # 5 min a task, three to go
        state["sessions"]["a"]["tasks_since"] = WORKTIME + 60  # a new list that carries the old finished ones along
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0][5][3], "")  # no guess from those
        for t in tasks:
            t["status"] = "completed"
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ss"]["r"][0][5], [])

    def test_toast_when_session_or_agent_starts(self) -> None:
        state = state_with(WORKTIME)
        state["sessions"]["a"] = session("working", WORKTIME, name="Fix")
        state["toasts"] = [{"kind": "agent", "sid": "a", "name": "Explore", "at": WORKTIME - 2}]
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual(frame["to"][:2], ["Agent gestart", "Explore · Acme"])
        self.assertEqual(frame["s"], "overview")
        self.assertNotIn("to", screen.build_frame(state, CFG, WORKTIME + screen.TOAST_SECONDS))


class DeployTest(unittest.TestCase):
    def test_running_deploy_in_frame(self) -> None:
        state = state_with(WORKTIME)
        state["gitlab"]["deploys"] = [{"id": "deploy-7-30", "path": "agency/acme/magento2", "ref": "master", "pct": 62,
                                       "stage": "deploy", "job": "deploy:production", "url": "u", "started": 1}]
        frame = screen.build_frame(state, CFG, WORKTIME)
        self.assertEqual(frame["dp"], {"t": "Acme", "r": "master", "pct": 62, "st": "deploy",
                                       "j": "deploy:production", "id": "deploy-7-30"})
        state["gitlab"]["deploys"] = []
        self.assertNotIn("dp", screen.build_frame(state, CFG, WORKTIME))


class CalendarTest(unittest.TestCase):
    def with_meeting(self, minutes: float, meet: str = "https://meet.google.com/abc") -> dict:
        state = state_with(WORKTIME)
        start = WORKTIME + minutes * 60
        state["calendar"]["events"] = [{"id": "e1", "title": "Stand-up", "start": start, "end": start + 900,
                                        "meet": meet}]
        return state

    def test_middle_row_within_thirty_minutes(self) -> None:
        frame = screen.build_frame(self.with_meeting(14.5), CFG, WORKTIME)
        self.assertEqual(frame["s"], "overview")
        self.assertEqual(frame["ag"], {"t": "Stand-up", "w": "13:23–13:38", "in": "over 15 min", "m": 1, "id": "e1"})
        self.assertNotIn("ag", screen.build_frame(self.with_meeting(31), CFG, WORKTIME))
        dismissed = self.with_meeting(14.5)
        dismissed["acked"]["agenda-e1"] = WORKTIME  # tapped away on the overview
        self.assertNotIn("ag", screen.build_frame(dismissed, CFG, WORKTIME))

    def test_whole_screen_within_five_minutes(self) -> None:
        frame = screen.build_frame(self.with_meeting(3, meet=""), CFG, WORKTIME)
        self.assertEqual((frame["s"], frame["ack"]), ("alert", "meet-e1"))
        self.assertEqual((frame["ev"]["ti"], frame["ev"]["ft"][0]), ("Begint\nover 3 min", "Tik om te sluiten"))
        self.assertNotIn("bt", frame["ev"])
        self.assertEqual(frame["ev"]["cd"][0][1], "geen locatie")
        placed = self.with_meeting(3, meet="")
        placed["calendar"]["events"][0]["place"] = "Kantoor"
        self.assertEqual(screen.build_frame(placed, CFG, WORKTIME)["ev"]["cd"][0][1], "Kantoor")
        with_meet = screen.build_frame(self.with_meeting(3), CFG, WORKTIME)["ev"]
        self.assertEqual((with_meet["bt"], with_meet["ft"][0]), ("Open Meet", "Swipe om te sluiten"))

    def test_meeting_screen_goes_after_tap_or_two_minutes_past_start(self) -> None:
        state = self.with_meeting(-1.5)
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["ev"]["ti"], "Begint\nnu")
        state["acked"]["meet-e1"] = WORKTIME
        self.assertEqual(screen.build_frame(state, CFG, WORKTIME)["s"], "overview")
        self.assertEqual(screen.build_frame(self.with_meeting(-2), CFG, WORKTIME)["s"], "overview")


class WeatherTest(unittest.TestCase):
    def weather(self, slots: list) -> dict:
        state = state_with(WORKTIME)
        state["weather"] = {"temp": 6, "code": 61, "is_day": True, "rain": slots, "updated": WORKTIME, "min": 3,
                            "max": 8, "precip_pct": 20, "wind_bft": 3}
        return state

    def test_weather_tile_and_lunch_rain_until_window_ends(self) -> None:
        at = datetime(2026, 12, 8, 13, 15, tzinfo=TZ).timestamp()
        morning = datetime(2026, 12, 8, 10, 0, tzinfo=TZ).timestamp()
        state = self.weather([[at, 0.3], [at + 900, 0.0]])
        wx = screen.build_frame(state, CFG, morning)["wx"]
        self.assertEqual(wx, {"i": "rain", "t": "6°", "p": "20%", "w": "3 Bft", "r": "3° / 8°",
                              "d": "regen · 20% regen", "l": "Lunch: regen 13:00–13:15"})
        after = datetime(2026, 12, 8, 13, 31, tzinfo=TZ).timestamp()
        self.assertNotIn("l", screen.build_frame(state, CFG, after)["wx"])

    def test_dry_lunch_has_no_line(self) -> None:
        at = datetime(2026, 12, 8, 14, 0, tzinfo=TZ).timestamp()
        morning = datetime(2026, 12, 8, 10, 0, tzinfo=TZ).timestamp()
        self.assertNotIn("l", screen.build_frame(self.weather([[at, 2.0]]), CFG, morning)["wx"])

    def test_weather_detail(self) -> None:
        now = datetime(2026, 12, 8, 10, 5, tzinfo=TZ).timestamp()
        hour = datetime(2026, 12, 8, 10, 0, tzinfo=TZ).timestamp()
        slot = datetime(2026, 12, 8, 10, 15, tzinfo=TZ).timestamp()
        state = self.weather([[slot - 900, 1.0]] + [[slot + 900 * i, mm] for i, mm in enumerate([0, 0, 0.24, 0])])
        state["weather"].update(hours=[[hour + 3600 * i, 3, True, 5 + i, None if i == 2 else 10 * i] for i in range(9)],
                                sunrise=datetime(2026, 12, 8, 8, 31, tzinfo=TZ).timestamp(),
                                sunset=datetime(2026, 12, 8, 16, 29, tzinfo=TZ).timestamp())
        wd = screen.build_frame(state, CFG, now)["wd"]
        self.assertEqual(wd["h"][0], ["11:00", "cloudy", "6°", "10%"])
        self.assertEqual((len(wd["h"]), wd["h"][1][3]), (5, "–"))
        self.assertEqual(wd["q"], [0, 0, 2, 0])
        self.assertEqual((wd["n"], wd["s"]), ("Regen vanaf 10:30", "Zon 08:31–16:29"))

    def test_rain_note_and_sun_without_data(self) -> None:
        now = datetime(2026, 12, 8, 10, 5, tzinfo=TZ).timestamp()
        slot = datetime(2026, 12, 8, 10, 15, tzinfo=TZ).timestamp()
        wet_now = screen.build_frame(self.weather([[slot, 0.5], [slot + 900, 0.0]]), CFG, now)["wd"]
        self.assertEqual((wet_now["n"], wet_now["s"], wet_now["h"]), ("Het regent nu", "", []))
        dry = screen.build_frame(self.weather([[slot, 0.0]]), CFG, now)["wd"]
        self.assertEqual(dry["n"], "Droog")
        lunch = datetime(2026, 12, 8, 13, 15, tzinfo=TZ).timestamp()
        at_lunch = screen.build_frame(self.weather([[lunch, 0.3]]), CFG, now)["wd"]
        self.assertEqual(at_lunch["n"], "Lunch: regen 13:00–13:15")

    def test_icon_names(self) -> None:
        self.assertEqual(screen.weather_icon(0, False), "night-clear")
        self.assertEqual(screen.weather_icon(81, True), "day-rain")
        self.assertEqual(screen.weather_icon(53, True), "showers")


if __name__ == "__main__":
    unittest.main()
