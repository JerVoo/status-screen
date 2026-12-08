"""Opens GitLab pages in the default browser: web links only, never other URI schemes."""

from __future__ import annotations

import logging

from gi.repository import Gio, GLib

log = logging.getLogger("bliep.links")


def is_web(url: object) -> bool:
    return isinstance(url, str) and url.startswith(("https://", "http://"))


def open_web(url: object) -> bool:
    if not is_web(url):
        return False
    try:
        Gio.AppInfo.launch_default_for_uri(url, None)
    except GLib.Error as exc:
        log.warning("Kon %s niet openen: %s", url, exc.message)
        return False
    return True
