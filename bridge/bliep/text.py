"""Text helpers shared by the state modules and the screen."""

from __future__ import annotations


def shorten(text: str, limit: int) -> str:
    """Cuts text to a fixed number of characters so it fits on one line of the board."""
    text = " ".join(str(text).split())
    return text if len(text) <= limit else text[:limit - 1].rstrip() + "…"
