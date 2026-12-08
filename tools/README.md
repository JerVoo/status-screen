# Asset tools

- `gen_faces.py` (system Python with Pillow): rasterises `design/faces/*.svg` into white A8 images
  (270/150/116/104/60/30 px) in `firmware/main/assets/faces_*.c`. The board recolours them per mood.
- `gen_fonts.sh` (needs `npx`, uses `lv_font_conv@1.5.2`): converts the fonts in `tools/fonts/` to LVGL fonts.
  Put these OFL fonts in `tools/fonts/` first: `Aldrich-Regular.ttf`, `Andika-Regular.ttf`, `Andika-Bold.ttf`
  (Google Fonts) and `weathericons-regular-webfont.ttf` (https://erikflowers.github.io/weather-icons/).
  Their licences are next to them (`*-OFL.txt`). Large Aldrich sizes hold digits only to save flash; a new
  weather icon must be added to `WI` here and to `WEATHER_ICONS` in `firmware/main/ui.c`.
