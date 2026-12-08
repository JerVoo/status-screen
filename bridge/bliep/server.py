"""Local HTTP API on 127.0.0.1 for the Claude Code hooks and the companion app."""

from __future__ import annotations

import json
import logging
from collections.abc import Callable
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

log = logging.getLogger("bliep.http")

MAX_BODY = 1024 * 1024

Route = Callable[[dict], object]


def make_server(port: int, get_routes: dict[str, Route], post_routes: dict[str, Route]) -> ThreadingHTTPServer:
    class Handler(BaseHTTPRequestHandler):
        def _reply(self, code: int, body: object) -> None:
            data = json.dumps(body, ensure_ascii=False).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def _trusted(self) -> bool:
            """Blocks browsers: DNS rebinding (Host) and cross-origin simple POSTs (Content-Type)."""
            host = self.headers.get("Host", "")
            if host not in {f"127.0.0.1:{port}", f"localhost:{port}"}:
                self._reply(403, {"error": "verboden host"})
                return False
            return True

        def _dispatch(self, routes: dict[str, Route], payload: dict) -> None:
            route = routes.get(self.path.split("?", 1)[0])
            if route is None:
                self._reply(404, {"error": "onbekend pad"})
                return
            try:
                self._reply(200, route(payload) or {"ok": True})
            except (KeyError, TypeError, ValueError, AttributeError) as exc:
                log.warning("Fout bij %s: %s", self.path, exc)
                self._reply(400, {"error": str(exc)})
            except Exception:  # noqa: BLE001 - always answer, never drop the connection
                log.exception("Interne fout bij %s", self.path)
                self._reply(500, {"error": "interne fout"})

        def do_GET(self) -> None:  # noqa: N802 - name required by BaseHTTPRequestHandler
            if self._trusted():
                self._dispatch(get_routes, {})

        def do_POST(self) -> None:  # noqa: N802 - name required by BaseHTTPRequestHandler
            if not self._trusted():
                return
            if not self.headers.get("Content-Type", "").startswith("application/json"):
                self._reply(415, {"error": "verwacht application/json"})
                return
            length_header = self.headers.get("Content-Length") or "0"
            if not length_header.isdigit():
                self._reply(400, {"error": "ongeldige Content-Length"})
                return
            length = min(int(length_header), MAX_BODY)
            raw = self.rfile.read(length) if length else b"{}"
            try:
                payload = json.loads(raw or b"{}")
            except ValueError:
                self._reply(400, {"error": "geen geldige JSON"})
                return
            if not isinstance(payload, dict):
                self._reply(400, {"error": "verwacht een JSON-object"})
                return
            self._dispatch(post_routes, payload)

        def log_message(self, fmt: str, *args) -> None:
            log.debug(fmt, *args)

    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    server.daemon_threads = True
    return server
