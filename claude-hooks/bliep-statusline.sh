#!/usr/bin/env bash
# Claude Code statusline: forwards rate limits to the Bliep bridge in the background,
# then prints the user's original statusline (if any) or a simple default line.
input=$(cat)
( printf '%s' "$input" | curl -s -m 2 -X POST -H 'Content-Type: application/json' --data-binary @- \
    "http://127.0.0.1:${BLIEP_PORT:-8765}/claude/usage" >/dev/null 2>&1 & ) 2>/dev/null

original="${XDG_CONFIG_HOME:-$HOME/.config}/bliep/statusline-original"
if [[ -s "$original" ]]; then
  printf '%s' "$input" | bash -c "$(cat "$original")"
  exit 0
fi
model=$(printf '%s' "$input" | jq -r '.model.display_name // "Claude"' 2>/dev/null)
dir=$(printf '%s' "$input" | jq -r '.workspace.current_dir // .cwd // ""' 2>/dev/null)
printf '%s · %s' "$model" "${dir##*/}"
