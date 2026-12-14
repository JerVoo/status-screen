# Companion app

GTK 4 / libadwaita app (system Python: `python3-gi`, `gir1.2-adw-1`).

Run: `/usr/bin/python3 companion/bliep_companion.py` or start **Bliep** from the app menu after `../install.sh`.

The app lives in the tray (`tray.py`: a StatusNotifierItem over D-Bus, shown by GNOME's AppIndicator extension).
`--tray` starts it hidden; `install.sh` puts that in `~/.config/autostart`. A click on the icon shows its menu, a
double click opens the window. Closing the window hides it, **Afsluiten** in the tray menu quits; if the tray goes
away, the window opens. Without a tray, `--tray` shows the window after 15 s and closing it quits. Icons: `icons/`
(`nl.elgentos.Bliep.svg` app icon, installed in `~/.local/share/icons`; `nl.elgentos.Bliep-tray.svg` tray icon).

Tabs (in the sidebar):

- **Status**: bridge, Bluetooth link, board battery, GitLab, weather, current screen; demo screens; Claude hooks state.
- **Nu**: alerts (with a button to open them in GitLab), the Claude limit card (closing it here closes it on the
  board), sessions with their agents, my MRs and today's pipelines.
- **Bordje**: search for the board over Bluetooth, choose it, pair, brightness; sounds on the board on or off and
  play them (`design/sounds/`); firmware version on the board and updating it over Bluetooth (default file
  `firmware/build/bliep.bin`), with progress.
- **GitLab**: URL, personal access token (`read_api`), extra projects, poll interval, connection test; the Oh Dear
  API token.
- **Werktijden**: work days, start/end time, time zone.
- **Klanten & weer**: workspace folder and client names (`slug = Name` per line), the secret iCal address of your
  agenda, weather place (looked up via
  Open-Meteo geocoding) and lunch window.

Saving writes `~/.config/bliep/config.json` and `~/.config/bliep/.env`; the bridge picks the changes up by itself.
