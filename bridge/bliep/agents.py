"""Agents per Claude Code session, read from the session transcripts (JSONL).

The transcript format is not an official interface, so everything here is defensive: unknown or
broken lines are skipped and a missing file simply means "no data".
"""

from __future__ import annotations

import json
import logging
import re
from dataclasses import dataclass, field
from pathlib import Path

log = logging.getLogger("bliep.agents")

MAIN_AGENT = "hoofdagent"
FIRST_READ = 256 * 1024  # only the tail of a long transcript is needed for the latest model and usage
STALE_SECONDS = 10 * 60  # a subagent without a "finished" marker counts as stopped after this long
MODEL_ID = re.compile(r"claude-(?P<family>[a-z]+)-(?P<major>\d+)(?:-(?P<minor>\d{1,2}))?(?:-\d{8})?$")


def model_label(model: str) -> str:
    """'claude-opus-5-5' -> 'Opus 5.5'."""
    match = MODEL_ID.match(model or "")
    if not match:
        return (model or "").removeprefix("claude-")[:12]
    version = match["major"] + (f".{match['minor']}" if match["minor"] else "")
    return f"{match['family'].capitalize()} {version}"


def usage_tokens(usage: dict) -> int:
    """Context size of one assistant message: everything that went in plus what came out."""
    keys = ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens", "output_tokens")
    return sum(int(usage.get(k) or 0) for k in keys)


@dataclass
class _File:
    offset: int = 0
    model: str = ""
    tokens: int = 0


@dataclass
class Scanner:
    """Reads transcripts incrementally; keeps per-file offsets in memory only."""

    files: dict[str, _File] = field(default_factory=dict)

    def _read(self, path: Path) -> _File:
        state = self.files.setdefault(str(path), _File())
        try:
            size = path.stat().st_size
            if size < state.offset:
                state.offset = 0  # rewritten or truncated
            start = state.offset or max(0, size - FIRST_READ)
            with path.open("rb") as fh:
                fh.seek(start)
                chunk = fh.read(size - start)
        except OSError:
            return state
        end = chunk.rfind(b"\n") + 1
        lines = chunk[:end].split(b"\n")
        if start and not state.offset and lines:
            lines = lines[1:]  # first line of a tail read is likely cut off
        state.offset = start + end
        for line in lines:
            self._line(state, line)
        return state

    @staticmethod
    def _line(state: _File, line: bytes) -> None:
        if b'"assistant"' not in line:
            return
        try:
            entry = json.loads(line)
        except ValueError:
            return
        is_assistant = isinstance(entry, dict) and entry.get("type") == "assistant"
        message = entry.get("message") if is_assistant else None
        if not isinstance(message, dict):
            return
        if isinstance(message.get("model"), str) and message["model"].startswith("claude"):
            state.model = message["model"]
        if isinstance(message.get("usage"), dict):
            state.tokens = usage_tokens(message["usage"])

    def scan(self, transcript: str, main_running: bool, now: float) -> list[dict]:
        """Main agent first, then subagents in start order. Each: {id, name, model, tokens, running}."""
        if not transcript:
            return []
        path = Path(transcript)
        main = self._read(path)
        agents = [{"id": "main", "name": MAIN_AGENT, "model": model_label(main.model), "tokens": main.tokens,
                   "running": main_running}]
        folder = path.with_suffix("") / "subagents"
        try:
            files = sorted(folder.glob("agent-*.jsonl"), key=lambda p: p.stat().st_mtime_ns)
        except OSError:
            files = []
        for file in files:
            agents.append(self._subagent(file, now))
        return agents

    def _subagent(self, file: Path, now: float) -> dict:
        state = self._read(file)
        meta = _meta(file.with_suffix(".meta.json"))
        try:
            fresh = now - file.stat().st_mtime < STALE_SECONDS
        except OSError:
            fresh = False
        return {
            "id": file.stem.removeprefix("agent-"),
            # What it does, as the terminal shows it ("Review the fix"); else its type ("general-purpose")
            "name": str(meta.get("description") or meta.get("agentType") or "subagent"),
            "model": model_label(state.model or str(meta.get("model") or "")),
            "tokens": state.tokens,
            "running": fresh and not meta.get("finished", False),
        }

    def forget(self, transcript: str) -> None:
        prefix = str(Path(transcript).with_suffix(""))
        for key in [k for k in self.files if k == transcript or k.startswith(prefix + "/")]:
            del self.files[key]


def _meta(path: Path) -> dict:
    try:
        data = json.loads(path.read_text())
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}
