"""Shared base of the background pollers: a thread that polls, waits and can be woken early, plus one HTTP GET."""

from __future__ import annotations

import http.client
import threading
import urllib.error
import urllib.request
from collections.abc import Callable

from .store import Store

# What a fetch and its parsing may raise; anything else is a bug and stops the thread loudly.
FETCH_ERRORS = (urllib.error.URLError, OSError, http.client.HTTPException, ValueError)


def http_get(url: str, headers: dict | None = None, timeout: float = 20) -> bytes:
    request = urllib.request.Request(url, headers={"User-Agent": "bliep-bridge", **(headers or {})})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return response.read()


class Poller:
    POLL_SECONDS = 60
    RETRY_SECONDS = 60

    def __init__(self, store: Store, get_config: Callable[[], dict]) -> None:
        self.store = store
        self.get_config = get_config
        self.wakeup = threading.Event()

    def run(self, stop: threading.Event) -> None:
        while not stop.is_set():
            ok = self.poll_once()
            self.wakeup.wait(self.POLL_SECONDS if ok else self.RETRY_SECONDS)
            self.wakeup.clear()

    def poll_once(self) -> bool:
        raise NotImplementedError

    def _failed(self, key: str, error: str, **extra: object) -> None:
        """Keeps the last good data under key and marks it failed; a new failure is saved and pushed."""
        with self.store.lock:
            before = self.store.data.get(key, {})
            self.store.data[key] = {**before, "ok": False, "error": error, **extra}
            changed = before.get("ok") is not False or before.get("error") != error
        if changed:
            self.store.changed(significant=False)
