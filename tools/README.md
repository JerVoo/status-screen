# Asset tools

- `gen_faces.py` (system Python with Pillow): rasterises `design/faces/*.svg` into white A8 images
  (270/150/116/104/60/30 px) in `firmware/main/assets/faces_*.c`, blocky pixel art, plus a small blurred glow per face.
  The board recolours them per mood. Accessories (`design/accessories/*.svg`) go the same way, with a glow of their own, into
  `acc_images_*`; the board draws them over the face in their own colour.
- `sim/` (needs gcc, a firmware build for `firmware/managed_components` and ESP-IDF for cJSON): host simulator of the
  board UI. `make -C tools/sim` builds `ui.c`, `frame.c` and `face.c` with LVGL for the computer;
  `/usr/bin/python3 tools/sim/render.py` renders every demo screen of the bridge to `docs/screens/*.png` (used in the
  main README). `tools/sim/build/sim <c|n|l|p> <frame.json|update:state:pct> <out.ppm> <wait_ms> ...` renders frames
  by hand.
- `gen_sounds.py` (system Python, no extra packages): synthesises the warning sounds, the Bluetooth sounds and the
  volume blip into `design/sounds/*.wav`, 16 kHz mono 16 bit, as the board plays them (the firmware embeds these
  files). Each sound is layered from a few small instruments (FM bell, wooden tick, gliding tone, crackle) with an echo
  and a high-pass for the small speaker; the output is deterministic.
- `gen_fonts.sh` (needs `npx`, uses `lv_font_conv@1.5.2`): converts the fonts in `tools/fonts/` to LVGL fonts.
  Put these OFL fonts in `tools/fonts/` first (from Fontsource, e.g. `https://cdn.jsdelivr.net/npm/@fontsource/orbitron/files/`):
  `orbitron-latin-900-normal.woff`, `share-tech-mono-latin-400-normal.woff`, and
  `weathericons-regular-webfont.ttf` (https://erikflowers.github.io/weather-icons/). Their licences are next to them
  (`*-OFL.txt`). Orbitron lacks a few Latin-1 characters (· « » © Ø ...); those come from Share Tech Mono. Large
  Orbitron sizes hold digits only to save flash; a new weather icon must be added to `WI` here and to
  `WEATHER_ICONS` in `firmware/main/ui.c`.
