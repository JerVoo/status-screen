#!/usr/bin/env bash
# Installs the Bliep bridge as a systemd user service, the companion app (launcher, icon, tray at login) and the
# Claude Code hooks.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UNIT_DIR="$HOME/.config/systemd/user"
APP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/scalable/apps"
AUTOSTART_DIR="$HOME/.config/autostart"

mkdir -p "$UNIT_DIR" "$APP_DIR" "$ICON_DIR" "$AUTOSTART_DIR"
sed "s|@ROOT@|$ROOT|g" "$ROOT/bridge/bliep-bridge.service" > "$UNIT_DIR/bliep-bridge.service"
sed "s|@ROOT@|$ROOT|g" "$ROOT/companion/bliep-companion.desktop" > "$APP_DIR/bliep-companion.desktop"
sed "s|@ROOT@|$ROOT|g" "$ROOT/companion/bliep-companion-autostart.desktop" > "$AUTOSTART_DIR/bliep-companion.desktop"
cp "$ROOT/companion/icons/nl.elgentos.Bliep.svg" "$ICON_DIR/"
systemctl --user daemon-reload
systemctl --user enable --now bliep-bridge.service
echo "Bridge draait als user-service (systemctl --user status bliep-bridge)."
echo "Companion app staat in je app-menu als 'Bliep' en start bij het inloggen in de tray."
"$ROOT/claude-hooks/install.sh"
