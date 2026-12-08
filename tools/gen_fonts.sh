#!/usr/bin/env bash
# Generates the LVGL fonts for the firmware from Orbitron, Rajdhani and Weather Icons (all OFL).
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
# Cyberpunk theme: Orbitron (bold) for numbers, clock and titles, Rajdhani for the rest (medium, and bold: "b").
# Orbitron is wider and Rajdhani smaller than the fonts they replace, hence the sizes. Large Orbitron sizes hold
# digits only to save flash.
DIGITS="--symbols 0123456789:%°/-–.,kM"
ORB=orbitron-latin-700-normal.woff
RAJ=rajdhani-latin-500-normal.woff
RAJB=rajdhani-latin-700-normal.woff
# Orbitron lacks some Latin-1 characters (· « » © Ø ...): those come from Rajdhani Bold.
ORB_TEXT="0x20-0x5D,0x5F-0x7E,0xA0-0xA3,0xA8,0xAF-0xB0,0xB4,0xB6,0xB8,0xBF-0xCF,0xD1-0xD7,0xD9-0xDD,0xDF-0xEF,0xF1-0xF7,0xF9-0xFD,0xFF,0x2013-0x2014,0x2018-0x2019,0x201C-0x201D,0x2026,0x20AC"
ORB_FILL="0x5E,0xA5-0xA7,0xA9,0xAB,0xAE,0xB1,0xB7,0xBB,0xD0,0xD8,0xDE,0xF0,0xF8,0xFE"
ORB_WITH_FILL="-r $ORB_TEXT --font $FONTS/$RAJB -r $ORB_FILL"
conv orb_13 $ORB 13 "$DIGITS"
conv orb_17 $ORB 17 "$ORB_WITH_FILL"
conv orb_19 $ORB 19 "$DIGITS"
conv orb_22 $ORB 22 "$ORB_WITH_FILL"
conv orb_24 $ORB 24 "$ORB_WITH_FILL"
conv orb_29 $ORB 29 "$ORB_WITH_FILL"
conv orb_31 $ORB 31 "$DIGITS"
conv orb_40 $ORB 40 "$DIGITS"
conv orb_42 $ORB 42 "$DIGITS"
conv orb_45 $ORB 45 "$DIGITS"
conv orb_96 $ORB 96 "--symbols 0123456789:"
conv orb_118 $ORB 118 "--symbols 0123456789:"
conv rajb_13 $RAJB 13 "-r $TEXT"
conv rajb_14 $RAJB 14 "-r $TEXT"
conv raj_14 $RAJ 14 "-r $TEXT"
conv rajb_15 $RAJB 15 "-r $TEXT"
conv raj_15 $RAJ 15 "-r $TEXT"
conv raj_16 $RAJ 16 "-r $TEXT"
conv rajb_16 $RAJB 16 "-r $TEXT"
conv rajb_18 $RAJB 18 "-r $TEXT"
conv raj_19 $RAJ 19 "-r $TEXT"
conv raj_22 $RAJ 22 "-r $TEXT"
# Weather Icons codepoints (weather-icons.css): day-sunny F00D, night-clear F02E, day-cloudy F002,
# night-alt-cloudy F086, cloudy F013, fog F014, day-rain F008, rain F019, showers F01A, snow F01B,
# thunderstorm F01E, raindrop F078, strong-wind F050, umbrella F084. Keep in sync with WEATHER_ICONS in ui.c.
WI="-r 0xF00D,0xF02E,0xF002,0xF086,0xF013,0xF014,0xF008,0xF019,0xF01A,0xF01B,0xF01E,0xF078,0xF050,0xF084"
conv wi_16 weathericons-regular-webfont.ttf 16 "$WI"
conv wi_34 weathericons-regular-webfont.ttf 34 "$WI"
conv wi_52 weathericons-regular-webfont.ttf 52 "$WI"
echo "Fonts gegenereerd in $OUT"
