#!/usr/bin/env bash
# Generates the LVGL fonts for the firmware from Aldrich, Andika and Weather Icons (all OFL).
# Fonts are expected in tools/fonts/ (see README). Output goes to firmware/main/assets/.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="$HERE/../firmware/main/assets"
FONTS="$HERE/fonts"
TEXT="0x20-0x7E,0xA0-0xFF,0x2013,0x2014,0x2018,0x2019,0x201C,0x201D,0x2026,0x20AC"
conv() {
  local name=$1 file=$2 size=$3 range=$4
  npx -y lv_font_conv@1.5.2 --no-compress --format lvgl --bpp 4 --size "$size" \
    --font "$FONTS/$file" $range --lv-include lvgl.h -o "$OUT/$name.c"
  sed -i -e 's/#include "lvgl\/lvgl.h"/#include "lvgl.h"/' -e "s#$FONTS/##" -e "s#$OUT/##" "$OUT/$name.c"
}
# Sizes as used in design/screens: Aldrich for large text and numbers, Andika (400/700) for the rest.
DIGITS="--symbols 0123456789:%°/-–.,kM"
conv ald_15 Aldrich-Regular.ttf 15 "$DIGITS"
conv ald_20 Aldrich-Regular.ttf 20 "-r $TEXT"
conv ald_22 Aldrich-Regular.ttf 22 "$DIGITS"
conv ald_26 Aldrich-Regular.ttf 26 "-r $TEXT"
conv ald_28 Aldrich-Regular.ttf 28 "-r $TEXT"
conv ald_34 Aldrich-Regular.ttf 34 "-r $TEXT"
conv ald_36 Aldrich-Regular.ttf 36 "$DIGITS"
conv ald_46 Aldrich-Regular.ttf 46 "$DIGITS"
conv ald_48 Aldrich-Regular.ttf 48 "$DIGITS"
conv ald_52 Aldrich-Regular.ttf 52 "$DIGITS"
conv ald_112 Aldrich-Regular.ttf 112 "--symbols 0123456789:"
conv ald_136 Aldrich-Regular.ttf 136 "--symbols 0123456789:"
conv and_11b Andika-Bold.ttf 11 "-r $TEXT"
conv and_12b Andika-Bold.ttf 12 "-r $TEXT"
conv and_12 Andika-Regular.ttf 12 "-r $TEXT"
conv and_13b Andika-Bold.ttf 13 "-r $TEXT"
conv and_13 Andika-Regular.ttf 13 "-r $TEXT"
conv and_14 Andika-Regular.ttf 14 "-r $TEXT"
conv and_14b Andika-Bold.ttf 14 "-r $TEXT"
conv and_15 Andika-Regular.ttf 15 "-r $TEXT"
conv and_16b Andika-Bold.ttf 16 "-r $TEXT"
conv and_17 Andika-Regular.ttf 17 "-r $TEXT"
conv and_20 Andika-Regular.ttf 20 "-r $TEXT"
# Weather Icons codepoints (weather-icons.css): day-sunny F00D, night-clear F02E, day-cloudy F002,
# night-alt-cloudy F086, cloudy F013, fog F014, day-rain F008, rain F019, showers F01A, snow F01B,
# thunderstorm F01E, raindrop F078, strong-wind F050, umbrella F084. Keep in sync with WEATHER_ICONS in ui.c.
WI="-r 0xF00D,0xF02E,0xF002,0xF086,0xF013,0xF014,0xF008,0xF019,0xF01A,0xF01B,0xF01E,0xF078,0xF050,0xF084"
conv wi_16 weathericons-regular-webfont.ttf 16 "$WI"
conv wi_34 weathericons-regular-webfont.ttf 34 "$WI"
conv wi_52 weathericons-regular-webfont.ttf 52 "$WI"
echo "Fonts gegenereerd in $OUT"
