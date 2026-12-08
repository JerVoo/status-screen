import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from bliep import links  # noqa: E402
from bliep.store import Store  # noqa: E402


class LinksTest(unittest.TestCase):
    def test_only_web_links_open(self) -> None:
        self.assertTrue(links.is_web("https://gitlab.com/a/b/-/merge_requests/1"))
        for url in ("file:///etc/passwd", "javascript:alert(1)", "", None, 5):
            self.assertFalse(links.is_web(url))
            self.assertFalse(links.open_web(url))

    def test_combined_ack_is_acked_once_every_part_is(self) -> None:
        store = Store()
        self.assertFalse(store.is_acked("a|b"))
        store.ack("a")
        self.assertFalse(store.is_acked("a|b"))
        store.ack("b")
        self.assertTrue(store.is_acked("a|b"))
        self.assertFalse(store.is_acked(""))


if __name__ == "__main__":
    unittest.main()
