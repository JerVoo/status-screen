# Bliep work display

**Bliep** is a small AMOLED screen on the desk that keeps an eye on your work while you code: your
Claude Code sessions and their agents, your Claude usage limits, your merge requests, pipelines and deploys in GitLab,
client comments on your tickets, your next appointment, the uptime of your sites, and the weather. Bliep, a little
pixel-art face, reacts to all of it: busy when Claude works, worried when an MR is denied, partying when it is approved.

It runs on a **Waveshare ESP32-C6-Touch-AMOLED-2.16** (480 × 480) and talks over **Bluetooth LE** to a small Python
service on your laptop. Everything is tuned for a glance from the corner of your eye: one clear screen at a time, big
alerts when something needs you, and nothing at all when nothing happens.

<p align="center">
  <img src="docs/screens/overview.png" width="300" alt="Overview">
  <img src="docs/screens/claude_waiting.png" width="300" alt="Claude is waiting for you">
</p>

## Contents

- [What it shows](#what-it-shows)
- [Screens](#screens)
- [Touch and gestures](#touch-and-gestures)
- [How it works](#how-it-works)
- [Installation](#installation)
- [Configuration](#configuration)
- [Companion app](#companion-app)
- [Firmware updates over Bluetooth](#firmware-updates-over-bluetooth)
- [Development](#development)
- [Repository layout](#repository-layout)
- [Fonts and licences](#fonts-and-licences)

## What it shows

| Source | On the board |
|---|---|
| **Claude Code** (hooks + statusline) | Running sessions per client with their main agent and subagents (model, context size), "Claude wacht" with the question it asks (a permission prompt is answered with a swipe: right allows, left denies), "Claude klaar" when a turn ends, a toast when a session or agent starts |
| **Claude usage** (statusline `rate_limits`) | 5-hour and weekly usage bars; a card at 80 % and again at 95 % |
| **GitLab** (your account) | Your open MRs (approved, denied, open), today's pipelines, alerts for an approved MR, requested changes, a failed or passed pipeline, client comments on your tickets and the threads you opened in an MR all being resolved |
| **Deploys** (pipelines you start on `master`/`main`) | Live progress in the middle row of the overview, then "Live op productie" or "Deploy mislukt" |
| **Google Calendar** (secret iCal address) | Your next appointment 30 minutes ahead in the overview, the whole screen 5 minutes ahead, with a button that opens its Google Meet on your laptop |
| **Oh Dear** | A red alert when one of your sites goes down, a green one when it is back |
| **Your working day** (GNOME idle time + Claude Code) | Bliep yawns after 90 minutes without a break and suggests one after two hours; 8 hours after your first Claude prompt of the day (from `work.start` on) it says "Klaar voor vandaag" with what the day held |
| **Your desk** (GNOME screen lock, `/dev/video*`) | The rest screen as soon as your screen locks or blanks; Bliep's camera screen while your webcam is on (alerts and cards still come through) |
| **Bliep's level** (all of the above) | XP for deploys, approved MRs, passed pipelines, breaks and finished Claude turns; every level unlocks an accessory or an expression |
| **Open-Meteo** | Weather now, the next six hours, rain for the next two hours in 15-minute steps, and a warning when it rains during lunch |
| **The board itself** | Battery level (cells running up with a lightning bolt while charging), Bluetooth link state, firmware update progress |

Alerts are ordered by urgency: a site that is down or a meeting that starts gets the screen first, then a failed
pipeline or deploy, requested changes and client comments, then Claude waiting for you, then good news. GitLab alerts
open their page on your laptop when you tap them.

When nothing happens for 10 minutes Bliep goes to the rest screen, after 30 minutes it gets bored, and outside your
work hours it sleeps on a black screen.

## Screens

All images below are rendered from the real firmware code with the host simulator in `tools/sim` (see
[Development](#development)); the data comes from the demo screens of the bridge, with made-up clients.

### Dashboard

| Overview | Claude Code sessions | Claude usage |
|---|---|---|
| <img src="docs/screens/overview.png" width="240"> | <img src="docs/screens/sessions.png" width="240"> | <img src="docs/screens/usage.png" width="240"> |
| Clock and weather, the Claude, MR and pipeline tiles, Bliep's status with an activity bar | Each session with its client, title, state, agents, model and context size | 5-hour and weekly limits with the time until they reset |

| My merge requests | Pipelines today | Weather |
|---|---|---|
| <img src="docs/screens/mrs.png" width="240"> | <img src="docs/screens/pipes.png" width="240"> | <img src="docs/screens/weather.png" width="240"> |
| Open MRs with their review state | Your pipelines of today | Now, the next six hours and the rain radar for two hours |

### Deploys and appointments

| Deploy running | Deploy and an appointment | Appointment within 30 minutes |
|---|---|---|
| <img src="docs/screens/deploy.png" width="240"> | <img src="docs/screens/deploy_agenda.png" width="240"> | <img src="docs/screens/agenda.png" width="240"> |
| Progress, stage and job of the deploy; tap to open the pipeline | The appointment moves below the deploy | Tap "Meet" to open the call, tap next to it to dismiss |

| Appointment starts | Deploy is live | Deploy failed |
|---|---|---|
| <img src="docs/screens/meeting.png" width="240"> | <img src="docs/screens/deploy_success.png" width="240"> | <img src="docs/screens/deploy_failed.png" width="240"> |
| The whole screen from 5 minutes before until 2 minutes after the start | Disappears by itself after two minutes | Stays until a later deploy on that branch succeeds |

### Alerts

| Claude waits for you | Claude is done | Pipeline failed |
|---|---|---|
| <img src="docs/screens/claude_waiting.png" width="240"> | <img src="docs/screens/claude_done.png" width="240"> | <img src="docs/screens/pipeline_failed.png" width="240"> |
| With the question it asks, or the command it wants to run | Shown for 30 seconds; not while a background agent still runs | Project, branch and the job that failed |

| Claude asks permission | | |
|---|---|---|
| <img src="docs/screens/permission.png" width="240"> | | |
| Swipe right to allow, left to deny, or answer in the terminal: whichever comes first. Not for questions (they need more than yes or no) | | |

| Pipeline passed | MR approved | Changes requested |
|---|---|---|
| <img src="docs/screens/pipeline_success.png" width="240"> | <img src="docs/screens/mr_approved.png" width="240"> | <img src="docs/screens/mr_changes_requested.png" width="240"> |
| For pipelines you started | Approvals complete or `Code review::approved` | `Code review::denied` on the MR or its ticket |

| Threads resolved | Señor Code resolved them | |
|---|---|---|
| <img src="docs/screens/threads_resolved.png" width="240"> | <img src="docs/screens/senor_resolved.png" width="240"> | |
| Someone resolved the last of the threads you opened in an open MR (one you commented on in the last 14 days); not when you resolved it yourself. Stays until tapped (opens the MR), until a thread of yours opens again or the MR is merged or closed | The same, when Señor Code (`senorcode`) resolved them: Bliep wears his sombrero and moustache | |

| Client comment | Site down | Site back up |
|---|---|---|
| <img src="docs/screens/client_comment.png" width="240"> | <img src="docs/screens/site_down.png" width="240"> | <img src="docs/screens/site_up.png" width="240"> |
| Someone below Developer commented on your ticket | From Oh Dear, until the site is back | With how long it was down |

| Usage limit | Low battery | Toast |
|---|---|---|
| <img src="docs/screens/limit.png" width="240"> | <img src="docs/screens/battery.png" width="240"> | <img src="docs/screens/toast.png" width="240"> |
| At 80 % of a limit and again at 95 % | Below 20 % and again below 10 % | A session or agent started |

### Bliep at rest

| Rest | Bored | Night |
|---|---|---|
| <img src="docs/screens/rest.png" width="240"> | <img src="docs/screens/bored.png" width="240"> | <img src="docs/screens/night.png" width="240"> |
| After 10 quiet minutes, or a swipe up on the overview; Bliep looks around, whistles, bounces, dozes | After 30 quiet minutes | Outside work hours, dimmed to 3 % |

### Your working day

| Tired | Break | Done for today |
|---|---|---|
| <img src="docs/screens/tired.png" width="240"> | <img src="docs/screens/break.png" width="240"> | <img src="docs/screens/day_done.png" width="240"> |
| 90 minutes without a break | After every two hours without a break, for 15 minutes | 8 hours after the first Claude prompt from `work.start` on, for an hour |

### Bliep levels up

| Level on the overview | Level up |
|---|---|
| <img src="docs/screens/level.png" width="240"> | <img src="docs/screens/level_up.png" width="240"> |
| Level next to Bliep's name, a thin XP bar, today's accessory; unlocked expressions take turns with the calm face | For 10 minutes, with what the new level unlocked |

| Webcam on | |
|---|---|
| <img src="docs/screens/webcam.png" width="240"> | |
| While a program of yours uses the webcam: Bliep wears one too, with a blinking REC light, since when and your next appointment when it is near. Alerts still show; a tap shows the overview for a while | |

| Earns | XP |
|---|---|
| Deploy live on production | 50 |
| MR approved | 30 |
| Break after 90 minutes or more of work | 10 |
| Your pipeline passed | 5 |
| Claude finished a turn | 1 |

Every level costs 100 XP more than the one before (level 2 at 100 XP, level 3 at 300, level 4 at 600 …). Unlocks:
2 cap, 3 sunglasses, 4 headphones, 5 antenna, 6 scarf, 7 wink, 8 crown, 9 smirk. Bliep wears the newest accessory on
the day it is unlocked and a different one every day after. XP is kept in the bridge's `state.json`.

### Connection and updates

| Searching | Connected | Connection lost |
|---|---|---|
| <img src="docs/screens/connect.png" width="240"> | <img src="docs/screens/connected.png" width="240"> | <img src="docs/screens/connect_lost.png" width="240"> |
| The Bluetooth sign spins away into Bliep with a magnifying glass, and back (also while pairing) | A happy Bliep for a moment | The broken sign spins into an angry Bliep, and back |

| Firmware update | Update done | Update failed |
|---|---|---|
| <img src="docs/screens/update_running.png" width="240"> | <img src="docs/screens/update_done.png" width="240"> | <img src="docs/screens/update_failed.png" width="240"> |
| Everything else stops while it runs | The board restarts into the new version | The current version keeps running |

## Touch and gestures

| Where | Gesture | Result |
|---|---|---|
| Overview | swipe right → left | Claude Code sessions |
| Overview | swipe left → right | my merge requests |
| Overview | swipe top → bottom | Claude usage |
| Overview | swipe bottom → top | rest screen (until a tap, a swipe or a new alert) |
| Overview | tap a tile | weather tile → weather, Claude tile → sessions, MR tile → MRs, pipeline tile → pipelines, Bliep → the screen behind its mood |
| Overview | tap the deploy tile | opens the pipeline on your laptop |
| Overview | tap the appointment | "Meet" opens the call, elsewhere dismisses it from the overview |
| Sessions, MRs, usage, pipelines, weather | any swipe | back to the overview (also by itself after 60 s) |
| MRs, pipelines, weather | tap | back to the overview |
| Alert | tap | closes it; GitLab alerts open their page; with a button only the button opens |
| Alert | swipe | closes it without opening anything |
| Permission prompt ("Claude wacht" with `<< AFWIJZEN` / `TOESTAAN >>`) | swipe right / left | allows / denies what Claude wants to do; up or down closes it without an answer |
| Usage or battery card | tap | closes it |
| Rest, bored, night | tap or swipe | wakes Bliep |
| Anywhere but Snake | hold 3 s | opens pairing mode for 2 minutes |
| Overview | tap the clock 5× quickly | a hidden game of Snake (see below) |

The low-battery card (again below 10 %), the usage-limit card and a site-down alert also play a sound once, and short
sounds mark the Bluetooth link coming and going (at most once a minute each). Not at night; switch them off in the
companion. The buttons on the side of the board set the volume: **KEY** louder, **BOOT** softer.

New alerts pulse the brightness (more pulses for more urgent ones) and come in with a short burst of static. Now and
then static rolls over the dashboards (more often on alerts), and the whole picture shifts a few pixels every 20
seconds: both keep the AMOLED from burning in.

### Easter egg: Snake

<img src="docs/screens/snake.png" width="240" align="right">

Tap five times quickly on the overview, next to the tiles (the clock is easiest): Bliep turns into a game of Snake.
Swipe to steer; the snake gets faster with every bite. Now and then a yellow bonus shows up for 6 seconds (it blinks before it goes): 3 points and 3 cells longer. The high score is kept on the board. After a game over a tap
plays another round, otherwise the overview comes back after 4 seconds. A new alert ends the game.

<br clear="right">

## How it works

```
                    hooks + statusline
   Claude Code  ─────────────────────────┐
                                         ▼
   GitLab API  ◄──── polling ────►  bridge (Python, systemd user service, 127.0.0.1:8765)  ── BLE ──►  board
   Google Calendar (iCal)  ◄─────────┤        one display-ready JSON frame per change      ◄── BLE ──  taps, swipes,
   Oh Dear API  ◄────────────────────┤                                                                 battery, hello
   Open-Meteo  ◄─────────────────────┘
                                         ▲
                     companion app  ─────┘  settings, pairing, status, demos, firmware updates
```

- **Bridge** (`bridge/`): a Python 3 service with only the standard library plus the system GObject bindings (BlueZ
  over D-Bus) and `python3-dateutil`. It collects everything, picks what the board should show and sends one compact
  JSON frame (format v2, at most 4 KB) over Bluetooth LE whenever something changes, plus a heartbeat. All logic
  lives here: priorities, texts, colours, idle levels.
- **Board** (`firmware/`): ESP-IDF 5.5, LVGL 9 and NimBLE on the ESP32-C6. It only renders the frame, handles touch,
  gestures and brightness, and reports battery and taps back. Only the visible screen is built at a time: the C6 has
  about 180 KB of RAM, shared with Bluetooth.
- **Companion** (`companion/`): a GTK 4 / libadwaita app for settings, choosing and pairing the board, a live view of
  everything the board knows, demo screens and firmware updates.
- **Claude Code hooks** (`claude-hooks/`): a hook script and a statusline wrapper that forward events and rate limits
  to the bridge. They never block Claude Code and never fail.

The link is a bonded, encrypted BLE connection: one service (`6b1e0001-…`) with a characteristic for frames
(`…0002`), one for notifications from the board (`…0003`) and one for firmware updates (`…0004`). A computer, also
the first one, can only pair in the pairing window after holding the screen for 3 seconds (LE Secure Connections
only). The board accepts only Bliep firmware over Bluetooth.

## Installation

Requirements: Ubuntu (or another Linux with BlueZ and systemd), the system Python with `python3-gi`,
`gir1.2-adw-1` and `python3-dateutil`, and for the firmware ESP-IDF 5.5.

```bash
sudo apt install python3-gi gir1.2-adw-1 python3-dateutil
```

1. **Flash the firmware once over USB** (after that, updates can go over Bluetooth):

   ```bash
   . ~/esp/esp-idf-v5.5/export.sh
   cd firmware
   idf.py build
   idf.py -p /dev/ttyACM0 flash
   ```

   Your user must be in the `dialout` group. See [firmware/README.md](firmware/README.md).

2. **Install the bridge, the companion and the Claude Code hooks:**

   ```bash
   ./install.sh
   ```

   This installs the bridge as a systemd user service (`systemctl --user status bliep-bridge`), puts **Bliep** in your
   app menu and in the tray at login, and merges the hooks and statusline into `~/.claude/settings.json`. It shows a
   diff and asks first, keeps your own statusline and makes a backup; `claude-hooks/install.sh --uninstall` reverts it.

3. **Open Bliep from the app menu**, search for the board on the **Bordje** tab and choose it. Hold the board's screen
   for 3 seconds, then click **Koppelen**. Then fill in
   GitLab, work hours, clients, weather, your agenda and Oh Dear, and save.

## Configuration

Settings are in `~/.config/bliep/config.json`, secrets in `~/.config/bliep/.env` (mode 600). The companion writes
both; the bridge reloads them by itself. Nothing secret is stored on the board.

| Secret (`.env`) | What |
|---|---|
| `GITLAB_TOKEN` | Personal access token with `read_api` |
| `CALENDAR_ICS_URL` | Google Calendar: Settings › your calendar › Integrate calendar › *Secret address in iCal format* |
| `OHDEAR_TOKEN` | Oh Dear API token (ohdear.app › API access) |

| Setting | Default | What |
|---|---|---|
| `gitlab.url`, `gitlab.poll_seconds`, `gitlab.extra_projects` | gitlab.com, 45 s, none | GitLab instance, polling interval, projects to watch besides those of your open MRs |
| `work.days`, `work.start`, `work.end`, `work.tz` | Mon–Fri, 08:30–17:30, Europe/Amsterdam | Outside these hours Bliep sleeps |
| `clients.root`, `clients.names` | `~/workspace`, none | Client names from `~/workspace/<client>/…` or the GitLab parent group, with your own names |
| `weather.place`, `weather.lat`, `weather.lon`, `weather.lunch_start`, `weather.lunch_end` | Groningen, 12:30–13:30 | Weather location and lunch window |
| `device.address`, `device.brightness` | none, 60 % | The chosen board and its normal brightness |

How the sources are read:

- **MR approved / denied**: approvals complete, or the label `Code review::approved` / `Code review::denied` on the MR
  or on its ticket (the first `#123` or `group/project#123` in the MR description).
- **Client comment**: a comment on a ticket assigned to you by someone with a role below Developer on the project.
- **Pipelines and deploys**: pipelines you started on the projects of your open MRs and `extra_projects`. A pipeline on
  `master` or `main` is a deploy (scheduled pipelines excluded); while it runs the bridge refreshes it every 15
  seconds.
- **Claude Code**: session state from the hooks; agents and their context size from the transcript files.
- **Agenda**: every 5 minutes, timed appointments of the next 36 hours, recurring ones expanded with their exceptions.
- **Oh Dear**: every minute; a monitor is down when its uptime check fails and is not snoozed.
- **Breaks**: every 30 seconds the bridge asks GNOME (Mutter's idle monitor) how long ago you last used keyboard or
  mouse. Ten minutes without input, a locked screen or a sleeping laptop count as a break. Without GNOME there are no
  break suggestions.

## Companion app

Bliep lives in the tray (GNOME needs the AppIndicator extension, on by default on Ubuntu): it starts there at login,
a click on Bliep's face shows its menu (**Bliep openen**, **Afsluiten**), a double click opens the window right away
and closing the window puts it back in the tray. Without a tray the window opens and closing it quits. The tabs are
on the left. Running `install.sh` again turns the tray at login back on; remove
`~/.config/autostart/bliep-companion.desktop` to stop it.

| Tab | What |
|---|---|
| **Status** | Bridge, Bluetooth link, board battery, GitLab, weather, agenda, Oh Dear, current screen; demo screens; Claude hooks |
| **Nu** | Alerts (with a button to open them), the usage card, sessions with their agents, MRs and today's pipelines |
| **Bordje** | Search, choose and pair the board; brightness; sounds on or off and listen to them; firmware version and updates over Bluetooth |
| **GitLab** | URL, token, extra projects, polling interval, connection test; the Oh Dear token |
| **Werktijden** | Work days, hours and time zone |
| **Klanten & weer** | Workspace folder and client names, the secret iCal address, weather place and lunch window |

The demo list shows every screen on the board for two minutes, which is also how the images above were made.

## Firmware updates over Bluetooth

After the first USB flash, the companion (**Bordje › Firmware › Bijwerken**) sends a new `firmware/build/bliep.bin` to
the board, which takes about two minutes. The board writes it to its second app partition in 4 KB blocks, checks the
image and restarts into it; everything else on the board stops meanwhile. The bridge only reports success once the
board says hello from the new partition. A new image that crashes or never reaches the bridge again within five
minutes is rolled back to the previous one by the bootloader, so a bad update cannot brick the board; USB always works
as a fallback.

## Development

```bash
# bridge tests (system Python, needs python3-gi)
/usr/bin/python3 -m unittest discover -s bridge/tests

# run the bridge by hand instead of the service
/usr/bin/python3 bridge/run.py -v

# preview the board UI on your computer and render docs/screens/*.png (after one firmware build)
make -C tools/sim
/usr/bin/python3 tools/sim/render.py
```

- **Local API** (127.0.0.1 only): `GET /status`, `/state`, `/frame`; `POST /demo {"screen": "…"}`, `/ack`, `/pair`,
  `/reload`, `/gitlab/poll`, `/firmware {"path": "…"}`, `/firmware/abort`. See [bridge/README.md](bridge/README.md).
- **Faces**: `design/faces/*.svg` and `design/accessories/*.svg`, rendered by `tools/gen_faces.py` into blocky pixel
  art with a soft glow.
- **Sounds**: `tools/gen_sounds.py` synthesises the warning sounds (battery low, Claude limit, site down) into
  `design/sounds/*.wav`; the companion's **Bordje** tab plays them and the firmware embeds them.
- **Fonts**: `tools/gen_fonts.sh` converts Orbitron, Share Tech Mono and Weather Icons with `lv_font_conv`.
- **Simulator**: `tools/sim` builds the real `ui.c`, `frame.c` and `face.c` with LVGL for the host and renders frames
  from `bridge/bliep/demo.py` to images.

## Repository layout

| Folder | What |
|---|---|
| [`bridge/`](bridge/README.md) | Local service: GitLab, Claude Code, agenda, Oh Dear, weather → one frame over Bluetooth LE |
| [`companion/`](companion/README.md) | GTK app: settings, pairing, status, demos, firmware updates |
| [`claude-hooks/`](claude-hooks/README.md) | Hook and statusline scripts plus their installer |
| [`firmware/`](firmware/README.md) | Board firmware (ESP-IDF 5.5, LVGL 9, NimBLE), OTA partitions with rollback |
| [`tools/`](tools/README.md) | Generators for faces, fonts and sounds, and the host simulator |
| `design/` | Original screen and face designs, and the generated warning sounds |
| `docs/screens/` | Rendered screens used in this README |

## Fonts and licences

Orbitron, Share Tech Mono and Weather Icons (Erik Flowers) are licensed under the SIL Open Font License 1.1; the
licences are in [`tools/fonts/`](tools/fonts). The firmware embeds converted subsets of them.
