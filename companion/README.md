# Companion app

GTK 4 / libadwaita app (system Python: `python3-gi`, `gir1.2-adw-1`).

Run: `/usr/bin/python3 companion/bliep_companion.py` or start **Bliep** from the app menu after `../install.sh`.

- **Status**: bridge, Bluetooth link, board battery, GitLab, weather, current screen; demo screens; Claude hooks state.
- **Nu**: alerts (with a button to open them in GitLab), the Claude limit card (closing it here closes it on the
  board), sessions with their agents, my MRs and today's pipelines.
- **Bordje**: search for the board over Bluetooth, choose it, pair, brightness; firmware version on the board and
  updating it over Bluetooth (default file `firmware/build/bliep.bin`), with progress.
- **GitLab**: URL, personal access token (`read_api`), extra projects, poll interval, connection test; the Oh Dear
  API token.
- **Werktijden**: work days, start/end time, time zone.
- **Klanten & weer**: workspace folder and client names (`slug = Name` per line), the secret iCal address of your
  agenda, weather place (looked up via
  Open-Meteo geocoding) and lunch window.

Saving writes `~/.config/bliep/config.json` and `~/.config/bliep/.env`; the bridge picks the changes up by itself.
