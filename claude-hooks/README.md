# Claude Code hooks

- `bliep-hook.sh`: forwards hook JSON to the bridge (async, 2 s timeout, never fails).
  `bliep-hook.sh permission` is the `PermissionRequest` hook: it waits (up to 10 minutes) for a tap or swipe on the board
  and prints Claude Code's decision. The prompt in the terminal works at the same time; whichever answers first wins.
  No bridge, no answer, or a question (`AskUserQuestion`, `ExitPlanMode`): no output, the terminal decides.
- `bliep-statusline.sh`: forwards `rate_limits` to the bridge in the background, then prints your original
  statusline (saved in `~/.config/bliep/statusline-original`) or a simple default.
- `install.sh`: copies the scripts to `~/.claude/bliep/` and merges hooks + statusline into `~/.claude/settings.json`.
  Existing hooks stay; shows a diff and asks first; keeps a timestamped backup. `install.sh --uninstall` reverts.

The task list on the sessions screen comes from Claude's `TodoWrite`/`TaskCreate`/`TaskUpdate` calls (`PostToolUse`).
Newer models only keep such a list with `"env": {"CLAUDE_CODE_ENABLE_TODO_TOOLS": "1"}` in `~/.claude/settings.json`;
`install.sh` does not set it.

| Event | Status |
|---|---|
| `UserPromptSubmit` | working |
| `Notification` (permission/elicitation), `PermissionRequest`, `PreToolUse` AskUserQuestion | waiting (a permission prompt can be answered on the board) |
| `PostToolUse` | working again (and counts edited files) |
| `Stop` | done |
| `SessionEnd` | session removed |
