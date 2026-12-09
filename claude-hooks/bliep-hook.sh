#!/usr/bin/env bash
# Forwards a Claude Code hook event (JSON on stdin) to the Bliep bridge. Never fails.
# Adds the project directory, because cwd follows `cd` inside the session, and the pid of the Claude Code
# process, so the bridge can drop a session whose terminal was closed without a SessionEnd event.
#
# With "permission" (the PermissionRequest hook) it waits for an answer on the board and prints Claude Code's
# decision; the prompt in the terminal works at the same time. No bridge or no answer: no output, nothing changes.
pid=$PPID
while [[ "$pid" -gt 1 && "$(cat "/proc/$pid/comm" 2>/dev/null)" != "claude" ]]; do
  pid=$(awk '/^PPid:/ {print $2}' "/proc/$pid/status" 2>/dev/null)
  pid=${pid:-1}
done
[[ "$pid" -gt 1 ]] || pid=0
event() {
  jq -c --arg project_dir "${CLAUDE_PROJECT_DIR:-}" --argjson claude_pid "$pid" \
    '. + {project_dir: $project_dir, claude_pid: $claude_pid}' 2>/dev/null
}
bridge="http://127.0.0.1:${BLIEP_PORT:-8765}"
if [[ "${1:-}" == "permission" ]]; then
  event | curl -s -m 590 -X POST -H 'Content-Type: application/json' --data-binary @- "$bridge/claude/permission" \
    2>/dev/null | jq -c 'select(.hookSpecificOutput)' 2>/dev/null || true
  exit 0
fi
event | curl -s -m 2 -X POST -H 'Content-Type: application/json' --data-binary @- "$bridge/claude/event" \
  >/dev/null 2>&1 || true
exit 0
