import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import claude  # noqa: E402
from bliep.store import Store  # noqa: E402


def event(name: str, **extra) -> dict:
    return {"hook_event_name": name, "session_id": "s1", "cwd": "/home/me/work/api-refactor", **extra}


class ClaudeEventTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def session(self) -> dict:
        return self.store.data["sessions"]["s1"]

    def tool(self, name: str, now: float, response: object = None, **given) -> None:
        claude.handle_event(self.store, event("PostToolUse", tool_name=name, tool_input=given, tool_response=response),
                            now=now)

    def test_todo_write_keeps_the_list(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit"), now=100)
        todos = [{"content": "Lezen", "status": "in_progress", "activeForm": "Leest"},
                 {"content": "Bouwen", "status": "pending", "activeForm": "Bouwt"}]
        self.tool("TodoWrite", 110, todos=todos)
        self.assertEqual(self.session()["tasks_since"], 110)
        todos[0]["status"] = "completed"
        self.tool("TodoWrite", 170, todos=todos)
        tasks = self.session()["tasks"]
        self.assertEqual([(t["text"], t["doing"], t["status"], t["done_at"]) for t in tasks],
                         [("Lezen", "Leest", "completed", 170), ("Bouwen", "Bouwt", "pending", None)])
        self.tool("TodoWrite", 200, todos=todos)
        self.assertEqual(self.session()["tasks"][0]["done_at"], 170)  # the same list again keeps the moment
        todos[0]["content"] = "Lezen " + "x" * 80  # cut short in the bridge: still the same task
        self.tool("TodoWrite", 210, todos=todos)
        self.tool("TodoWrite", 220, todos=todos)
        self.assertEqual(self.session()["tasks"][0]["done_at"], 210)

    def test_task_tools_build_the_list(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit"), now=100)
        self.tool("TaskCreate", 110, {"task": {"id": "a", "subject": "Lezen"}}, subject="Lezen", activeForm="Leest")
        self.tool("TaskCreate", 111, {"task": {"id": "b"}}, subject="Bouwen", description="x")
        self.tool("TaskCreate", 112, None, subject="Weg")  # no id in the response: one is made up
        self.tool("TaskUpdate", 120, taskId="a", status="in_progress")
        self.tool("TaskUpdate", 150, taskId="a", status="completed")
        self.tool("TaskUpdate", 151, taskId="1", status="deleted")
        tasks = self.session()["tasks"]
        self.assertEqual([(t["id"], t["status"], t["done_at"]) for t in tasks],
                         [("a", "completed", 150), ("b", "pending", None)])
        self.assertEqual(self.session()["tasks_since"], 110)
        self.tool("TaskUpdate", 160, taskId="b", status="completed")
        self.tool("TaskCreate", 300, {"task": {"id": "c"}}, subject="Nieuw")  # after a finished list: a new one
        self.assertEqual(([t["id"] for t in self.session()["tasks"]], self.session()["tasks_since"]), (["c"], 300))

    def test_lifecycle(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit"), now=100)
        self.assertEqual(self.session()["status"], "working")
        self.assertEqual(self.session()["project"], "api-refactor")
        claude.handle_event(self.store, event("Notification", notification_type="permission_prompt",
                                              message="Claude needs your permission to use Bash"), now=110)
        self.assertEqual(self.session()["status"], "waiting")
        self.assertEqual(self.session()["detail"], "wil een commando uitvoeren")
        claude.handle_event(self.store, event("PostToolUse", tool_name="Edit", tool_input={"file_path": "/a.py"}), now=120)
        self.assertEqual(self.session()["status"], "working")
        self.assertEqual(self.session()["files"], ["/a.py"])
        claude.handle_event(self.store, event("Stop"), now=130)
        self.assertEqual(self.session()["status"], "done")
        self.assertEqual(self.session()["since"], 130)
        self.assertEqual(self.session()["started"], 100)  # the start stays, whatever the status does
        claude.handle_event(self.store, event("SessionEnd"), now=140)
        self.assertNotIn("s1", self.store.data["sessions"])

    def test_project_dir_wins_over_cwd(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit", project_dir="/home/me/work/shop"), now=100)
        self.assertEqual(self.session()["project"], "shop")

    def test_magento2_folder_gets_client_name(self) -> None:
        self.assertEqual(claude.project_name("/home/me/workspace/acme/magento2"), "acme/magento2")
        self.assertEqual(claude.project_name("/home/me/workspace/werkdisplay/"), "werkdisplay")
        self.assertEqual(claude.project_name(""), "claude")

    def test_statusline_sets_session_name(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit"), now=100)
        claude.handle_usage(self.store, {"session_id": "s1", "session_name": "Fix checkout"})
        self.assertEqual(self.session()["name"], "Fix checkout")
        claude.handle_usage(self.store, {"session_id": "s1", "context_window": {
            "total_input_tokens": 83000, "total_output_tokens": 1200, "used_percentage": 42.4}})
        self.assertEqual(self.session()["context"], {"tokens": 84200, "pct": 42})
        claude.handle_usage(self.store, {"session_id": "unknown", "session_name": "Other"})
        self.assertNotIn("unknown", self.store.data["sessions"])

    def test_idle_prompt_does_not_turn_done_into_waiting(self) -> None:
        claude.handle_event(self.store, event("Stop"), now=100)
        claude.handle_event(self.store, event("Notification", notification_type="idle_prompt"), now=200)
        self.assertEqual(self.session()["status"], "done")

    def test_subagent_events_are_ignored(self) -> None:
        claude.handle_event(self.store, event("Stop", agent_id="x"), now=100)
        self.assertNotIn("s1", self.store.data["sessions"])

    def test_usage_keeps_last_known_window(self) -> None:
        claude.handle_usage(self.store, {"rate_limits": {"five_hour": {"used_percentage": 86.4, "resets_at": 5}}})
        claude.handle_usage(self.store, {"rate_limits": {"seven_day": {"used_percentage": 41, "resets_at": 9}}})
        usage = self.store.data["usage"]
        self.assertEqual(usage["five_hour"], {"pct": 86, "resets_at": 5})
        self.assertEqual(usage["seven_day"], {"pct": 41, "resets_at": 9})

    def test_question_is_kept_while_waiting(self) -> None:
        ask = {"questions": [{"question": "Welke database?"}, {"question": "En de branch?"}]}
        claude.handle_event(self.store, event("PreToolUse", tool_name="AskUserQuestion", tool_input=ask), now=1)
        self.assertEqual(self.store.data["sessions"]["s1"]["question"], "Welke database? (+1)")
        claude.handle_event(self.store, event("PostToolUse", tool_name="AskUserQuestion"), now=2)
        self.assertNotIn("question", self.store.data["sessions"]["s1"])
        permission = event("PermissionRequest", tool_name="Bash", tool_input={"command": "bin/magento c:f\nls"})
        claude.handle_event(self.store, permission, now=3)
        self.assertEqual(self.store.data["sessions"]["s1"]["question"], "$ bin/magento c:f")

    def test_question_texts(self) -> None:
        self.assertEqual(claude.question_for("Edit", {"file_path": "/a/b/Plugin.php"}), "bewerk Plugin.php")
        self.assertEqual(claude.question_for("WebFetch", {"url": "https://docs.hyva.io/x"}), "docs.hyva.io")
        self.assertEqual(claude.question_for("mcp__gitlab__get_issue", {}), "gitlab · get_issue")
        long = claude.question_for("AskUserQuestion", {"questions": [{"question": "x " * 200}]})
        self.assertEqual((len(long), long[-1]), (claude.QUESTION_MAX, "…"))

    def test_prune_removes_stale_sessions(self) -> None:
        claude.handle_event(self.store, event("UserPromptSubmit"), now=0)
        claude.prune(self.store, now=claude.STALE_SECONDS + 1)
        self.assertNotIn("s1", self.store.data["sessions"])

    def test_agents_stay_watched_while_a_background_agent_runs(self) -> None:
        late = claude.AGENTS_AFTER_DONE + 60
        session = {"transcript": "/t.jsonl", "status": "done", "since": 0,
                   "agents": [{"running": False}, {"running": True}]}
        self.assertTrue(claude._wants_agents(session, late))
        session["agents"][1]["running"] = False
        self.assertFalse(claude._wants_agents(session, late))

    def test_prune_removes_session_whose_claude_process_is_gone(self) -> None:
        claude.handle_event(self.store, event("Stop", claude_pid=4242), now=0)
        claude.prune(self.store, now=60, alive=lambda pid: pid == 4242)
        self.assertIn("s1", self.store.data["sessions"])
        claude.prune(self.store, now=60, alive=lambda _pid: False)
        self.assertNotIn("s1", self.store.data["sessions"])


class UsageFromSeveralSessionsTest(unittest.TestCase):
    """Every open session reports the use of its own last request: an idle one sends an old, lower number."""

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.store = Store(Path(tmp.name) / "state.json")

    def send(self, pct: float, resets_at: int) -> int:
        limits = {"five_hour": {"used_percentage": pct, "resets_at": resets_at}}
        claude.handle_usage(self.store, {"rate_limits": limits})
        return self.store.data["usage"]["five_hour"]["pct"]

    def test_a_lower_number_in_the_same_window_is_stale(self) -> None:
        self.send(4, 1000)
        self.assertEqual(self.send(0, 1000), 4)
        self.assertEqual(self.send(3, 1010), 4)  # rounded a little differently: still the same window
        self.assertEqual(self.send(5, 1000), 5)

    def test_a_new_window_counts_even_when_lower_and_an_old_one_not(self) -> None:
        self.send(80, 1000)
        self.assertEqual(self.send(2, 1000 + 5 * 3600), 2)
        self.assertEqual(self.send(80, 1000), 2)


if __name__ == "__main__":
    unittest.main()