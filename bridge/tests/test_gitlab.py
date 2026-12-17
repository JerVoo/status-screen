import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import gitlab  # noqa: E402
from bliep.store import Store  # noqa: E402

ME = {"id": 1, "username": "me"}


class FakeClient:
    def __init__(self) -> None:
        self.mrs = [{"project_id": 7, "iid": 482, "title": "Caching", "updated_at": "u1", "labels": [],
                     "description": "Closes #1234", "references": {"full": "agency/acme/magento2!482"},
                     "detailed_merge_status": "mergeable"}]
        self.approvals = {"approved_by": [], "approvals_left": 2, "approved": False}
        self.ticket_labels: list[str] = []
        self.issues = [{"project_id": 7, "iid": 1234, "title": "Prijzen ontbreken", "updated_at": "i1",
                        "references": {"full": "agency/acme/magento2#1234"}}]
        self.issue_notes = [{"id": 3, "system": False, "author": {"id": 2, "name": "Collega", "username": "col"}}]
        self.levels = {2: 30, 9: 20}
        self.pipelines: list[dict] = []
        self.jobs = [{"name": "unit-tests", "stage": "test"}]
        self.comments: list[dict] = []  # my comment events
        self.reviewed = [{"project_id": 9, "iid": 77, "title": "Voorraad", "updated_at": "r1", "description": "",
                          "references": {"full": "globex/magento2!77"}, "web_url": "https://x/77"}]
        self.discussions: list[dict] = []
        self.discussion_calls = 0
        self.gone: set[str] = set()  # paths that answer 404

    get_all = gitlab.Client.get_all

    def get(self, path: str, params=None):
        if path in self.gone:
            raise gitlab.GitLabError("HTTP 404", 404)
        if path == "/user":
            return ME
        if path == "/events":
            return self.comments
        if path == "/projects/9/merge_requests":
            return self.reviewed
        if path.endswith("/discussions"):
            self.discussion_calls += 1
            page = params["page"]
            return self.discussions[(page - 1) * gitlab.PAGE_SIZE:page * gitlab.PAGE_SIZE]
        if path == "/merge_requests":
            return self.mrs
        if path == "/issues":
            return self.issues
        if path.endswith("/approvals"):
            return self.approvals
        if path == "/projects/agency%2Facme%2Fmagento2/issues/1234":
            return {"labels": self.ticket_labels}
        if path.endswith("/notes"):
            return self.issue_notes
        if "/members/all/" in path:
            user = int(path.rsplit("/", 1)[1])
            if user not in self.levels:
                raise gitlab.GitLabError("HTTP 404", 404)
            return {"access_level": self.levels[user]}
        if path == "/projects/7":
            return {"path_with_namespace": "agency/acme/magento2"}
        if path.endswith("/pipelines"):
            status = (params or {}).get("status") if isinstance(params, dict) else None
            return [p for p in self.pipelines if status is None or p["status"] == status]
        if path.endswith("/jobs"):
            return self.jobs
        if "/pipelines/" in path:
            return next(p for p in self.pipelines if p["id"] == int(path.rsplit("/", 1)[1]))
        raise AssertionError(path)


class PollerTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")
        self.poller = gitlab.Poller(self.store, lambda: {"gitlab": {"url": "x", "token": "t", "extra_projects": []}})
        self.client = FakeClient()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def poll(self) -> list[dict]:
        self.poller._poll(self.client, {"url": "x", "token": "t", "extra_projects": []})
        return [e for e in self.store.data["gitlab"]["events"] if e["active"]]

    def test_first_poll_is_baseline(self) -> None:
        self.client.approvals = {"approved_by": [{}], "approvals_left": 1, "approved": False}
        self.assertEqual(self.poll(), [])
        self.assertEqual(self.store.data["gitlab"]["summary"]["my_open_mrs"], 1)
        self.assertEqual(self.store.data["gitlab"]["mrs"][0]["project"], "acme/magento2")
        self.assertEqual(self.store.data["gitlab"]["mrs"][0]["ticket"], 1234)

    def test_new_approval_creates_event(self) -> None:
        self.poll()
        self.client.approvals = {"approved_by": [{}, {}], "approvals_left": 0, "approved": True}
        events = self.poll()
        self.assertEqual(events[0]["kind"], "mr_approved")
        self.assertEqual(events[0]["approvals"], "2/2")
        self.assertEqual(events[0]["body"], "acme/magento2 · #1234 · !482\nCaching")
        self.assertTrue(events[0]["mergeable"])

    def test_approved_label_on_ticket_approves(self) -> None:
        self.poll()
        self.client.ticket_labels = ["Code review::approved"]
        events = self.poll()
        self.assertEqual([e["kind"] for e in events], ["mr_approved"])
        self.assertEqual(events[0]["approvals"], "")
        self.assertEqual(self.poll(), [e for e in events])

    def test_denied_label_stays_until_removed(self) -> None:
        self.poll()
        self.client.mrs[0]["labels"] = ["Code review::denied"]
        events = self.poll()
        self.assertEqual(events[0]["kind"], "mr_changes_requested")
        self.assertEqual(self.store.data["gitlab"]["mrs"][0]["status"], "denied")
        self.assertEqual(len(self.poll()), 1)
        self.client.mrs[0]["labels"] = []
        self.assertEqual(self.poll(), [])

    def test_client_comment_on_assigned_ticket(self) -> None:
        self.poll()
        self.client.issues[0]["updated_at"] = "i2"
        self.client.issue_notes = [
            {"id": 6, "system": False, "author": {"id": 9, "name": "Sanne", "username": "sanne"}},
            {"id": 5, "system": False, "author": {"id": 2, "name": "Collega", "username": "col"}},
            {"id": 4, "system": True, "author": {"id": 9, "name": "Sanne", "username": "sanne"}},
        ] + self.client.issue_notes
        events = self.poll()
        self.assertEqual(events[0]["kind"], "client_comment")
        self.assertEqual(events[0]["body"], "acme/magento2 · #1234 · Sanne\nPrijzen ontbreken")

    def test_client_comment_goes_after_a_day(self) -> None:
        self.poll()
        self.client.issues[0]["updated_at"] = "i2"
        self.client.issue_notes = [{"id": 6, "system": False, "author": {"id": 9, "name": "Sanne", "username": "sanne"}}]
        events = self.poll()
        self.assertEqual([e["kind"] for e in events], ["client_comment"])
        events[0]["at"] -= gitlab.CLIENT_COMMENT_SECONDS - 60
        self.assertEqual(len(self.poll()), 1)  # still there just before the day is over
        events[0]["at"] -= 120
        self.poll()
        self.assertEqual(self.store.data["gitlab"]["events"], [])  # off and dropped: it cannot come back

    def test_colleague_comment_is_ignored(self) -> None:
        self.poll()
        self.client.issues[0]["updated_at"] = "i2"
        self.client.issue_notes = [{"id": 5, "system": False, "author": {"id": 2, "name": "Collega", "username": "col"}}]
        self.assertEqual(self.poll(), [])

    def test_linked_ticket(self) -> None:
        self.assertEqual(gitlab.linked_ticket("Closes #12", "a/b"), ("a/b", 12))
        self.assertEqual(gitlab.linked_ticket("Relates to c/d#7 and #9", "a/b"), ("c/d", 7))
        self.assertEqual(gitlab.linked_ticket("Follow-up of !44", "a/b"), ("", 0))

    def test_failed_pipeline_clears_after_newer_success(self) -> None:
        self.poll()
        self.client.pipelines = [{"id": 10, "status": "failed", "ref": "feature/x", "updated_at": "2026-12-08T12:00:00Z"}]
        events = self.poll()
        self.assertEqual(events[0]["body"], "acme/magento2\nfeature/x · job unit-tests faalt in test")
        self.assertEqual(self.store.data["gitlab"]["summary"]["pipelines_failed"], 1)
        self.client.pipelines = [{"id": 11, "status": "success", "ref": "feature/x", "updated_at": "2026-12-08T12:10:00Z",
                                  "web_url": "https://gitlab.example/p/-/pipelines/11"}]
        active = self.poll()
        self.assertEqual([e["kind"] for e in active], ["pipeline_success"])  # the failure is resolved
        self.assertEqual(active[0]["url"], "https://gitlab.example/p/-/pipelines/11")
        self.assertEqual([p["status"] for p in self.store.data["gitlab"]["pipes"]], ["failed", "success"])
        self.assertEqual(self.store.data["gitlab"]["summary"]["pipelines_ok"], 1)


    def test_deploy_progress_and_alerts(self) -> None:
        self.poll()
        self.client.pipelines = [{"id": 20, "status": "running", "ref": "master", "created_at": "2026-12-08T12:00:00Z",
                                  "web_url": "https://gitlab.example/p/-/pipelines/20"}]
        self.client.jobs = [{"name": "build", "stage": "build", "status": "success"},
                            {"name": "deploy:production", "stage": "deploy", "status": "running"},
                            {"name": "smoke", "stage": "verify", "status": "created"},
                            {"name": "rollback", "stage": "deploy", "status": "manual"}]
        self.poll()
        deploy = self.store.data["gitlab"]["deploys"][0]
        self.assertEqual((deploy["pct"], deploy["stage"], deploy["job"], deploy["ref"]), (33, "deploy", "deploy:production", "master"))
        self.assertTrue(self.poller.deploying)
        self.client.pipelines = [{**self.client.pipelines[0], "status": "success", "updated_at": "2026-12-08T12:05:00Z"}]
        events = self.poll()
        self.assertEqual([e["kind"] for e in events], ["deploy_success"])
        self.assertEqual((self.store.data["gitlab"]["deploys"], self.poller.deploying), ([], True))  # one more round
        self.poll()
        self.assertFalse(self.poller.deploying)

    def test_running_pipelines_of_colleagues_with_progress(self) -> None:
        self.poll()
        self.client.pipelines = [{"id": 30, "status": "running", "ref": "develop", "created_at": "2026-12-08T12:00:00Z",
                                  "web_url": "https://gitlab.example/p/-/pipelines/30"}]
        self.client.jobs = [{"name": "build", "stage": "build", "status": "success",
                             "user": {"name": "Mark Jansen", "username": "mark"}},
                            {"name": "test", "stage": "test", "status": "running"}]
        self.poll()
        run = self.store.data["gitlab"]["running"][0]
        self.assertEqual((run["pct"], run["stage"], run["by"], run["mine"], run["ref"]), (50, "test", "Mark Jansen", False, "develop"))
        self.client.pipelines = []
        self.poll()
        self.assertEqual(self.store.data["gitlab"]["running"], [])

    def test_failed_deploy_is_its_own_kind(self) -> None:
        self.poll()
        self.client.pipelines = [{"id": 21, "status": "failed", "ref": "main", "updated_at": "2026-12-08T12:00:00Z"}]
        self.assertEqual([e["kind"] for e in self.poll()], ["deploy_failed"])
        self.assertEqual(self.store.data["gitlab"]["summary"]["pipelines_failed"], 1)

    def deploy(self, **fields) -> dict:
        return {"id": 30, "status": "running", "ref": "master", "created_at": "2026-12-08T12:00:00Z",
                "web_url": "https://gitlab.example/p/-/pipelines/30", **fields}

    def test_which_pipelines_count_as_running_deploy(self) -> None:
        now = gitlab.parse_time("2026-12-08T12:30:00Z")
        self.assertTrue(gitlab.deploy_active(self.deploy(status="waiting_for_resource"), now))
        self.assertTrue(gitlab.deploy_active(self.deploy(status="manual"), now))
        self.assertFalse(gitlab.deploy_active(self.deploy(status="manual"), now + gitlab.MANUAL_FOR))
        self.assertFalse(gitlab.deploy_active(self.deploy(status="success"), now))
        self.assertFalse(gitlab.is_deploy(self.deploy(source="schedule")))
        self.assertFalse(gitlab.is_deploy(self.deploy(ref="feature/x")))
        self.assertEqual(gitlab.kind_for(self.deploy(source="schedule"), "failed"), "pipeline_failed")

    def test_current_job_prefers_running_then_pending(self) -> None:
        jobs = [{"name": "later", "stage": "verify", "status": "created"},
                {"name": "queued", "stage": "deploy", "status": "pending"}]
        self.assertEqual(gitlab.deploy_progress(jobs), (0, "deploy", "queued"))

    def test_quick_refresh_updates_progress_and_ends_with_full_poll(self) -> None:
        self.poll()
        self.client.pipelines = [self.deploy()]
        self.client.jobs = [{"name": "build", "stage": "build", "status": "running"}]
        self.poll()
        self.client.jobs = [{"name": "build", "stage": "build", "status": "success"},
                            {"name": "deploy", "stage": "deploy", "status": "running"}]
        self.poller._refresh_deploys(self.client)
        self.assertEqual(self.store.data["gitlab"]["deploys"][0]["pct"], 50)
        self.client.pipelines = [self.deploy(status="success", updated_at="2026-12-08T12:10:00Z")]
        self.poller.get_config = lambda: {"gitlab": {"url": "x", "token": "t", "extra_projects": []}}
        with unittest.mock.patch.object(gitlab, "Client", return_value=self.client):
            self.poller._refresh_deploys(self.client)
        self.assertEqual(self.store.data["gitlab"]["deploys"], [])
        self.assertIn("deploy_success", [e["kind"] for e in self.store.data["gitlab"]["events"]])

    def test_failed_deploy_clears_after_newer_successful_deploy(self) -> None:
        self.poll()
        self.client.pipelines = [{"id": 40, "status": "failed", "ref": "master", "updated_at": "2026-12-08T12:00:00Z"}]
        self.assertEqual([e["kind"] for e in self.poll()], ["deploy_failed"])
        self.client.pipelines = [{"id": 41, "status": "success", "ref": "master", "updated_at": "2026-12-08T12:10:00Z"}]
        self.assertEqual([e["kind"] for e in self.poll()], ["deploy_success"])

    def test_gitlab_error_clears_running_deploy(self) -> None:
        self.poll()
        self.client.pipelines = [self.deploy()]
        self.poll()
        self.poller._set_status(configured=True, ok=False, error="HTTP 502")
        self.assertEqual((self.store.data["gitlab"]["deploys"], self.poller.deploying), ([], False))


def thread(author: str, resolved_by: str = "", at: str = "") -> dict:
    note = {"author": {"username": author}, "resolvable": True, "resolved": bool(resolved_by)}
    if resolved_by:
        note.update(resolved_by={"username": resolved_by, "name": resolved_by.title()}, resolved_at=at)
    return {"notes": [note]}


class ThreadsTest(unittest.TestCase):
    """Alerts when the threads I opened in someone else's MR are all resolved."""

    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.store = Store(Path(self.tmp.name) / "state.json")
        self.poller = gitlab.Poller(self.store, lambda: {"gitlab": {"url": "x", "token": "t", "extra_projects": []}})
        self.client = FakeClient()
        self.client.mrs, self.client.issues = [], []
        self.client.comments = [{"project_id": 9, "note": {"noteable_type": "MergeRequest", "noteable_iid": 77}},
                                {"project_id": 9, "note": {"noteable_type": "Issue", "noteable_iid": 5}}]
        plain_comment = {"notes": [{"author": {"username": "me"}}]}
        self.client.discussions = [thread("me"), thread("me"), thread("col"), plain_comment]

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def poll(self) -> list[dict]:
        self.poller._poll(self.client, {"url": "x", "token": "t", "extra_projects": []})
        return [e for e in self.store.data["gitlab"]["events"] if e["active"]]

    def resolve(self, last_by: str, at: str = "2026-12-10T11:00") -> None:
        self.client.discussions[:2] = [thread("me", "jeroen", "2026-12-10T10:00"), thread("me", last_by, at)]

    def test_senor_code_resolving_my_threads(self) -> None:
        self.assertEqual(self.poll(), [])
        self.assertEqual(self.store.data["gitlab"]["seen"]["threads"]["9-77"]["open"], 2)
        self.resolve("senorcode")
        events = self.poll()
        self.assertEqual([e["kind"] for e in events], ["senor_resolved"])
        self.assertEqual((events[0]["threads"], events[0]["by"], events[0]["iid"]), (2, "Senorcode", 77))
        self.assertEqual(len(self.poll()), 1)  # stays until tapped
        self.client.discussions.append(thread("me"))
        self.assertEqual(self.poll(), [])  # a new open thread of mine: the alert goes
        self.client.discussions[-1] = thread("me", "senorcode", "2026-12-10T12:00")
        self.assertEqual(len(self.poll()), 1)  # resolved again: a new alert

    def test_someone_else_resolving_my_threads(self) -> None:
        self.poll()
        self.resolve("col")
        self.assertEqual([e["kind"] for e in self.poll()], ["threads_resolved"])

    def test_resolving_them_myself_is_no_news(self) -> None:
        self.poll()
        self.resolve("me")
        self.assertEqual(self.poll(), [])

    def test_unchanged_mr_without_open_threads_or_alert_is_not_fetched_again(self) -> None:
        self.poll()
        self.resolve("me")
        self.poll()
        calls = self.client.discussion_calls
        self.poll()
        self.assertEqual(self.client.discussion_calls, calls)

    def test_merged_mr_is_no_longer_watched(self) -> None:
        self.poll()
        self.client.comments, self.client.reviewed = [], []
        self.poll()
        self.assertEqual(self.store.data["gitlab"]["seen"]["threads"], {})

    def test_my_threads_beyond_the_first_page_count(self) -> None:
        self.client.discussions = [thread("col") for _ in range(gitlab.PAGE_SIZE)] + [thread("me"), thread("me")]
        self.poll()
        self.client.discussions[-2] = thread("me", "senorcode", "2026-12-10T11:00")
        self.assertEqual(self.poll(), [])  # the other one on page 2 is still open
        self.assertEqual(self.store.data["gitlab"]["seen"]["threads"]["9-77"]["open"], 1)

    def test_project_out_of_reach_is_dropped_without_stopping_the_poll(self) -> None:
        self.poll()
        self.client.gone.add("/projects/9/merge_requests")
        self.poll()
        self.assertEqual(self.store.data["gitlab"]["seen"]["threads"], {})
        self.assertTrue(self.store.data["gitlab"]["ok"])


if __name__ == "__main__":
    unittest.main()
