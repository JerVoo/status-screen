#!/usr/bin/env bash
# Installs the Bliep hooks and statusline wrapper into Claude Code.
# Existing hooks and statusline stay in place: the settings are merged, shown as a diff and only
# written after confirmation. Use --uninstall to remove the Bliep entries again.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET_DIR="$HOME/.claude/bliep"
SETTINGS="${CLAUDE_SETTINGS:-$HOME/.claude/settings.json}"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/bliep"
MODE="${1:-install}"

mkdir -p "$TARGET_DIR" "$CONFIG_DIR"
if [[ "$MODE" != "--uninstall" ]]; then
  install -m 755 "$HERE/bliep-hook.sh" "$HERE/bliep-statusline.sh" "$TARGET_DIR/"
fi
[[ -f "$SETTINGS" ]] || echo '{}' > "$SETTINGS"

NEW="$(mktemp)"
trap 'rm -f "$NEW"' EXIT

/usr/bin/python3 - "$SETTINGS" "$NEW" "$TARGET_DIR" "$CONFIG_DIR" "$MODE" <<'PY'
import json
import sys
from pathlib import Path

settings_path, out_path, target, config_dir, mode = sys.argv[1:6]
settings = json.loads(Path(settings_path).read_text() or "{}")
hook_cmd = f"{target}/bliep-hook.sh"
status_cmd = f"{target}/bliep-statusline.sh"
original_file = Path(config_dir) / "statusline-original"
handler = {"type": "command", "command": hook_cmd, "async": True, "timeout": 5}
# Waits for a swipe on the board; the terminal prompt works meanwhile. Just above the hook's own limit of 590 s.
permission = {"type": "command", "command": f"{hook_cmd} permission", "timeout": 600}
events = {
    "UserPromptSubmit": None,
    "PostToolUse": None,
    "Stop": None,
    "SessionEnd": None,
    "Notification": None,
    "PermissionRequest": None,
    "PreToolUse": "AskUserQuestion",
}
handlers = {"PermissionRequest": permission}


def is_ours(group: dict) -> bool:
    return any("bliep-hook.sh" in h.get("command", "") for h in group.get("hooks", []))


hooks = settings.setdefault("hooks", {})
for event, matcher in events.items():
    groups = [g for g in hooks.get(event, []) if not is_ours(g)]
    if mode != "--uninstall":
        group = {"hooks": [dict(handlers.get(event, handler))]}
        if matcher:
            group = {"matcher": matcher, **group}
        groups.append(group)
    if groups:
        hooks[event] = groups
        continue
    hooks.pop(event, None)
if not hooks:
    settings.pop("hooks")

status = settings.get("statusLine") or {}
ours = "bliep-statusline.sh" in status.get("command", "")
if mode == "--uninstall" and ours:
    original = original_file.read_text().strip() if original_file.exists() else ""
    if original:
        status["command"] = original
        settings["statusLine"] = status
    else:
        settings.pop("statusLine", None)
if mode != "--uninstall" and not ours:
    if status.get("command"):
        original_file.write_text(status["command"] + "\n")
    settings["statusLine"] = {**status, "type": "command", "command": status_cmd}

Path(out_path).write_text(json.dumps(settings, indent=2, ensure_ascii=False) + "\n")
PY

if diff -q "$SETTINGS" "$NEW" >/dev/null; then
  echo "Geen wijzigingen nodig in $SETTINGS."
  exit 0
fi
diff -u "$SETTINGS" "$NEW" || true
read -r -p "Deze wijzigingen toepassen op $SETTINGS? [j/N] " answer
if [[ "$answer" != "j" && "$answer" != "J" ]]; then
  echo "Niets gewijzigd."
  exit 1
fi
cp "$SETTINGS" "$SETTINGS.bak-$(date +%Y%m%d%H%M%S)"
cp "$NEW" "$SETTINGS"
echo "Klaar. Back-up staat naast $SETTINGS."
