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

## Updates over Bluetooth

After one USB flash with the OTA partition table (`partitions.csv`: `ota_0` and `ota_1`, 6 MB each), new firmware
can go over Bluetooth: companion → Bordje → Firmware → Bijwerken (or `POST /firmware {"path": ".../bliep.bin"}` on
the bridge). The board writes the image to the inactive partition in 4 KB blocks (`main/ota.c`), checks it and
restarts into it. While it updates, everything else stops: screens, animations, sensors, battery reads and frames.
A new image confirms itself once it talks to the bridge again; if it crashes or does not reach the bridge within
5 minutes, the bootloader goes back to the previous image (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). A task that
hangs (main loop or LVGL) trips the task watchdog after 10 s and resets the board, so a broken image rolls back
instead of freezing. The update runs on a short Bluetooth connection interval (15–30 ms); otherwise the board asks
for 50–70 ms to save power (Linux refuses longer intervals by default). The version the board reports is the
image's own (`git describe` at build time).

## Behaviour

- BLE peripheral `Bliep-XXXX` with one service (`6b1e0001-…`): the bridge writes frames (chunked JSON) to
  `6b1e0002-…`, the board notifies taps, swipes, `hello` and battery on `6b1e0003-…`, firmware updates go to
  `6b1e0004-…`. All require an encrypted, bonded link.
- Pairing, also the first time, only in pairing mode: long-press the screen for 3 s (2 minutes). Only LE Secure
  Connections. An unpaired board says so on its connection screen. A firmware update must be a Bliep image
  (project name checked in the first block).
- Swipe on the overview: right to left → sessions, left to right → MRs, top to bottom → usage. Any swipe on those
  screens returns to the overview. The new screen slides in the way the finger moves.
- Swipe bottom to top on the overview: rest screen (Termi, clock, date, weather) until a tap, a swipe or a new alert.
- Tap on the overview: weather tile → weather detail, Claude Code tile → sessions, MR tile → my MRs,
  pipeline tile → running and today's pipelines, Termi → the screen behind his text (red pipeline → pipelines, denied MR →
  MRs, high usage → usage, otherwise sessions). Tap or swipe on those screens returns to the overview (also after 60 s).
- A tap is any press shorter than the 3 s long press that is not a swipe. A swipe while the limit or low-battery
  card is shown closes the card.
- Tap on an alert: dismiss it (GitLab alerts open their page on the computer). An alert with buttons ("Open Meet",
  "Toestaan"/"Afwijzen"): only a tap on a button does something, so a missed button loses nothing. A swipe in any
  direction closes any alert without opening; on a permission prompt a swipe right or left answers it. A swipe down
  on an alert that stays (`sz` in the frame) puts it off: the bridge brings it back after 15 minutes.
  Tap on the limit or low-battery card: close it. Tap on a rest screen: wake Termi.
- Text is 15 px at least and buttons are 72 px high (about 6 mm), for a finger on the small screen.
- New alerts slide in and breathe the brightness (60 → 100 → 60 …, 1.2 s a breath, ending at 100); every other
  change of brightness fades in 0.5 s. Good news leaves after 30 seconds.
  The overview gets a violet toast in place of its status card when a session or agent starts; a swipe on it sends it
  off the screen.
- Connection screen while not connected: the Bluetooth sign and Termi take turns in a coloured tile with radar rings
  (cyan searching or not paired yet, yellow pairing, red with a broken sign and a worried Termi when the link was
  lost); once connected the whole screen turns lime for a moment, with a happy Termi and a Bluetooth badge.
  Low-battery card below 20 % (again below 10 %).
- A running deploy to production takes the middle row of the overview (progress, stage, job; tap: open the
  pipeline); an appointment within 30 minutes then moves below it, in place of Termi.
- An appointment within 30 minutes replaces the three tiles in the middle row of the overview (tap on "Meet": open
  its Meet; tap elsewhere on the tile: take it off the overview);
  from 5 minutes before the start it gets the whole screen with an "Open Meet" button.
- The screen follows the orientation of the board (IMU), dims when idle/asleep and shifts up to 3 px every 20 s
  against burn-in.
- Termi (`termi.c`): his body as one image with the face for his mood on its screen; a mood change flickers over in
  140 ms, he blinks now and then and moves, turns and grows as a whole in the idle acts.
- Rest screen: a big clock with the date and weather, and Termi in the corner doing his idle acts; updates show Termi
  big with a progress bar and the percentage under it.
- Battery icon in the header of every screen (hidden without a battery).
- Sounds (`audio.c`, ES8311 codec over I2S, speaker amplifier on the PMIC's ALDO2): the low-battery card, the limit
  card and a site-down alert each play their sound once, when they first show (the battery once more below 10 %),
  and short sounds mark the Bluetooth link coming and going, each at most once a minute (`design/sounds/*.wav`,
  embedded). Warnings queue up behind each other. Silent until the first frame after a restart, at night, during an
  update and when the companion switched sounds off (`sn` in the frame). The codec and the I2S channel only exist
  while a sound plays. Volume buttons: KEY (GPIO18) louder, BOOT (GPIO9) softer, 5 steps and silent; the level is kept
  in NVS and a small bar shows it.

## Layout

- `components/board/`: board support (based on Waveshare's examples), own LVGL port with software rotation.
- `main/`: `ble_link.c` (NimBLE), `frame.c` (JSON → struct), `ui.c` (screens, idle acts), `termi.c` (Termi),
  `ota.c` (updates over Bluetooth), `audio.c` (sounds and volume).
- `main/assets/`: generated fonts and Termi — regenerate with `tools/gen_fonts.sh` and `tools/gen_termi.py`.

Memory: the C6 has ~180 KB of usable RAM shared with NimBLE. The LVGL pool is 64 KB (`CONFIG_LV_MEM_SIZE`);
larger pools starve the BLE controller. That is why only the visible screen is built: switching screens deletes
the previous one (and its faces). Overlays (toast, limit and battery card) live on the top layer.

Pin note: the LCD chip select is GPIO15 and touch INT is GPIO5 (the Waveshare `user_config.h` listed them swapped).
