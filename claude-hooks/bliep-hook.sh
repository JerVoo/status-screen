#!/usr/bin/env bash
# Forwards a Claude Code hook event (JSON on stdin) to the Bliep bridge. Never fails.
# Adds the project directory, because cwd follows `cd` inside the session, and the pid of the Claude Code
# process, so the bridge can drop a session whose terminal was closed without a SessionEnd event.
#
# With "permission" (the PermissionRequest hook) it waits for an answer on the board and prints Claude Code's
# decision; the prompt in the terminal works at the same time. No bridge or no answer: no output, nothing changes.
# Bash builtins only for the walk up: it runs on every tool call.
pid=$PPID
while [[ "$pid" -gt 1 ]]; do
  comm=""
  read -r comm 2>/dev/null </proc/$pid/comm
  [[ "$comm" == "claude" ]] && break
  ppid=1
  while read -r key value; do
    [[ "$key" == "PPid:" ]] && { ppid=$value; break; }
  done 2>/dev/null </proc/$pid/status
  pid=$ppid
done
[[ "$pid" -gt 1 ]] || pid=0
# tool_response (a tool's whole output) is never used and can pass the bridge's 1 MiB limit: left out.
event() {
  jq -c --arg project_dir "${CLAUDE_PROJECT_DIR:-}" --argjson claude_pid "$pid" \
    'del(.tool_response) + {project_dir: $project_dir, claude_pid: $claude_pid}' 2>/dev/null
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
