#!/usr/bin/env bash
# Generates the LVGL fonts for the firmware from Outfit, Nunito Sans and Weather Icons (all OFL).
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
  sed -i -e 's/#include "lvgl\/lvgl.h"/#include "lvgl.h"/' -e "s#$FONTS/##g" -e "s#$OUT/##" "$OUT/$name.c"
}
# Weather Icons codepoints (weather-icons.css): day-sunny F00D, night-clear F02E, day-cloudy F002,
# night-alt-cloudy F086, cloudy F013, fog F014, day-rain F008, rain F019, showers F01A, snow F01B,
# thunderstorm F01E, raindrop F078, strong-wind F050, umbrella F084. Keep in sync with WEATHER_ICONS in ui.c.
WI="-r 0xF00D,0xF02E,0xF002,0xF086,0xF013,0xF014,0xF008,0xF019,0xF01A,0xF01B,0xF01E,0xF078,0xF050,0xF084"
conv wi_21 weathericons-regular-webfont.ttf 21 "$WI"
conv wi_34 weathericons-regular-webfont.ttf 34 "$WI"
conv wi_52 weathericons-regular-webfont.ttf 52 "$WI"
# Termi design: Outfit for time, headings and numbers, Nunito Sans for the rest, in the sizes of
# the screen designs. outfit_/nunito_ are weight 800, outfit7_/nunito7_ weight 700.
OUT8=outfit-latin-800-normal.woff
OUT7=outfit-latin-700-normal.woff
NUN8=nunito-sans-latin-800-normal.woff
NUN7=nunito-sans-latin-700-normal.woff
NUMBERS="--symbols 0123456789:%°/-–.,k"
for size in 13 18 20 26 32 34 36 40; do conv outfit_$size $OUT8 $size "-r $TEXT"; done
for size in 22 30 38 46 108 130; do conv outfit_$size $OUT8 $size "$NUMBERS"; done
for size in 15 24; do conv outfit7_$size $OUT7 $size "-r $TEXT"; done
for size in 11 12 13 14 16; do conv nunito_$size $NUN8 $size "-r $TEXT"; done
for size in 13 14 15 17 20; do conv nunito7_$size $NUN7 $size "-r $TEXT"; done
echo "Fonts gegenereerd in $OUT"
