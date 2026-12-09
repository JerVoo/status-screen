import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import claude, permission, screen  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402
from bliep.store import Store  # noqa: E402


def request(tool: str = "Bash", sid: str = "s1") -> dict:
    return {"hook_event_name": "PermissionRequest", "session_id": sid, "cwd": "/ws/acme/magento2", "tool_name": tool,
            "tool_input": {"command": "rm -rf generated/code"}}


class PermissionTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")
        self.permissions = permission.Permissions(self.store, lambda: "00:00")
        self.result: dict | None = None

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def start(self, payload: dict, wait: float = 5, results: dict | None = None) -> threading.Thread:
        before = self.flag()

        def run() -> None:
            result = self.permissions.request(payload, wait)
            self.result = result
            if results is not None:
                results[payload["tool_input"]["command"]] = result

        thread = threading.Thread(target=run)
        thread.start()
        deadline = time.monotonic() + 2
        while self.flag() in (None, before) and time.monotonic() < deadline:
            time.sleep(0.01)
        return thread

    def flag(self, sid: str = "s1") -> str | None:
        return self.store.data["sessions"].get(sid, {}).get("permission")

    def key(self) -> str:
        return self.flag()

    def test_swipe_right_allows(self) -> None:
        thread = self.start(request())
        frame = screen.build_frame(self.store.snapshot(), DEFAULTS, time.time())
        self.assertEqual((frame["ev"]["pm"], len(frame["ev"]["cd"])), (self.key(), 1))
        self.assertTrue(self.permissions.answer(self.key(), True))
        thread.join(2)
        self.assertEqual(self.result, permission.decision(True))
        self.assertEqual(self.result["hookSpecificOutput"]["decision"], {"behavior": "allow"})
        session = self.store.data["sessions"]["s1"]
        self.assertEqual((session["status"], "permission" in session), ("working", False))

    def test_swipe_left_denies_with_a_reason(self) -> None:
        thread = self.start(request())
        self.permissions.answer(self.key(), False)
        thread.join(2)
        self.assertEqual(self.result["hookSpecificOutput"]["decision"]["behavior"], "deny")
        self.assertTrue(self.result["hookSpecificOutput"]["decision"]["message"])
        self.assertEqual(self.store.data["sessions"]["s1"]["status"], "working")  # Claude carries on after a refusal

    def test_answered_in_the_terminal_ends_the_wait(self) -> None:
        thread = self.start(request())
        key = self.key()
        claude.handle_event(self.store, {"hook_event_name": "PostToolUse", "session_id": "s1", "tool_name": "Bash",
                                         "cwd": "/ws/acme/magento2"})
        thread.join(3)
        self.assertFalse(thread.is_alive())
        self.assertEqual(self.result, {})
        self.assertIsNone(self.flag())  # no swipe hints on a later prompt of this session
        self.assertFalse(self.permissions.answer(key, True))  # a late swipe answers nothing

    def test_a_new_prompt_ends_the_older_wait(self) -> None:
        """Refused in the terminal (no tool run, session still waiting), then Claude asks again."""
        results: dict = {}
        first = self.start(request(), results=results)
        old = self.key()
        second_payload = request()
        second_payload["tool_input"] = {"command": "ls"}
        second = self.start(second_payload, results=results)
        first.join(2)
        self.assertEqual(results["rm -rf generated/code"], {})
        self.assertNotEqual(self.key(), old)
        self.assertFalse(self.permissions.answer(old, True))
        self.assertTrue(self.permissions.answer(self.key(), True))
        second.join(2)
        self.assertEqual(results["ls"], permission.decision(True))

    def test_only_the_asking_session_on_the_alert(self) -> None:
        claude.handle_event(self.store, {"hook_event_name": "Notification", "notification_type": "permission_prompt",
                                         "session_id": "s0", "cwd": "/ws/globex/magento2", "message": "x"}, now=1)
        thread = self.start(request())
        frame = screen.build_frame(self.store.snapshot(), DEFAULTS, time.time())
        self.assertEqual((len(frame["ev"]["cd"]), frame["ev"]["ago"], frame["ack"].count("|")), (1, "2 sessies", 0))
        self.permissions.answer(self.key(), True)
        thread.join(2)

    def test_no_answer_in_time(self) -> None:
        thread = self.start(request(), wait=0.2)
        thread.join(2)
        self.assertEqual(self.result, {})
        self.assertNotIn("permission", self.store.data["sessions"]["s1"])

    def test_questions_are_not_answered_on_the_board(self) -> None:
        self.assertEqual(self.permissions.request(request("AskUserQuestion"), 0.2), {})
        self.assertEqual(self.store.data["sessions"]["s1"]["status"], "waiting")  # still shown as waiting
        frame = screen.build_frame(self.store.snapshot(), DEFAULTS, time.time())
        self.assertNotIn("pm", frame["ev"])

    def test_leftover_flag_is_cleared_on_start(self) -> None:
        self.store.data["sessions"]["s1"] = {"status": "waiting", "since": 1, "permission": True, "files": []}
        permission.Permissions(self.store, lambda: "00:00")
        self.assertNotIn("permission", self.store.data["sessions"]["s1"])


if __name__ == "__main__":
    unittest.main()
