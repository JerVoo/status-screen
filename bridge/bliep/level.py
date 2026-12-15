"""Bliep levels up with your work: XP for deploys, approved MRs, passed pipelines, breaks and finished Claude turns.

Every level costs 100 XP more than the one before. Levels unlock accessories and expressions; Bliep wears a different
accessory every day, and the newest one on the day it was unlocked.
"""

from __future__ import annotations

from datetime import datetime
from zoneinfo import ZoneInfo

XP = {"deploy_success": 50, "mr_approved": 30, "break": 10, "pipeline_success": 5, "claude_done": 1}
STEP = 100
# level -> (kind, name on the board, Dutch name); accessories also need design/accessories/<name>.svg
REWARDS = {
    2: ("acc", "cap", "pet"),
    3: ("acc", "shades", "zonnebril"),
    4: ("acc", "headphones", "koptelefoon"),
    5: ("acc", "antenna", "antenne"),
    6: ("acc", "scarf", "sjaal"),
    7: ("face", "wink", "knipoog"),
    8: ("acc", "crown", "kroon"),
    9: ("face", "smirk", "grijns"),
}
# GitLab keeps its success events: only those younger than this earn XP, and their keys are remembered this long.
SEEN_KEEP = 3 * 86400


def level_for(xp: int) -> tuple[int, int, int]:
    """(level, XP into that level, XP the level takes)."""
    level, need = 1, STEP
    while xp >= need:
        xp -= need
        level += 1
        need = STEP * level
    return level, xp, need


def current(state: dict) -> tuple[int, int, int]:
    """level_for of the stored XP."""
    return level_for((state.get("level") or {}).get("xp", 0))


def unlocked(level: int, kind: str) -> list[str]:
    return [name for at, (what, name, _) in sorted(REWARDS.items()) if what == kind and at <= level]


def _earning(state: dict, now: float) -> list[tuple[str, dict]]:
    """Recent GitLab successes with their XP key: an MR earns once, however many approvals it gets."""
    events = [e for e in state.get("gitlab", {}).get("events", []) if e.get("kind") in XP and now - e["at"] < SEEN_KEEP]
    return [(f"mr-{e.get('path')}!{e.get('iid')}" if e["kind"] == "mr_approved" else e["id"], e) for e in events]


def _record(state: dict, now: float) -> dict:
    record = state.get("level") or {}
    if not record:
        # First run: what GitLab already reported was earned before Bliep could count it.
        record = {"xp": 0, "seen": {key: now for key, _ in _earning(state, now)}, "up": {}}
        state["level"] = record
    return record


def award(state: dict, key: str | None, kind: str, now: float) -> bool:
    """Adds the XP of kind, once per key (None: always); True when that made Bliep level up. Caller holds the lock."""
    record = _record(state, now)
    if key in record["seen"]:
        return False
    record["seen"] = {k: at for k, at in record["seen"].items() if now - at < SEEN_KEEP}
    if key is not None:
        record["seen"][key] = now
    before = level_for(record["xp"])[0]
    record["xp"] += XP[kind]
    after = level_for(record["xp"])[0]
    if after > before:
        record["up"] = {"level": after, "at": now}
    return after > before


def from_gitlab(state: dict, now: float) -> bool:
    """XP for new deploys, approvals and passed pipelines; True when something was added. Caller holds the lock."""
    record = _record(state, now)
    fresh = [(key, e) for key, e in _earning(state, now) if key not in record["seen"]]
    for key, event in fresh:
        award(state, key, event["kind"], now)
    return bool(fresh)


def from_poll(state: dict, now: float, levelled: object) -> tuple[bool, object]:
    """from_gitlab once per GitLab poll (levelled: the poll that earned last): (XP added, this poll). Caller holds
    the lock."""
    poll = state["gitlab"]["last_poll"]
    return poll != levelled and from_gitlab(state, now), poll


def worn(state: dict, now: float, tz: ZoneInfo) -> str:
    """The accessory of the day: the newest on the day it was unlocked, else the next one each day."""
    record = state.get("level") or {}
    accessories = unlocked(current(state)[0], "acc")
    if not accessories:
        return ""
    today = datetime.fromtimestamp(now, tz).date()
    up = record.get("up") or {}
    new_accessory = REWARDS.get(up.get("level"), ("",))[0] == "acc"
    if new_accessory and datetime.fromtimestamp(up["at"], tz).date() == today:
        return accessories[-1]
    return accessories[today.toordinal() % len(accessories)]


def reward_text(level: int) -> str:
    reward = REWARDS.get(level)
    if not reward:
        return "nieuw level"
    return f"nieuw: {reward[2]}"
