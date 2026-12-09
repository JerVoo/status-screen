# Bliep work display

A Waveshare ESP32-C6-Touch-AMOLED-2.16 on the desk that shows Claude Code sessions and their agents, Claude usage
(with a card when a limit passes 80 %), GitLab events about your own work (MR approved/denied, pipeline failed or
passed, client comments on your tickets; tap to open them on the computer), your open MRs and today's pipelines,
the weather with an hourly forecast and a lunch-time rain warning, and battery state, with a face (Bliep) that
reacts to it.

```
Claude Code ── hooks + statusline ──► bridge (Python, localhost:8765) ──BLE──► board (ESP-IDF + LVGL 9)
GitLab API  ◄── polling every 45 s ──┘                                ◄──BLE── taps, swipes, battery
```

| Folder | What |
|---|---|
| `bridge/` | Local service: combines everything into one display-ready frame and sends it over Bluetooth LE |
| `companion/` | GTK app: GitLab settings, work hours, choose/pair the board, status and demo screens |
| `claude-hooks/` | Hook and statusline scripts plus an installer that merges them into `~/.claude/settings.json` |
| `firmware/` | Board firmware (ESP-IDF 5.5, LVGL 9) |
| `tools/` | Asset generators for fonts and faces |
| `design/` | Visual design (source of truth for screens and faces) |

## Quick start

1. Flash the firmware once over USB (see `firmware/README.md`); later updates can go over Bluetooth from the companion.
2. `./install.sh` — installs the bridge as a systemd user service, the companion launcher and the Claude Code hooks
   (shows a diff and asks before changing your Claude settings).
3. Open **Bliep** from the app menu: search and choose the board, fill in GitLab and work hours, save.

Secrets live only in `~/.config/bliep/.env` (mode 600); nothing secret is stored on the board.

Look: a cyberpunk theme (neon cyan and magenta on a faint grid, HUD tiles, chromatic big text, a pixel-art Bliep with
a neon glow, and now and then a burst of static, also against burn-in).
Fonts: Orbitron, Share Tech Mono and Weather Icons, all SIL OFL 1.1; licences in `tools/fonts/*-OFL.txt`.
