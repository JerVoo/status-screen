# Asset tools

- `gen_faces.py` (system Python with Pillow): rasterises `design/faces/*.svg` into white A8 images
  (270/150/116/104/60 px) in `firmware/main/assets/faces_*.c`, blocky pixel art, plus a small blurred glow per face.
  The board recolours them per mood. Accessories (`design/accessories/*.svg`) go the same way, with a glow of their own, into
  `acc_images_*`; the board draws them over the face in their own colour.
- `gen_termi.py` (system Python with python3-gi/Rsvg and python3-cairo, as GTK brings them): renders Termi from
  `design/termi/` into `firmware/main/assets/termi_*.c` (sizes of the screen designs: 270/212/150/145/116/103/67 px). Per
  size the body (`termi_body.svg`, with sticker edge and shadow) is one ARGB8888 image; per mood the face on his screen
  is an A8 mask that the board recolours lime, and the blue sweat drop a mask of its own. All are cropped to their
  pixels with their place in the square (`termi_image_t`). Mood names follow the bridge (`look_left`, ...).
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
  The Termi design uses Outfit (`outfit-latin-700/800-normal.woff`, `outfit_*`/`outfit7_*`) and Nunito Sans
  (`nunito-sans-latin-700/800-normal.woff`, `nunito_*`/`nunito7_*`) from Fontsource
  (`https://cdn.jsdelivr.net/fontsource/fonts/<family>@5/latin-<weight>-normal.woff`, saved under the name above), in
  the sizes of the screen designs (`design/screens`); Outfit 22, 30, 38, 46, 108 and 130 hold numbers only.
