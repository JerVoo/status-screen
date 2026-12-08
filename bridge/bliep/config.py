"""Settings for the bridge: non-secret settings in config.json, the GitLab token in .env."""

from __future__ import annotations

import copy
import json
import os
from pathlib import Path

CONFIG_DIR = Path(os.environ.get("BLIEP_CONFIG_DIR", Path.home() / ".config" / "bliep"))
STATE_DIR = Path(os.environ.get("BLIEP_STATE_DIR", Path.home() / ".local" / "state" / "bliep"))
CONFIG_FILE = CONFIG_DIR / "config.json"
ENV_FILE = CONFIG_DIR / ".env"

DEFAULTS: dict = {
    "port": 8765,
    "gitlab": {
        "url": "https://gitlab.com",
        "username": "",
        "extra_projects": [],
        "poll_seconds": 45,
    },
    "device": {
        "address": "",
        "name": "",
        "brightness": 60,
    },
    "work": {
        "days": [0, 1, 2, 3, 4],
        "start": "08:30",
        "end": "17:30",
        "tz": "Europe/Amsterdam",
    },
    "clients": {
        "root": "~/workspace",
        "names": {},
    },
    "weather": {
        "enabled": True,
        "place": "Groningen",
        "lat": 53.2194,
        "lon": 6.5665,
        "lunch_start": "12:30",
        "lunch_end": "13:30",
    },
}


def _merge(base: dict, override: dict) -> dict:
    result = copy.deepcopy(base)
    for key, value in override.items():
        if isinstance(value, dict) and isinstance(result.get(key), dict):
            result[key] = _merge(result[key], value)
            continue
        result[key] = value
    return result


def read_env(path: Path = ENV_FILE) -> dict[str, str]:
    values: dict[str, str] = {}
    if not path.exists():
        return values
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip().strip('"').strip("'")
    return values


def load() -> dict:
    stored = {}
    if CONFIG_FILE.exists():
        try:
            stored = json.loads(CONFIG_FILE.read_text())
        except (OSError, ValueError):
            stored = {}
    cfg = _merge(DEFAULTS, stored)
    cfg["gitlab"]["token"] = os.environ.get("GITLAB_TOKEN") or read_env().get("GITLAB_TOKEN", "")
    return cfg


def save(cfg: dict, token: str | None = None) -> None:
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    public = copy.deepcopy(cfg)
    public.get("gitlab", {}).pop("token", None)
    tmp = CONFIG_FILE.with_suffix(".tmp")
    tmp.write_text(json.dumps(public, indent=2, ensure_ascii=False) + "\n")
    tmp.replace(CONFIG_FILE)
    if token is None:
        return
    fd = os.open(ENV_FILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as fh:
        fh.write(f"GITLAB_TOKEN={token}\n")
    os.chmod(ENV_FILE, 0o600)


def mtime() -> float:
    stamps = [p.stat().st_mtime for p in (CONFIG_FILE, ENV_FILE) if p.exists()]
    return max(stamps, default=0.0)


def posix_tz(name: str) -> str:
    """POSIX TZ string for the board, read from the footer of the system TZif file."""
    try:
        data = Path("/usr/share/zoneinfo", name).read_bytes()
    except OSError:
        return "CET-1CEST,M3.5.0,M10.5.0/3"
    footer = data.rstrip(b"\n").rsplit(b"\n", 1)[-1].decode(errors="ignore")
    return footer or "UTC0"
