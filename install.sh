#!/usr/bin/env bash
# Installs the Bliep bridge as a systemd user service, the companion app launcher and the Claude Code hooks.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UNIT_DIR="$HOME/.config/systemd/user"
APP_DIR="$HOME/.local/share/applications"

mkdir -p "$UNIT_DIR" "$APP_DIR"
sed "s|@ROOT@|$ROOT|g" "$ROOT/bridge/bliep-bridge.service" > "$UNIT_DIR/bliep-bridge.service"
sed "s|@ROOT@|$ROOT|g" "$ROOT/companion/bliep-companion.desktop" > "$APP_DIR/bliep-companion.desktop"
systemctl --user daemon-reload
systemctl --user enable --now bliep-bridge.service
echo "Bridge draait als user-service (systemctl --user status bliep-bridge)."
echo "Companion app staat in je app-menu als 'Bliep'."
"$ROOT/claude-hooks/install.sh"
