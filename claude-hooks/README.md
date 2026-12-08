# Claude Code hooks

- `bliep-hook.sh`: forwards hook JSON to the bridge (async, 2 s timeout, never fails).
- `bliep-statusline.sh`: forwards `rate_limits` to the bridge in the background, then prints your original
  statusline (saved in `~/.config/bliep/statusline-original`) or a simple default.
- `install.sh`: copies the scripts to `~/.claude/bliep/` and merges hooks + statusline into `~/.claude/settings.json`.
  Existing hooks stay; shows a diff and asks first; keeps a timestamped backup. `install.sh --uninstall` reverts.

| Event | Status |
|---|---|
| `UserPromptSubmit` | working |
| `Notification` (permission/elicitation), `PermissionRequest`, `PreToolUse` AskUserQuestion | waiting |
| `PostToolUse` | working again (and counts edited files) |
| `Stop` | done |
| `SessionEnd` | session removed |
