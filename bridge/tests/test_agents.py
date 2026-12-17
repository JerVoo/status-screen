import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import agents, claude, clients, weather  # noqa: E402
from bliep.store import Store  # noqa: E402

CFG = {"clients": {"root": "/ws", "names": {"acme": "Acme B.V."}}}


def assistant(model: str, tokens: int) -> str:
    usage = {"input_tokens": 1, "cache_read_input_tokens": tokens - 2, "output_tokens": 1}
    return json.dumps({"type": "assistant", "message": {"model": model, "usage": usage}}) + "\n"


class ClientsTest(unittest.TestCase):
    def test_folder_names(self) -> None:
        self.assertEqual(clients.from_folder("/ws/acme/magento2", CFG), "Acme B.V.")
        self.assertEqual(clients.from_folder("/ws/globex/api/src", CFG), "Globex")
        self.assertEqual(clients.from_folder("/ws/werkdisplay", CFG), "Werkdisplay")
        self.assertEqual(clients.from_folder("/elders/initech/magento2", CFG), "Initech")

    def test_gitlab_paths_and_labels(self) -> None:
        self.assertEqual(clients.from_project_path("agency/acme/zoekdienst", CFG), "Acme B.V.")
        self.assertEqual(clients.from_project_path("globex", CFG), "Globex")
        self.assertEqual(clients.from_project_path("", CFG), "")
        self.assertEqual(clients.label("Acme", "acme/magento2"), "Acme")
        self.assertEqual(clients.label("Acme", "acme/zoekdienst"), "Acme · zoekdienst")


class ScannerTest(unittest.TestCase):
    def test_reads_main_and_subagents_incrementally(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            main = Path(tmp, "sess.jsonl")
            main.write_text(assistant("claude-opus-5-5", 1000) + "not json\n" + '["assistant"]\n')
            subs = Path(tmp, "sess", "subagents")
            subs.mkdir(parents=True)
            Path(subs, "agent-a1.jsonl").write_text(assistant("claude-haiku-5-5", 500))
            Path(subs, "agent-a1.meta.json").write_text(json.dumps({"agentType": "Explore", "finished": True}))
            scanner = agents.Scanner()
            found = scanner.scan(str(main), True, now=0)
            self.assertEqual(found[0], {"id": "main", "name": "hoofdagent", "model": "Opus 5.5", "tokens": 1000,
                                        "running": True})
            self.assertEqual((found[1]["name"], found[1]["model"], found[1]["running"]), ("Explore", "Haiku 5.5", False))
            with main.open("a") as fh:
                fh.write(assistant("claude-sonnet-5-5", 3000))
            self.assertEqual(scanner.scan(str(main), True, now=0)[0]["tokens"], 3000)

    def test_subagent_shows_what_it_does(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            main = Path(tmp, "sess.jsonl")
            main.write_text(assistant("claude-opus-5-5", 1000))
            subs = Path(tmp, "sess", "subagents")
            subs.mkdir(parents=True)
            Path(subs, "agent-a1.jsonl").write_text(assistant("claude-opus-5-5", 500))
            Path(subs, "agent-a1.meta.json").write_text(
                json.dumps({"agentType": "general-purpose", "description": "Review the fix"}))
            self.assertEqual(agents.Scanner().scan(str(main), True, now=0)[1]["name"], "Review the fix")

    def test_missing_transcript_is_no_data(self) -> None:
        found = agents.Scanner().scan("/nope/x.jsonl", False, now=0)
        self.assertEqual((found[0]["model"], found[0]["tokens"]), ("", 0))

    def test_model_labels(self) -> None:
        self.assertEqual(agents.model_label("claude-sonnet-4-5-20250929"), "Sonnet 4.5")
        self.assertEqual(agents.model_label("claude-opus-4-20250514"), "Opus 4")


class ToastTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name, "state.json"))

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_session_start_and_new_agent_give_a_toast(self) -> None:
        main = Path(self.tmp.name, "s.jsonl")
        main.write_text(assistant("claude-opus-5-5", 10))
        claude.handle_event(self.store, {"hook_event_name": "UserPromptSubmit", "session_id": "s", "cwd": "/ws/a/b",
                                         "transcript_path": str(main)}, now=100)
        self.assertEqual(self.store.data["toasts"][-1]["kind"], "session")
        scanner = agents.Scanner()
        claude.refresh_agents(self.store, scanner, now=101)
        self.assertEqual(len(self.store.data["toasts"]), 1)  # first scan only sets the baseline
        subs = Path(self.tmp.name, "s", "subagents")
        subs.mkdir(parents=True)
        Path(subs, "agent-x.jsonl").write_text(assistant("claude-haiku-5-5", 5))
        Path(subs, "agent-x.meta.json").write_text(json.dumps({"agentType": "Explore"}))
        claude.refresh_agents(self.store, scanner, now=Path(subs, "agent-x.jsonl").stat().st_mtime + 1)
        self.assertEqual(self.store.data["toasts"][-1]["name"], "Explore")


class WeatherParseTest(unittest.TestCase):
    def test_scale(self) -> None:
        self.assertEqual([weather.beaufort(v) for v in (0, 15, 50, 130)], [0, 3, 7, 12])

    def test_missing_and_empty_values(self) -> None:
        data = {"current": {"temperature_2m": 6.4, "weather_code": 3},
                "daily": {"temperature_2m_min": [None], "sunrise": []},
                "hourly": {"time": [3600, 7200], "weather_code": [3, None], "is_day": [1, 1],
                           "temperature_2m": [6.0, 7.0], "precipitation_probability": [None, 20]}}
        parsed = weather.parse(data, 100)
        self.assertEqual((parsed["temp"], parsed["min"], parsed["max"], parsed["precip_pct"]), (6, None, None, None))
        self.assertEqual((parsed["wind_bft"], parsed["rain"], parsed["sunrise"]), (0, [], None))
        self.assertEqual(parsed["hours"], [[3600, 3, True, 6, None]])  # the hour without a weather code is skipped

    def test_without_current_weather_is_an_error(self) -> None:
        with self.assertRaises(KeyError):
            weather.parse({"daily": {}}, 100)


if __name__ == "__main__":
    unittest.main()
