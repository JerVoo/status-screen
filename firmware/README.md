# Firmware

ESP-IDF 5.5 + LVGL 9 for the Waveshare ESP32-C6-Touch-AMOLED-2.16 (480×480 AMOLED, CST9220 touch,
AXP2101 PMIC, QMI8658 IMU). No PSRAM: LVGL renders in 40-line strips.

```bash
. ~/esp/esp-idf-v5.5/export.sh
cd firmware
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Your user must be in the `dialout` group to flash.

## Behaviour

- BLE peripheral `Bliep-XXXX` with one service (`6b1e0001-…`): the bridge writes frames (chunked JSON) to
  `6b1e0002-…`, the board notifies taps, swipes, `hello` and battery on `6b1e0003-…`. Both require an encrypted, bonded link.
- First pairing is accepted while the board has no bond. To pair another computer: long-press the screen for 3 s
  (pairing mode, 2 minutes).
- Swipe on the overview: right to left → sessions, left to right → MRs, top to bottom → usage. Any swipe on those
  screens returns to the overview. The new screen slides in the way the finger moves.
- Swipe bottom to top on the overview: rest screen (Bliep, clock, date, weather) until a tap, a swipe or a new alert.
- Tap on the overview: weather tile → weather detail, Claude Code tile → sessions, MR tile → my MRs,
  pipeline tile → today's pipelines, Bliep → the screen behind its text (red pipeline → pipelines, denied MR →
  MRs, high usage → usage, otherwise sessions). Tap or swipe on those screens returns to the overview (also after 60 s).
- Tap on an alert: dismiss it (GitLab alerts open their page on the computer). Tap on the limit or low-battery
  card: close it. Tap on a rest screen: wake Bliep.
- New alerts pulse the brightness (60 → 100 → 60 …, ending at 100); the overview gets a blue toast when a session
  or agent starts.
- Connection screen with a Bluetooth rune while not connected; low-battery card below 20 % (again below 10 %).
- The screen follows the orientation of the board (IMU), dims when idle/asleep, shifts up to 3 px every 20 s against burn-in.
- Battery icon in the header of every screen (hidden without a battery).

## Layout

- `components/board/`: board support (based on Waveshare's examples), own LVGL port with software rotation.
- `main/`: `ble_link.c` (NimBLE), `frame.c` (JSON → struct), `ui.c` (screens, idle acts), `face.c` (Bliep).
- `main/assets/`: generated fonts and faces — regenerate with `tools/gen_fonts.sh` and `tools/gen_faces.py`.

Memory: the C6 has ~180 KB of usable RAM shared with NimBLE. The LVGL pool is 64 KB (`CONFIG_LV_MEM_SIZE`);
larger pools starve the BLE controller. That is why only the visible screen is built: switching screens deletes
the previous one (and its faces). Overlays (toast, limit and battery card) live on the top layer.

Pin note: the LCD chip select is GPIO15 and touch INT is GPIO5 (the Waveshare `user_config.h` listed them swapped).
