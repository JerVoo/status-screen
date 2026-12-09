# Bridge

Python 3 service using only the standard library plus the system GObject bindings (`python3-gi`) for BlueZ.

- Run: `/usr/bin/python3 bridge/run.py [-v]` (or the `bliep-bridge` user service from `../install.sh`)
- Settings: `~/.config/bliep/config.json`; secrets (GitLab token, secret iCal address) in `~/.config/bliep/.env`
  (see `.env.example`). Reloaded automatically.
- State (acks, GitLab baselines): `~/.local/state/bliep/state.json`
- Tests: `/usr/bin/python3 -m unittest discover -s bridge/tests`

## Local API (127.0.0.1 only)

| Method | Path | Purpose |
|---|---|---|
| POST | `/claude/event` | Claude Code hook JSON |
| POST | `/claude/usage` | statusline JSON (uses `rate_limits`) |
| POST | `/ack` | `{"id": "..."}` dismiss an event |
| POST | `/demo` | `{"screen": "pipeline_failed"}` show a demo screen for 2 minutes (`GET /demo` lists them) |
| POST | `/pair`, `/reload`, `/gitlab/poll` | pair the board, reload settings, poll GitLab now |
| POST | `/firmware` | `{"path": ".../bliep.bin"}` update the board over Bluetooth (`bliep/ota.py`); progress in `/status` → `update` |
| POST | `/firmware/abort` | stop a running update (the board keeps its current firmware) |
| GET | `/status`, `/state`, `/frame` | status for the companion app, raw state, frame sent to the board |

## Screen logic

`bliep/screen.py` builds one display-ready frame (format v2, documented in `firmware/main/frame.h`) and picks
the screen: an alert (pipeline failed > changes requested > client comment > Claude waiting > MR approved >
Claude done > pipeline passed), otherwise the overview. Without an alert, a Claude limit ≥ 80 % adds a limit card
(`lm`); tapped away it returns at 95 % or in the next window. Idle level: rest after 10 quiet minutes, bored after
30, night outside work hours. Session and agent starts become a short toast. The board only renders the frame;
lists (MRs, pipelines, sessions) and the weather detail (`wd`) are always sent so the board can open them on a tap.

Tapping a GitLab alert on the board acks it and opens its GitLab page in the default browser.

## What it watches

- **MRs created by you**: approved when GitLab approvals are complete or the MR or its ticket gets
  `Code review::approved`; denied when the MR or its ticket gets `Code review::denied`. The ticket is the first
  `#123` or `group/project#123` in the MR description.
- **Tickets assigned to you**: a comment by someone with a role below Developer on the project (a client) shows
  project, ticket number, ticket title and who commented.
- **Pipelines** you started on your MR projects and `extra_projects`: failed and (after the first poll) passed
  ones give an alert; today's pipelines form the list on the board.
- **Deploys**: a pipeline you start on `master` or `main` is a deploy to production. While it runs, the bridge polls
  every 15 s and shows its progress (finished jobs, current stage and job) in the middle row of the overview; it
  ends with its own alert, "Live op productie" or "Deploy mislukt", separate from ordinary pipelines.
- **Clients**: the client name is the folder under `clients.root` (default `~/workspace/<client>/…`) or the GitLab
  parent group, mapped through `clients.names` (`{"slug": "Name"}`), otherwise capitalised.
- **Claude's question**: while a session waits, the "Claude wacht" alert shows what it asks (the question of
  AskUserQuestion, or `$ command`, `bewerk file`, a domain for a permission), cut to 160 characters.
- **Agents**: the main agent and subagents of each session come from the Claude Code transcript files
  (`<transcript>/subagents/agent-*.jsonl`); tokens are the current context size.
- **Oh Dear**: every minute the monitors of your Oh Dear account (`OHDEAR_TOKEN`, `bliep/ohdear.py`). A site whose
  uptime check fails (and is not snoozed) gives a red alert until it is back; then a short green "weer online".
- **Agenda** from the secret iCal address of a calendar (`CALENDAR_ICS_URL`, Google Calendar: "Geheim adres in
  iCal-indeling"), every 5 minutes (`bliep/agenda.py`): timed appointments of the next 36 hours, recurring ones
  expanded with their exceptions, with their Google Meet link. Within 30 minutes an appointment takes the middle row
  of the overview, within 5 minutes the whole screen; a tap opens its Meet.
- **Weather** from Open-Meteo for `weather.lat`/`weather.lon` in `config.json` (default Groningen): now, min/max,
  wind, the next 6 hours, rain per 15 minutes for 2 hours, sunrise/sunset; rain between `weather.lunch_start` and
  `weather.lunch_end` is shown on the overview.
