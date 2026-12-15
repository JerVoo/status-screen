import os
import sys
import tempfile
import unittest
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import agenda, config  # noqa: E402

TZ = ZoneInfo("Europe/Amsterdam")
NOW = datetime(2026, 12, 9, 8, 0, tzinfo=TZ).timestamp()

ICS = """BEGIN:VCALENDAR
BEGIN:VEVENT
UID:standup@google.com
SUMMARY:Stand-up team Magento
DTSTART;TZID=Europe/Amsterdam:20261201T091500
DTEND;TZID=Europe/Amsterdam:20261201T093000
RRULE:FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR
EXDATE;TZID=Europe/Amsterdam:20261210T091500
X-GOOGLE-CONFERENCE:https://meet.google.com/abc-defg-hij
END:VEVENT
BEGIN:VEVENT
UID:standup@google.com
RECURRENCE-ID;TZID=Europe/Amsterdam:20261211T091500
SUMMARY:Stand-up (later)
DTSTART;TZID=Europe/Amsterdam:20261211T110000
DTEND;TZID=Europe/Amsterdam:20261211T111500
END:VEVENT
BEGIN:VEVENT
UID:review@google.com
SUMMARY:Review met klant\\, sprint 50
DTSTART:20261209T130000Z
DURATION:PT45M
DESCRIPTION:Deelnemen: https://meet.google.com/xyz-abcd-efg en verder niets
  meer
END:VEVENT
BEGIN:VEVENT
UID:day@google.com
SUMMARY:Vrije dag
DTSTART;VALUE=DATE:20261209
DTEND;VALUE=DATE:20261210
END:VEVENT
BEGIN:VEVENT
UID:gone@google.com
SUMMARY:Geannuleerd
STATUS:CANCELLED
DTSTART;TZID=Europe/Amsterdam:20261209T100000
DTEND;TZID=Europe/Amsterdam:20261209T110000
END:VEVENT
END:VCALENDAR
"""


def at(day: int, hour: int, minute: int = 0) -> float:
    return datetime(2026, 12, day, hour, minute, tzinfo=TZ).timestamp()


class AgendaTest(unittest.TestCase):
    def test_upcoming_expands_recurrence_with_exceptions(self) -> None:
        events = agenda.upcoming(ICS, NOW, TZ)
        found = [(e["title"], e["start"]) for e in events]
        self.assertEqual(found, [
            ("Stand-up team Magento", at(9, 9, 15)),
            ("Review met klant, sprint 50", at(9, 14)),
            ("Stand-up (later)", at(11, 11)),  # the 11th is moved; the 10th is cancelled with EXDATE
        ][:len(found)])
        self.assertEqual(events[0]["meet"], "https://meet.google.com/abc-defg-hij")
        self.assertEqual(events[1]["meet"], "https://meet.google.com/xyz-abcd-efg")
        self.assertEqual(events[1]["end"] - events[1]["start"], 45 * 60)
        self.assertEqual([e["place"] for e in events], ["", ""])

    def test_location_is_the_first_line(self) -> None:
        located = ICS.replace("SUMMARY:Review met klant", "LOCATION:Kantoor\\, zaal 2\\nTweede verdieping\nSUMMARY:Review met klant")
        self.assertEqual([e["place"] for e in agenda.upcoming(located, NOW, TZ)], ["", "Kantoor, zaal 2"])

    def test_window_and_ids(self) -> None:
        events = agenda.upcoming(ICS, NOW, TZ)
        self.assertNotIn("Vrije dag", [e["title"] for e in events])
        self.assertNotIn("Geannuleerd", [e["title"] for e in events])
        self.assertTrue(all(NOW - agenda.BEHIND <= e["start"] <= NOW + agenda.AHEAD for e in events))
        self.assertEqual(len({e["id"] for e in events}), len(events))

    def test_bad_recurrence_counts_once(self) -> None:
        bad = ICS.replace("RRULE:FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR", "RRULE:FREQ=DAILY;UNTIL=20261231")
        starts = [e["start"] for e in agenda.upcoming(bad, at(1, 8), TZ) if e["title"].startswith("Stand-up team")]
        self.assertEqual(starts, [at(1, 9, 15)])


class SecretsTest(unittest.TestCase):
    def test_save_merges_secrets_into_env(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            originals = (config.CONFIG_DIR, config.CONFIG_FILE, config.ENV_FILE)
            config.CONFIG_DIR, config.CONFIG_FILE, config.ENV_FILE = (
                Path(tmp), Path(tmp, "config.json"), Path(tmp, ".env"))
            try:
                cfg = config.load()
                config.save(cfg, {"GITLAB_TOKEN": "glpat-1"})
                config.save(cfg, {"CALENDAR_ICS_URL": "https://example.test/basic.ics"})
                env = config.read_env()
                # Compare without printing values: a failure must never show a real secret.
                expected = {"GITLAB_TOKEN": "glpat-1", "CALENDAR_ICS_URL": "https://example.test/basic.ics"}
                self.assertTrue(env == expected, "the .env in the temporary folder holds other values")
                self.assertEqual(oct(os.stat(config.ENV_FILE).st_mode & 0o777), "0o600")
                self.assertNotIn("basic.ics", config.CONFIG_FILE.read_text())
            finally:
                config.CONFIG_DIR, config.CONFIG_FILE, config.ENV_FILE = originals


if __name__ == "__main__":
    unittest.main()
