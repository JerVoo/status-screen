#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "face.h"
#include "snake.h"

/* Cyberpunk fonts (tools/gen_fonts.sh): Orbitron Black (orb_) is digits-only at 13, 19 and from 31 up; Share Tech Mono (mono_). */
LV_FONT_DECLARE(orb_13);
LV_FONT_DECLARE(orb_17);
LV_FONT_DECLARE(orb_19);
LV_FONT_DECLARE(orb_22);
LV_FONT_DECLARE(orb_24);
LV_FONT_DECLARE(orb_29);
LV_FONT_DECLARE(orb_31);
LV_FONT_DECLARE(orb_40);
LV_FONT_DECLARE(orb_42);
LV_FONT_DECLARE(orb_45);
LV_FONT_DECLARE(orb_58);
LV_FONT_DECLARE(orb_96);
LV_FONT_DECLARE(orb_118);
LV_FONT_DECLARE(mono_11);
LV_FONT_DECLARE(mono_12);
LV_FONT_DECLARE(mono_12);
LV_FONT_DECLARE(mono_13);
LV_FONT_DECLARE(mono_13);
LV_FONT_DECLARE(mono_14);
LV_FONT_DECLARE(mono_14);
LV_FONT_DECLARE(mono_16);
LV_FONT_DECLARE(mono_16);
LV_FONT_DECLARE(mono_18);
LV_FONT_DECLARE(wi_16);
LV_FONT_DECLARE(wi_34);
LV_FONT_DECLARE(wi_52);

#define SCREEN_SIZE 480
#define PAD 20       /* dashboards */
#define PAD_WIDE 24  /* alerts, rest screens, connection */
#define BAR_H 20
#define BAR_BAND_GAP 4 /* black strip below the bar text */
#define TILE_RADIUS 2
#define HUD_CUT 14     /* the cut-off top-right corner of a tile */
#define HUD_BRACKET 22 /* length of the cyan corner bracket */

/* Cyberpunk neon palette (keep in step with the colours in bridge/bliep/screen.py) */
#define COLOR_WHITE 0xEAFBFF
#define COLOR_TILE 0x0B0716
#define COLOR_BORDER 0x2B1A4D
#define COLOR_LABEL 0x8E7FC0
#define COLOR_SECONDARY 0xC6C0EA
#define COLOR_DIM 0x5B4E86
#define COLOR_MUTED 0x6A5D96
#define COLOR_OFF 0x2E2450
#define COLOR_BLACK 0x000000
#define COLOR_IDLE 0x00F0FF
#define COLOR_REST_FACE 0x6FD6E2
#define COLOR_SLEEP 0x7B5CFF
#define COLOR_RED 0xFF2E63
#define COLOR_ORANGE 0xFF8A00
#define COLOR_YELLOW 0xF9F002
#define COLOR_GREEN 0x39FF88
#define COLOR_SKY 0x00F0FF
#define COLOR_BLUE 0x00C8FF
#define COLOR_MAGENTA 0xFF2A6D
#define COLOR_EVENT 0x4D7CFF /* appointments (same as EVENT in the bridge) */
#define COLOR_SUN 0xF9F002
#define COLOR_REST_SUN 0xB0A800
#define COLOR_TOAST_INK 0x001A20

#define TICK_MS 1000
#define LINK_GRACE_S 15
#define SWIPE_HOLD_MS 60000
#define WAKE_MS 60000
#define LONG_PRESS_MS 3000
#define MAX_AHEAD_MS 600000 /* no "next ..." moment is planned further ahead: one that is, is stale (wraparound) */
#define BLINK_MS 4000       /* Bliep blinks every 4 to 8 s */
#define ACT_START_MS 3000   /* first idle act this long after the rest or bored screen appears */
#define ACT_PAUSE_MS 20000  /* then one every 20 to 40 s */
#define STATIC_ALERT_EVERY_MS 5000 /* static on an alert every 5 to 11 s */
#define STATIC_ALERT_SPREAD_MS 6000
#define STATIC_IDLE_EVERY_MS 35000 /* on the dashboards every 35 to 75 s */
#define STATIC_IDLE_SPREAD_MS 40000
#define RING_STEP 16 /* breathing corner brackets change opacity in steps, not on every frame */
#define OVERLAY_W 360
#define OVERLAY_H 236
#define LIMIT_TRACK_W 200
#define BATTERY_FILL_W 56
#define SHIFT_EVERY_S 20
#define SHIFT_IDLE_S 5
#define STEP_MS 900
#define TOAST_MS 6000
#define VOLUME_SHOW_MS 1500 /* the volume bar after a button press */
#define VOLUME_CELL_W 22
#define VOLUME_CELL_H 14
#define NIGHT_BRIGHTNESS 3
#define REST_BRIGHTNESS_PCT 50
#define CAMERA_AGENDA_H 64 /* the next appointment at the bottom of the camera screen */
#define ATTENTION_BRIGHTNESS 100
#define PULSE_MS 600
#define PULSE_STEP_MS 40
#define BATTERY_LOW 20
#define BATTERY_CRITICAL 10
#define BATTERY_RESET 25
#define CARD_OPA 31 /* rgba(0,0,0,.12) */
#define CARD_CUT 10 /* cut corners of the black alert cards */
#define SLIDE_MS 260
#define STATIC_FRAME_MS 45 /* static noise redraws this often while a burst lasts */
#define STATIC_SPECKS 60     /* per strength step */
#define STATIC_BARS 4        /* idem */
#define STATIC_SWITCH_MS 260 /* burst on a screen change */
#define STATIC_ALERT_MS 600  /* burst on (and now and then during) an alert */
#define STATIC_IDLE_MS 350   /* burst now and then on the dashboards, also against burn-in */
/* Overview tiles that open a screen when tapped (x, y, w, h as in build_tile). */
#define CLOCK_Y 50 /* clock + weather tile on the overview */
#define CLOCK_H 120
#define WX_X (PAD + 250) /* its weather half: a tap opens the weather screen */
#define WX_Y CLOCK_Y
#define WX_W 190
#define WX_H CLOCK_H
#define WX_LINE_MAX 200 /* weather or lunch line under the temperature, right of the clock digits */
#define TILE_Y 182
#define TILE_W 140
#define TILE_H 96
#define BLIEP_Y 290 /* Bliep tile on the overview */
#define BLIEP_H 108
#define HAZARD_Y 414
#define HAZARD_H 12
#define HAZARD_STRIPE 12 /* black stripe width; yellow gap of the same width */
#define SEGMENTS 20 /* activity bar in the Bliep tile */
#define XP_W (SCREEN_SIZE - 2 * PAD - FACE_SIZE_TILE - 32) /* XP bar in the Bliep tile, under the text */
#define UPDATE_SEGMENTS 24
#define DEPLOY_SEGMENTS 30
#define GRID_STEP 24
#define CHROMA 2 /* px offset of the magenta and cyan ghosts behind big text */
#define RAIN_BAR_W 40
#define RAIN_BAR_H 50
#define RAIN_FULL 20 /* 2 mm in 15 minutes fills a bar */
#define LIMIT_URGENT 95

typedef enum {
    VIEW_CONNECT,
    VIEW_OVERVIEW,
    VIEW_SESSIONS,
    VIEW_USAGE,
    VIEW_ALERT,
    VIEW_REST,
    VIEW_BORED,
    VIEW_NIGHT,
    VIEW_MRS,
    VIEW_PIPES,
    VIEW_WEATHER,
    VIEW_UPDATE,
    VIEW_CAMERA,
    VIEW_SNAKE, /* hidden: five taps on the overview */
    VIEW_COUNT,
} view_t;

/* Swipes on the overview: right to left → sessions, left to right → MRs, top to bottom → usage
   (bottom to top shows the rest screen, see go_to_rest). */
static const struct {
    lv_dir_t swipe;
    view_t view;
} SWIPES[] = {{LV_DIR_LEFT, VIEW_SESSIONS}, {LV_DIR_RIGHT, VIEW_MRS}, {LV_DIR_BOTTOM, VIEW_USAGE}};

typedef struct {
    face_id_t mood;
    int8_t dx;
    int8_t dy;
    int8_t rotation; /* degrees */
    uint8_t grow;    /* percent above 100 */
} act_step_t;

/* Timing and moves from steps() in design/screens/Verveeld.dc.html */
static const act_step_t ACT_LOOK[] = {
    {FACE_IDLE, 0, 0, 0, 0}, {FACE_LOOK_LEFT, -12, 0, 0, 0}, {FACE_LOOK_RIGHT, 12, 0, 0, 0},
    {FACE_BLINK, 0, 0, 0, 0}, {FACE_IDLE, 0, 0, 0, 0},
};
static const act_step_t ACT_WHISTLE[] = {
    {FACE_WHISTLE, 0, -6, -5, 0}, {FACE_WHISTLE, 0, 0, 5, 0}, {FACE_WHISTLE, 0, -6, -5, 0}, {FACE_WHISTLE, 0, 0, 5, 0},
};
static const act_step_t ACT_BOUNCE[] = {
    {FACE_HAPPY, 0, -40, 0, 0}, {FACE_HAPPY, 0, 0, 0, 0}, {FACE_HAPPY, 0, -22, 0, 0}, {FACE_HAPPY, 0, 0, 0, 0},
};
static const act_step_t ACT_DOZE[] = {
    {FACE_YAWN, 0, 0, 0, 6}, {FACE_BLINK, 0, 0, 0, 0}, {FACE_SLEEP, 0, 0, 0, 0}, {FACE_SLEEP, 0, 0, 0, 0},
};

typedef struct {
    const char *name;
    const act_step_t *steps;
    int count;
} act_t;

static const act_t ACTS[] = {
    {"Bliep kijkt rond", ACT_LOOK, sizeof(ACT_LOOK) / sizeof(ACT_LOOK[0])},
    {"Bliep fluit een deuntje", ACT_WHISTLE, sizeof(ACT_WHISTLE) / sizeof(ACT_WHISTLE[0])},
    {"Bliep stuitert", ACT_BOUNCE, sizeof(ACT_BOUNCE) / sizeof(ACT_BOUNCE[0])},
    {"Bliep dut in", ACT_DOZE, sizeof(ACT_DOZE) / sizeof(ACT_DOZE[0])},
};
#define ACT_COUNT (int)(sizeof(ACTS) / sizeof(ACTS[0]))

/* Slow orbit of the whole stage so static content never sits still: burn-in protection. */
static const int8_t SHIFTS[][2] = {{3, 0}, {3, 2}, {2, 3}, {0, 3}, {-2, 3}, {-3, 2}, {-3, 0}, {-3, -2},
                                   {-2, -3}, {0, -3}, {2, -3}, {3, -2}};

/* Names as sent by the bridge, glyphs from Weather Icons (keep in sync with tools/gen_fonts.sh). */
static const struct {
    const char *name;
    const char *glyph;
} WEATHER_ICONS[] = {
    {"day-sunny", "\xEF\x80\x8D"},        /* U+F00D */
    {"night-clear", "\xEF\x80\xAE"},      /* U+F02E */
    {"day-cloudy", "\xEF\x80\x82"},       /* U+F002 */
    {"night-alt-cloudy", "\xEF\x82\x86"}, /* U+F086 */
    {"cloudy", "\xEF\x80\x93"},           /* U+F013 */
    {"fog", "\xEF\x80\x94"},              /* U+F014 */
    {"day-rain", "\xEF\x80\x88"},         /* U+F008 */
    {"rain", "\xEF\x80\x99"},             /* U+F019 */
    {"showers", "\xEF\x80\x9A"},          /* U+F01A */
    {"snow", "\xEF\x80\x9B"},             /* U+F01B */
    {"thunderstorm", "\xEF\x80\x9E"},     /* U+F01E */
};
#define GLYPH_RAINDROP "\xEF\x81\xB8" /* U+F078 */
#define GLYPH_WIND "\xEF\x81\x90"     /* U+F050 */
#define GLYPH_UMBRELLA "\xEF\x82\x84" /* U+F084 */

/* Confetti on "MR goedgekeurd": x, y, w, h, angle (design/screens/MRGoedgekeurd.dc.html); colour index into
 * {ink, white, yellow, sky}. */
static const struct {
    int16_t x, y;
    uint8_t w, h;
    int16_t angle;
    uint8_t color;
} CONFETTI[] = {
    {260, 117, 12, 4, -47, 0}, {301, 162, 10, 5, -41, 1}, {217, 45, 12, 4, -9, 2},  {434, 114, 10, 5, 42, 3},
    {256, 173, 7, 7, 8, 0},    {270, 84, 10, 5, 45, 1},   {267, 94, 10, 5, 60, 2},  {412, 106, 7, 7, 42, 3},
    {249, 82, 7, 7, -21, 0},   {360, 135, 12, 4, -49, 1}, {286, 139, 10, 5, 4, 2},  {245, 103, 7, 7, 0, 3},
    {222, 180, 7, 7, 47, 0},   {201, 114, 12, 4, 13, 1},
};
#define CONFETTI_COUNT (int)(sizeof(CONFETTI) / sizeof(CONFETTI[0]))
/* Warning tape on "pipeline gefaald": 260x26 at right -40 / top 96, rotated -35 degrees, stripes of 18 px. */
#define TAPE_LEN 260
#define TAPE_W 26
#define TAPE_STRIPE 18
#define TAPE_STRIPES (TAPE_LEN / (2 * TAPE_STRIPE) + 1)

/* Bar of square segments, drawn by one object instead of one object per segment (saves LVGL memory) */
typedef struct {
    lv_obj_t *obj;
    int count;
    int width;
    int gap;
    int lit;
    uint32_t color;
} segbar_t;

/* Big text with a magenta and a cyan ghost behind it: the chromatic look of the cyberpunk design */
typedef struct {
    lv_obj_t *box;
    lv_obj_t *red;
    lv_obj_t *cyan;
    lv_obj_t *main;
} chroma_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *accent;
    lv_obj_t *label;
    chroma_t value;
    lv_obj_t *text;
} tile_t;

typedef struct {
    lv_obj_t *row;
    lv_obj_t *dot;
    lv_obj_t *name;
    lv_obj_t *chip;
    lv_obj_t *tokens;
} agent_row_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *client;
    lv_obj_t *title;
    lv_obj_t *badge;
    agent_row_t agents[FRAME_AGENTS];
} session_card_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *big;
    lv_obj_t *small;
} alert_card_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *big;
    lv_obj_t *tag;
    lv_obj_t *badge;
    lv_obj_t *line;
} list_card_t;

typedef struct {
    lv_obj_t *col;
    lv_obj_t *time;
    lv_obj_t *icon;
    lv_obj_t *temp;
    lv_obj_t *chance;
} hour_col_t;

typedef struct {
    lv_obj_t *label;
    lv_obj_t *reset;
    lv_obj_t *pct;
    lv_obj_t *fill;
    lv_obj_t *track;
} usage_bar_t;

static struct {
    ui_callbacks_t cb;
    lv_obj_t *stage;
    lv_obj_t *views[VIEW_COUNT];

    /* status bar */
    lv_obj_t *bar_band; /* black strip behind the bar, so it reads on any screen colour */
    lv_obj_t *bar;
    lv_obj_t *bar_left;
    lv_obj_t *bar_live; /* "● LIVE" on the overview */
    lv_obj_t *bar_dot;
    lv_obj_t *bar_blocks; /* three blocks on alerts */
    lv_obj_t *bat_cells[5];
    lv_obj_t *bat_box; /* the cells, with a lightning bolt drawn through them while charging */
    lv_obj_t *bat_pct;
    uint32_t bat_fill; /* colour of the lit cells on this screen */
    int bat_step;      /* while charging: cells lit on top of the level, running up */

    /* overview */
    lv_obj_t *ov_date;
    chroma_t ov_clock;
    lv_obj_t *ov_wx_icon;
    lv_obj_t *ov_wx_temp;
    lv_obj_t *ov_wx_line;
    lv_obj_t *ov_lunch;
    segbar_t ov_activity;
    tile_t ov_tiles[3];
    lv_obj_t *ov_bliep;
    lv_obj_t *ov_deploy; /* a running deploy takes the middle row; an appointment then goes where Bliep was */
    lv_obj_t *ov_dp_title;
    chroma_t ov_dp_pct;
    segbar_t ov_dp_bar;
    lv_obj_t *ov_dp_line;
    lv_obj_t *ov_agenda; /* replaces the three tiles when an appointment is near */
    lv_obj_t *ov_ag_title;
    lv_obj_t *ov_ag_line;
    lv_obj_t *ov_ag_meet; /* a tap here opens the Meet, elsewhere on the tile dismisses the appointment */
    face_t *ov_face;
    lv_obj_t *ov_title;
    lv_obj_t *ov_name; /* "BLIEP.EXE // LVL 03" */
    lv_obj_t *ov_xp;   /* thin XP bar along the bottom of the Bliep tile */
    lv_obj_t *ov_sub;

    /* sessions */
    session_card_t ss_cards[FRAME_SESSIONS];
    lv_obj_t *ss_empty;
    lv_obj_t *ss_foot_left;
    lv_obj_t *ss_foot_right;

    /* MR and pipeline lists */
    list_card_t ls_cards[FRAME_LIST];
    lv_obj_t *ls_empty;
    lv_obj_t *ls_foot;

    /* weather */
    lv_obj_t *wx_icon;
    lv_obj_t *wx_temp;
    lv_obj_t *wx_text;
    lv_obj_t *wx_range;
    lv_obj_t *wx_sun;
    hour_col_t wx_hours[FRAME_HOURS];
    lv_obj_t *wx_rain[FRAME_RAIN];
    lv_obj_t *wx_note;

    /* usage */
    usage_bar_t us_bars[2];
    lv_obj_t *us_box;
    face_t *us_face;
    lv_obj_t *us_msg;

    /* alert */
    face_t *al_face;
    lv_obj_t *al_tag;
    lv_obj_t *al_ago;
    alert_card_t al_cards[FRAME_CARDS];
    lv_obj_t *al_foot_left;
    chroma_t al_chroma;
    lv_obj_t *al_button;
    lv_obj_t *al_button_text;
    lv_obj_t *al_deny; /* swipe hints on a permission prompt */
    lv_obj_t *al_deny_text;
    lv_obj_t *al_allow;
    lv_obj_t *al_allow_text;
    lv_obj_t *al_cursor;
    lv_obj_t *al_question; /* black box under the cards with what Claude asks */
    lv_obj_t *al_question_text;
    int al_question_lines;
    lv_obj_t *al_barcode;
    lv_obj_t *al_tape[TAPE_STRIPES];
    lv_obj_t *al_confetti[CONFETTI_COUNT];

    /* rest, bored, night */
    chroma_t rs_clock;
    lv_obj_t *rs_frame;
    lv_obj_t *rs_cursor;
    lv_obj_t *rs_date;
    lv_obj_t *rs_wx_icon;
    lv_obj_t *rs_wx_temp;
    lv_obj_t *rs_wx_text;
    lv_obj_t *rs_since;
    lv_obj_t *rs_act;
    face_t *rs_face;
    lv_obj_t *bd_clock;
    lv_obj_t *bd_act;
    face_t *bd_face;
    face_t *nt_face;
    lv_obj_t *cm_rec;
    lv_obj_t *cm_since;
    lv_obj_t *cm_hint;
    lv_obj_t *cm_agenda; /* the next appointment, when it is within 30 minutes */
    lv_obj_t *cm_ag_title;
    lv_obj_t *cm_ag_line;
    face_t *cm_face;

    /* connection */
    lv_obj_t *cn_ring;
    lv_obj_t *cn_rune;
    lv_obj_t *cn_title;
    lv_obj_t *cn_body;
    lv_obj_t *cn_chip;
    lv_obj_t *cn_rune_box;
    lv_obj_t *cn_ghosts[2]; /* magenta and cyan copies of the rune: the chromatic look */
    lv_point_precise_t cn_rune_pts[6]; /* the rune and its crack as the morph turns and shrinks them */
    lv_point_precise_t cn_crack_pts[5];
    lv_obj_t *cn_face_box;
    lv_obj_t *cn_crack;
    lv_obj_t *cn_badge;
    face_t *cn_face;
    int cn_mode; /* connect_mode_t shown, -1 = none yet */
    uint32_t celebrate_until;

    /* overlays */
    lv_obj_t *toast;
    lv_obj_t *toast_text;
    char toast_id[32];
    uint32_t toast_until;
    lv_obj_t *battery;
    lv_obj_t *battery_fill;
    lv_obj_t *battery_text;
    int battery_dismissed; /* threshold at which the low-battery card was tapped away, 0 = none */
    bool battery_demo_dismissed;
    int battery_sounded; /* threshold whose sound played (BATTERY_LOW, then BATTERY_CRITICAL), 0 = none */
    lv_obj_t *limit;
    lv_obj_t *limit_card;
    lv_obj_t *limit_fill;
    lv_obj_t *limit_title;
    lv_obj_t *limit_text;

    /* firmware update */
    lv_obj_t *up_title;
    segbar_t up_bar;
    chroma_t up_pct;
    lv_obj_t *up_note;
    face_t *up_face;
    bool updating;
    ui_update_t update_state;
    int update_pct;
    lv_timer_t *failed_timer;
    lv_timer_t *tick_timer;
    char limit_dismissed[96]; /* ack id of the limit card that was tapped away */
    char limit_sounded[96];   /* ack id of the limit card that already played its sound */
    char alert_sounded[96];   /* ack id of the alert that already played its sound */
    lv_obj_t *volume;
    lv_obj_t *volume_title;
    lv_obj_t *volume_cells[UI_VOLUME_STEPS];
    lv_timer_t *volume_timer;

    face_t *faces[2]; /* faces of the visible view, freed when it is replaced */
    int face_count;

    frame_t frame;
    ui_link_t link;
    uint32_t link_lost_at;
    uint32_t link_sound_at[2]; /* when the disconnected [0] and connected [1] sounds last played */
    board_battery_t bat;
    view_t view;
    int brightness;
    view_t swipe_view; /* VIEW_COUNT: no swipe active */
    lv_dir_t slide_from; /* side the next view slides in from, LV_DIR_NONE = no animation */
    uint32_t swipe_until;
    uint32_t wake_until;
    uint32_t press_start;
    bool long_press_done;
    int act;
    int act_step;
    face_t *act_face;
    uint32_t act_color;
    lv_timer_t *act_timer;
    uint32_t next_act_at;
    uint32_t next_blink_at;
    uint32_t next_shift_at;
    int shift_index;
    lv_timer_t *pulse_timer;
    uint32_t pulse_start;
    uint32_t pulse_length;
    char alert_ack[96];
    lv_obj_t *static_layer; /* noise over everything, drawn only during a burst */
    lv_timer_t *static_timer;
    uint32_t static_until;
    uint32_t next_static_at;
    uint32_t static_seed;
    int static_strength;
    int static_roll;
    snake_t snake;
    bool playing;              /* Snake: until game over, or an alert */
    lv_timer_t *snake_timer;
    uint32_t snake_over_until; /* game over shown until then, 0 = still playing */
    int snake_high;            /* -1 = not loaded yet */
    int secret_taps;
    uint32_t last_tap_at;
    lv_obj_t *sn_board;
    int food_glow; /* 0..LV_OPA_COVER: the pulse around the food */
    lv_obj_t *sn_over;
    lv_obj_t *sn_hint;
    bool resting;      /* rest screen chosen by a swipe up: until a tap, a swipe or a new alert */
    char rest_ack[96]; /* alert or limit card that was there already when the rest screen was chosen */
} ui;

/* --- helpers ------------------------------------------------------------------ */

static uint32_t now_ms(void)
{
    return lv_tick_get();
}

static bool passed(uint32_t moment)
{
    return (int32_t)(now_ms() - moment) >= 0;
}

/* A deadline (wake, swipe, celebration) runs until it passes; 0 = off. tick() turns passed ones off, so a
 * stale value never comes back after the 32-bit millisecond clock wraps around (49 days). */
static bool running(uint32_t until)
{
    return until != 0 && !passed(until);
}

static void expire(uint32_t *until)
{
    if (*until != 0 && passed(*until)) {
        *until = 0;
    }
}

/* A planned moment (blink, act, shift, static) is due once passed, or when it lies impossibly far ahead: a
 * moment that was not looked at for weeks reads as the future after the wraparound. */
static bool due(uint32_t moment)
{
    int32_t ahead = (int32_t)(moment - now_ms());
    return ahead <= 0 || ahead > MAX_AHEAD_MS;
}

static lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, "");
    return obj;
}

/* Upper-case tile label in HUD style: "CLAUDE//" */
static lv_obj_t *caps(lv_obj_t *parent, const char *text)
{
    lv_obj_t *obj = label(parent, &mono_12, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_label_set_text_fmt(obj, "%s//", text);
    return obj;
}

static void one_line(lv_obj_t *obj, int width)
{
    lv_obj_set_width(obj, width);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(lv_obj_get_style_text_font(obj, 0)));
}

/* One line as wide as its text, cut off with dots beyond max_width */
static void at_most(lv_obj_t *obj, int max_width)
{
    lv_obj_set_style_max_width(obj, max_width, 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(lv_obj_get_style_text_font(obj, 0)));
}

/* An animation that runs as long as its object exists */
static void loop_anim(lv_obj_t *obj, lv_anim_exec_xcb_t exec, int32_t from, int32_t to, uint32_t ms, bool reverse)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_exec_cb(&anim, exec);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, ms);
    if (reverse) {
        lv_anim_set_reverse_duration(&anim, ms);
    }
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);
}

static uintptr_t text_hash(const char *text)
{
    uint32_t hash = 2166136261u; /* FNV-1a */
    for (const char *c = text; *c != '\0'; c++) {
        hash = (hash ^ (uint8_t)*c) * 16777619u;
    }
    return hash;
}

/* Sets a label's text only when it changed; returns whether it did. Compared by a hash of the last text set (kept
 * in the label's user data): a label cut off with dots keeps the dots in its own text, so comparing with that would
 * set, lay out and redraw every long text on every render. */
static bool set_text(lv_obj_t *obj, const char *text)
{
    uintptr_t hash = text_hash(text);
    if ((uintptr_t)lv_obj_get_user_data(obj) == hash) {
        return false;
    }
    lv_obj_set_user_data(obj, (void *)hash);
    lv_label_set_text(obj, text);
    return true;
}

/* Setting a style redraws the object even when nothing changes: render() runs every second, so compare first. */
static void set_style_color(lv_obj_t *obj, lv_style_prop_t prop, uint32_t color)
{
    lv_style_value_t value = {.color = lv_color_hex(color)};
    if (!lv_color_eq(lv_obj_get_style_prop(obj, LV_PART_MAIN, prop).color, value.color)) {
        lv_obj_set_local_style_prop(obj, prop, value, LV_PART_MAIN);
    }
}

static void set_color(lv_obj_t *obj, uint32_t color)
{
    set_style_color(obj, LV_STYLE_TEXT_COLOR, color);
}

static void set_bg(lv_obj_t *obj, uint32_t color)
{
    set_style_color(obj, LV_STYLE_BG_COLOR, color);
}

static void set_border_color(lv_obj_t *obj, uint32_t color)
{
    set_style_color(obj, LV_STYLE_BORDER_COLOR, color);
}

static void set_line_color(lv_obj_t *obj, uint32_t color)
{
    set_style_color(obj, LV_STYLE_LINE_COLOR, color);
}

static void set_hidden(lv_obj_t *obj, bool hidden)
{
    if (lv_obj_is_hidden(obj) != hidden) {
        lv_obj_set_hidden(obj, hidden);
    }
}

static lv_obj_t *filled(lv_obj_t *parent, uint32_t color, int radius)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    set_bg(obj, color);
    lv_obj_set_style_radius(obj, radius, 0);
    return obj;
}

static lv_obj_t *dot(lv_obj_t *parent, int size)
{
    lv_obj_t *obj = filled(parent, COLOR_LABEL, size / 2);
    lv_obj_set_size(obj, size, size);
    return obj;
}

/* Dashboard tile: #0E0F12 with a 1 px #1D2026 border and radius 18 */
/* HUD look of every tile: a cut-off top-right corner, a cyan bracket top-left and a magenta tick bottom-right.
 * Drawn over the tile instead of made of extra objects: costs no LVGL memory per tile. */
static void hud_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target_obj(event);
    if (lv_obj_get_style_radius(obj, 0) > TILE_RADIUS) {
        return; /* round discs (connection screen) stay round */
    }
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);

    lv_draw_triangle_dsc_t cut;
    lv_draw_triangle_dsc_init(&cut);
    cut.color = lv_color_black();
    cut.opa = LV_OPA_COVER;
    cut.p[0] = (lv_point_precise_t){a.x2 - HUD_CUT, a.y1};
    cut.p[1] = (lv_point_precise_t){a.x2 + 1, a.y1};
    cut.p[2] = (lv_point_precise_t){a.x2 + 1, a.y1 + HUD_CUT + 1};
    lv_draw_triangle(layer, &cut);

    lv_draw_line_dsc_t edge;
    lv_draw_line_dsc_init(&edge);
    edge.color = lv_color_hex(COLOR_BORDER);
    edge.width = 1;
    edge.p1 = (lv_point_precise_t){a.x2 - HUD_CUT, a.y1};
    edge.p2 = (lv_point_precise_t){a.x2, a.y1 + HUD_CUT};
    lv_draw_line(layer, &edge);

    lv_draw_rect_dsc_t mark;
    lv_draw_rect_dsc_init(&mark);
    mark.bg_color = lv_color_hex(COLOR_SKY);
    lv_area_t across = {a.x1, a.y1, a.x1 + HUD_BRACKET, a.y1 + 1};
    lv_area_t down = {a.x1, a.y1, a.x1 + 1, a.y1 + HUD_BRACKET / 2};
    lv_draw_rect(layer, &mark, &across);
    lv_draw_rect(layer, &mark, &down);
    mark.bg_color = lv_color_hex(COLOR_MAGENTA);
    lv_area_t tick = {a.x2 - HUD_BRACKET / 2, a.y2 - 1, a.x2, a.y2};
    lv_draw_rect(layer, &mark, &tick);
}

static lv_obj_t *tile(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = filled(parent, COLOR_TILE, TILE_RADIUS);
    lv_obj_add_event_cb(obj, hud_draw, LV_EVENT_DRAW_POST, NULL);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    return obj;
}

static lv_obj_t *row(lv_obj_t *parent, int gap)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, gap, 0);
    return obj;
}

static lv_obj_t *column(lv_obj_t *parent, int gap)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(obj, gap, 0);
    return obj;
}

static lv_obj_t *line(lv_obj_t *parent, const lv_point_precise_t *points, int count, int width, uint32_t color)
{
    lv_obj_t *obj = lv_line_create(parent);
    lv_line_set_points(obj, points, count);
    lv_obj_set_style_line_width(obj, width, 0);
    lv_obj_set_style_line_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(obj, true, 0);
    lv_obj_set_clickable(obj, false);
    return obj;
}

/* --- cyberpunk details ----------------------------------------------------------------- */

/* Upper case for ASCII and Latin-1 letters in UTF-8 (é -> É): the design writes all short texts in capitals. */
static void to_upper(char *out, size_t size, const char *text)
{
    size_t i = 0;
    for (; text[i] != '\0' && i + 1 < size; i++) {
        unsigned char c = (unsigned char)text[i];
        bool latin = i > 0 && (unsigned char)text[i - 1] == 0xC3 && c >= 0xA0 && c <= 0xBE && c != 0xB7;
        out[i] = (char)((c >= 'a' && c <= 'z') || latin ? c - 0x20 : c);
    }
    out[i] = '\0';
}

static void set_upper(lv_obj_t *obj, const char *text)
{
    char upper[128];
    to_upper(upper, sizeof(upper), text);
    set_text(obj, upper);
}

static void chroma_create(chroma_t *c, lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    c->box = box(parent);
    lv_obj_set_size(c->box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    c->red = label(c->box, font, COLOR_MAGENTA);
    c->cyan = label(c->box, font, COLOR_SKY);
    lv_obj_set_pos(c->cyan, 2 * CHROMA, 0);
    c->main = label(c->box, font, color);
    lv_obj_set_pos(c->main, CHROMA, 0);
}

static void chroma_set(chroma_t *c, const char *text)
{
    char upper[64];
    to_upper(upper, sizeof(upper), text);
    set_text(c->red, upper);
    set_text(c->cyan, upper);
    set_text(c->main, upper);
}

static void segbar_draw(lv_event_t *event)
{
    const segbar_t *bar = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(bar->obj, &a);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    for (int i = 0; i < bar->count; i++) {
        int x = a.x1 + i * (bar->width + bar->gap);
        lv_area_t cell = {x, a.y1, x + bar->width - 1, a.y2};
        dsc.bg_color = lv_color_hex(i < bar->lit ? bar->color : COLOR_OFF);
        lv_draw_rect(layer, &dsc, &cell);
    }
}

static void segbar_create(segbar_t *bar, lv_obj_t *parent, int count, int width, int height, int gap)
{
    bar->obj = box(parent);
    bar->count = count;
    bar->width = width;
    bar->gap = gap;
    bar->lit = -1;
    lv_obj_set_size(bar->obj, count * (width + gap) - gap, height);
    lv_obj_add_event_cb(bar->obj, segbar_draw, LV_EVENT_DRAW_MAIN_END, bar);
}

static void segbar_set(segbar_t *bar, int lit, uint32_t color)
{
    if (lit == bar->lit && color == bar->color) {
        return;
    }
    bar->lit = lit;
    bar->color = color;
    lv_obj_invalidate(bar->obj);
}

/* The area being redrawn. _clip_area is LVGL-internal (set per object in lv_refr.c, 9.6), there is no getter:
 * check it again on an LVGL upgrade. */
static const lv_area_t *redraw_area(const lv_layer_t *layer)
{
    return &layer->_clip_area;
}

/* Every shape is a draw task: shapes outside the area being redrawn are skipped */
static bool in_redraw(const lv_layer_t *layer, int32_t x1, int32_t x2, int32_t y1, int32_t y2)
{
    const lv_area_t *clip = redraw_area(layer);
    return x2 >= clip->x1 && x1 <= clip->x2 && y2 >= clip->y1 && y1 <= clip->y2;
}

static void grid_line(lv_layer_t *layer, const lv_draw_rect_dsc_t *dsc, const lv_area_t *area)
{
    if (in_redraw(layer, area->x1, area->x2, area->y1, area->y2)) {
        lv_draw_rect(layer, dsc, area);
    }
}

/* Faint cyan grid behind the dashboards */
static void grid_draw(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(COLOR_SKY);
    dsc.bg_opa = 14;
    for (int i = GRID_STEP; i < SCREEN_SIZE; i += GRID_STEP) {
        grid_line(layer, &dsc, &(lv_area_t){0, i, SCREEN_SIZE - 1, i});
        grid_line(layer, &dsc, &(lv_area_t){i, 0, i, SCREEN_SIZE - 1});
    }
}

static void parallelogram(lv_layer_t *layer, lv_color_t color, int x, int y1, int y2, int width)
{
    int slant = y2 - y1;
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = color;
    dsc.p[0] = (lv_point_precise_t){x, y2};
    dsc.p[1] = (lv_point_precise_t){x + width, y2};
    dsc.p[2] = (lv_point_precise_t){x + width + slant, y1};
    lv_draw_triangle(layer, &dsc);
    dsc.p[1] = (lv_point_precise_t){x + slant, y1};
    lv_draw_triangle(layer, &dsc);
}

static void hazard_stripe(lv_layer_t *layer, int x, const lv_area_t *a)
{
    int slant = a->y2 - a->y1;
    if (in_redraw(layer, x, x + HAZARD_STRIPE + slant, a->y1, a->y2)) {
        parallelogram(layer, lv_color_black(), x, a->y1, a->y2, HAZARD_STRIPE);
    }
}

/* Yellow and black hazard stripes */
static void hazard_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    for (int x = a.x1 - (a.y2 - a.y1); x < a.x2; x += 2 * HAZARD_STRIPE) {
        hazard_stripe(layer, x, &a);
    }
}

/* A decorative barcode in the object's text colour */
static void barcode_draw(lv_event_t *event)
{
    static const uint8_t BARS[] = {2, 1, 3, 1, 1, 2, 1, 3, 2, 1, 1, 1, 3, 2, 1, 2, 1, 1, 3, 1, 2, 1, 1, 2, 3, 1};
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_obj_get_style_text_color(obj, 0);
    int x = a.x1;
    for (size_t i = 0; i < sizeof(BARS) && x < a.x2; i++) {
        bool bar = i % 2 == 0;
        int width = BARS[i] * 2;
        lv_area_t stripe = {x, a.y1, x + width - 1, a.y2};
        if (bar) {
            lv_draw_rect(layer, &dsc, &stripe);
        }
        x += width;
    }
}

/* Cut top-right and bottom-left corners in the colour behind the card: the black cards of the alerts */
static void card_cut_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_triangle_dsc_t cut;
    lv_draw_triangle_dsc_init(&cut);
    cut.color = lv_color_hex(ui.frame.alert.bg);
    cut.p[0] = (lv_point_precise_t){a.x2 - CARD_CUT, a.y1};
    cut.p[1] = (lv_point_precise_t){a.x2 + 1, a.y1};
    cut.p[2] = (lv_point_precise_t){a.x2 + 1, a.y1 + CARD_CUT + 1};
    lv_draw_triangle(layer, &cut);
    cut.p[0] = (lv_point_precise_t){a.x1, a.y2 - CARD_CUT};
    cut.p[1] = (lv_point_precise_t){a.x1, a.y2 + 1};
    cut.p[2] = (lv_point_precise_t){a.x1 + CARD_CUT + 1, a.y2 + 1};
    lv_draw_triangle(layer, &cut);
}

/* Only the visible view exists: the C6 has too little RAM to keep every screen built. Dark views get the grid. */
static lv_obj_t *view(uint32_t bg)
{
    lv_obj_t *obj = filled(ui.stage, bg, 0);
    lv_obj_set_size(obj, SCREEN_SIZE, SCREEN_SIZE);
    if (bg == 0x000000) {
        lv_obj_add_event_cb(obj, grid_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    }
    return obj;
}

/* Bliep wears today's accessory everywhere, on an alert in the alert's ink so it shows on the colour. An alert with
 * accessories of its own (Señor Code's sombrero and moustache) puts those on instead, in their own colours. */
_Static_assert(FRAME_ALERT_ACCS <= FACE_ACC_SLOTS, "an alert wears at most FACE_ACC_SLOTS accessories");

static bool searching(void);

static void wear(face_t *face)
{
    if (face == ui.cm_face) {
        face_wear(face, 0, "webcam", COLOR_RED);
        face_wear(face, 1, NULL, 0);
        return;
    }
    if (face == ui.cn_face && searching()) {
        face_wear(face, 0, "magnifier", COLOR_MAGENTA);
        face_wear(face, 1, NULL, 0);
        return;
    }
    bool alert = face == ui.al_face;
    if (alert && ui.frame.alert.acc_count > 0) {
        for (int slot = 0; slot < FACE_ACC_SLOTS; slot++) {
            const frame_acc_t *acc = slot < ui.frame.alert.acc_count ? &ui.frame.alert.accs[slot] : NULL;
            face_wear(face, slot, acc ? acc->name : NULL, acc ? acc->color : 0);
        }
        return;
    }
    face_wear(face, 0, ui.frame.overview.acc, alert ? ui.frame.alert.ink : ui.frame.overview.acc_color);
    face_wear(face, 1, NULL, 0);
}

static face_t *view_face(lv_obj_t *parent, int size)
{
    if (ui.face_count >= (int)(sizeof(ui.faces) / sizeof(ui.faces[0]))) {
        LV_LOG_ERROR("a view has at most two faces");
        abort(); /* a bug in a builder: a face that is not tracked would never be freed */
    }
    face_t *face = face_create(parent, size);
    wear(face);
    ui.faces[ui.face_count++] = face;
    return face;
}

static bool time_known(void)
{
    return time(NULL) > 1700000000;
}

static void format_clock(char *out, size_t size)
{
    if (!time_known()) {
        strlcpy(out, "--:--", size);
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    snprintf(out, size, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

static const char *weather_glyph(const char *name)
{
    for (size_t i = 0; i < sizeof(WEATHER_ICONS) / sizeof(WEATHER_ICONS[0]); i++) {
        if (strcmp(name, WEATHER_ICONS[i].name) == 0) {
            return WEATHER_ICONS[i].glyph;
        }
    }
    return NULL;
}

/* --- status bar --------------------------------------------------------------------- */

#define BAT_CELLS 5
#define BAT_CELL_W 5
#define BAT_CELL_H 11
#define BAT_CELL_GAP 3
#define BAT_RUN_MS 450 /* while charging one more cell lights up every so often */
#define BOLT_EDGE 4    /* px of dark edge around the bolt, so it reads over lit and dark cells */
#define BOLT_WIDTH 2

static void bolt_draw(lv_event_t *event);
static void bolt_room(lv_event_t *event);
static void battery_run(lv_timer_t *timer);

static void build_bar(void)
{
    ui.bar_band = filled(ui.stage, COLOR_BLACK, 0);
    lv_obj_set_width(ui.bar_band, SCREEN_SIZE);
    ui.bar = box(ui.stage);
    lv_obj_set_height(ui.bar, BAR_H);
    lv_obj_t *left = row(ui.bar, 8);
    lv_obj_align(left, LV_ALIGN_LEFT_MID, 0, 0);
    ui.bar_left = label(left, &mono_13, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.bar_left, 1, 0);
    ui.bar_live = row(left, 6);
    ui.bar_dot = dot(ui.bar_live, 8);
    lv_obj_t *live = label(ui.bar_live, &mono_13, COLOR_WHITE);
    lv_obj_set_style_text_letter_space(live, 1, 0);
    lv_label_set_text(live, "LIVE");
    ui.bar_blocks = row(left, 3);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *block = filled(ui.bar_blocks, COLOR_MAGENTA, 0);
        lv_obj_set_size(block, 7, 7);
    }

    lv_obj_t *right = row(ui.bar, 3);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
    ui.bat_box = row(right, BAT_CELL_GAP);
    lv_obj_add_event_cb(ui.bat_box, bolt_draw, LV_EVENT_DRAW_POST, NULL);
    lv_obj_add_event_cb(ui.bat_box, bolt_room, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    for (int i = 0; i < BAT_CELLS; i++) {
        ui.bat_cells[i] = filled(ui.bat_box, COLOR_MAGENTA, 0);
        lv_obj_set_size(ui.bat_cells[i], BAT_CELL_W, BAT_CELL_H);
    }
    ui.bat_pct = label(right, &mono_13, COLOR_LABEL);
    lv_obj_set_style_margin_left(ui.bat_pct, 5, 0);
    lv_timer_create(battery_run, BAT_RUN_MS, NULL);
}

/* Status bar: text on the left (the overview shows "● LIVE" after it, alerts three blocks), battery cells right. */
/* Charging: a yellow lightning bolt with a dark edge, drawn through the cells. */
static void bolt_draw(lv_event_t *event)
{
    if (!ui.bat.charging) {
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(event), &a);
    int cx = (a.x1 + a.x2) / 2;
    int cy = (a.y1 + a.y2) / 2;
    const lv_point_precise_t bolt[] = {{cx + 4, cy - 8}, {cx - 3, cy + 1}, {cx + 3, cy - 1}, {cx - 4, cy + 8}};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.round_start = true;
    line.round_end = true;
    for (int pass = 0; pass < 2; pass++) { /* the edge first, the bolt on top */
        line.color = lv_color_hex(pass == 0 ? 0x000000 : COLOR_YELLOW);
        line.width = pass == 0 ? BOLT_WIDTH + BOLT_EDGE : BOLT_WIDTH;
        for (int i = 0; i < 3; i++) {
            line.p1 = bolt[i];
            line.p2 = bolt[i + 1];
            lv_draw_line(lv_event_get_layer(event), &line);
        }
    }
}

/* The bolt reaches above and below the cells. */
static void bolt_room(lv_event_t *event)
{
    lv_event_set_ext_draw_size(event, BOLT_EDGE + 4);
}

/* All cells lit, but not full yet: the last one is still filling. */
static bool last_cell_filling(void)
{
    return (ui.bat.percent + 19) / 20 >= BAT_CELLS && ui.bat.percent < 100;
}

static void render_battery_cells(void)
{
    const board_battery_t *bat = &ui.bat;
    bool show = bat->present && bat->percent >= 0;
    set_hidden(ui.bat_pct, !show);
    int pct = bat->percent > 100 ? 100 : bat->percent;
    int lit = (pct + 19) / 20;
    uint32_t cell = pct < BATTERY_LOW ? COLOR_RED : bat->charging ? COLOR_SKY : ui.bat_fill;
    int shown = bat->charging ? lit + ui.bat_step : lit;
    if (bat->charging && last_cell_filling()) {
        shown = lit - ui.bat_step; /* the last cell blinks */
    }
    for (int i = 0; i < BAT_CELLS; i++) {
        set_hidden(ui.bat_cells[i], !show);
        set_bg(ui.bat_cells[i], i < shown ? cell : COLOR_OFF);
    }
    char pct_text[16];
    snprintf(pct_text, sizeof(pct_text), "%d%%", pct);
    set_text(ui.bat_pct, pct_text);
}

/* While charging the cells run up from the level to full, again and again; once all cells are lit the last one
 * blinks until the battery is full; 100 % stays still. */
static void battery_run(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    int lit = (ui.bat.percent + 19) / 20;
    int room = BAT_CELLS - (lit > BAT_CELLS ? BAT_CELLS : lit);
    if (last_cell_filling()) {
        room = 1; /* on and off */
    }
    int step = ui.bat.charging && room > 0 ? (ui.bat_step + 1) % (room + 1) : 0;
    if (step == ui.bat_step) {
        return;
    }
    ui.bat_step = step;
    render_battery_cells();
    lv_obj_invalidate(ui.bat_box); /* the bolt comes and goes with charging */
}

static void style_bar(int pad, uint32_t color, uint32_t fill, const char *text)
{
    lv_obj_set_height(ui.bar_band, pad + BAR_H + BAR_BAND_GAP);
    lv_obj_set_pos(ui.bar, pad, pad);
    lv_obj_set_width(ui.bar, SCREEN_SIZE - 2 * pad);
    set_upper(ui.bar_left, text);
    set_color(ui.bar_left, color);
    set_color(ui.bat_pct, color);
    set_hidden(ui.bar_live, ui.view != VIEW_OVERVIEW);
    set_hidden(ui.bar_blocks, ui.view != VIEW_ALERT);
    set_bg(ui.bar_dot, ui.link.connected ? COLOR_MAGENTA : COLOR_DIM);

    ui.bat_fill = fill;
    render_battery_cells();
}

/* --- overview ------------------------------------------------------------------------ */

/* Middle-row tile: a coloured bar on the left, "NAME//" in that colour, a big value and a line under it. */
static void build_tile(lv_obj_t *root, tile_t *t, int x, const char *name)
{
    t->root = tile(root, x, TILE_Y, TILE_W, TILE_H);
    t->accent = filled(t->root, COLOR_LABEL, 0);
    lv_obj_set_size(t->accent, 3, TILE_H - 2);
    lv_obj_t *inner = box(t->root);
    lv_obj_set_size(inner, TILE_W - 18, TILE_H - 22);
    lv_obj_set_pos(inner, 14, 10);
    t->label = caps(inner, name);
    chroma_create(&t->value, inner, &orb_31, COLOR_WHITE);
    lv_obj_set_pos(t->value.box, -CHROMA, 22);
    t->text = label(inner, &mono_12, COLOR_SECONDARY);
    one_line(t->text, TILE_W - 20);
    lv_obj_align(t->text, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

/* Meet button: green pill with dark text, on the agenda tile and (in the alert's colours) on the alert */
static lv_obj_t *pill(lv_obj_t *parent, uint32_t bg, uint32_t ink, const char *text, lv_obj_t **label_out)
{
    lv_obj_t *obj = filled(parent, bg, 0);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(obj, 18, 0);
    lv_obj_set_style_pad_ver(obj, 10, 0);
    lv_obj_t *text_label = label(obj, &mono_16, ink);
    lv_label_set_text(text_label, text);
    if (label_out != NULL) {
        *label_out = text_label;
    }
    return obj;
}

static void build_agenda_tile(lv_obj_t *root)
{
    ui.ov_agenda = tile(root, PAD, TILE_Y, SCREEN_SIZE - 2 * PAD, TILE_H);
    lv_obj_set_style_pad_hor(ui.ov_agenda, 16, 0);
    lv_obj_set_style_pad_ver(ui.ov_agenda, 12, 0);
    lv_obj_set_style_border_color(ui.ov_agenda, lv_color_hex(COLOR_EVENT), 0);
    caps(ui.ov_agenda, "VOLGENDE AFSPRAAK");
    ui.ov_ag_title = label(ui.ov_agenda, &orb_22, COLOR_WHITE);
    one_line(ui.ov_ag_title, 310);
    lv_obj_set_pos(ui.ov_ag_title, 0, 26);
    ui.ov_ag_line = label(ui.ov_agenda, &mono_14, COLOR_EVENT);
    one_line(ui.ov_ag_line, 310); /* clear of the Meet pill */
    lv_obj_align(ui.ov_ag_line, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    ui.ov_ag_meet = pill(ui.ov_agenda, COLOR_GREEN, 0x00200F, "Meet", NULL);
    lv_obj_align(ui.ov_ag_meet, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_hidden(ui.ov_agenda, true);
}

static void build_deploy_tile(lv_obj_t *root)
{
    ui.ov_deploy = tile(root, PAD, TILE_Y, SCREEN_SIZE - 2 * PAD, TILE_H);
    lv_obj_set_style_pad_hor(ui.ov_deploy, 16, 0);
    lv_obj_set_style_pad_ver(ui.ov_deploy, 10, 0);
    lv_obj_set_style_border_color(ui.ov_deploy, lv_color_hex(COLOR_YELLOW), 0);
    lv_obj_t *name = label(ui.ov_deploy, &mono_12, COLOR_YELLOW);
    lv_obj_set_style_text_letter_space(name, 1, 0);
    lv_label_set_text(name, "DEPLOY//PRODUCTION");
    ui.ov_dp_title = label(ui.ov_deploy, &orb_22, COLOR_WHITE);
    one_line(ui.ov_dp_title, 300);
    lv_obj_set_pos(ui.ov_dp_title, 0, 18);
    chroma_create(&ui.ov_dp_pct, ui.ov_deploy, &orb_31, COLOR_WHITE);
    lv_obj_align(ui.ov_dp_pct.box, LV_ALIGN_TOP_RIGHT, 0, 4);
    segbar_create(&ui.ov_dp_bar, ui.ov_deploy, DEPLOY_SEGMENTS, 11, 8, 2);
    lv_obj_set_pos(ui.ov_dp_bar.obj, 0, 50);
    ui.ov_dp_line = label(ui.ov_deploy, &mono_12, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.ov_dp_line, 1, 0);
    one_line(ui.ov_dp_line, SCREEN_SIZE - 2 * PAD - 32);
    lv_obj_align(ui.ov_dp_line, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_hidden(ui.ov_deploy, true);
}

static void build_overview(void)
{
    lv_obj_t *root = ui.views[VIEW_OVERVIEW] = view(0x000000);

    lv_obj_t *clock = tile(root, PAD, CLOCK_Y, SCREEN_SIZE - 2 * PAD, CLOCK_H);
    lv_obj_set_style_pad_hor(clock, 16, 0);
    lv_obj_set_style_pad_ver(clock, 12, 0);
    ui.ov_date = label(clock, &mono_13, COLOR_SKY);
    lv_obj_set_style_text_letter_space(ui.ov_date, 1, 0);
    chroma_create(&ui.ov_clock, clock, &orb_58, COLOR_WHITE);
    lv_obj_align(ui.ov_clock.box, LV_ALIGN_BOTTOM_LEFT, -CHROMA, 0);
    ui.ov_wx_icon = label(clock, &wi_34, COLOR_MAGENTA);
    lv_obj_align(ui.ov_wx_icon, LV_ALIGN_TOP_RIGHT, 0, -4);
    ui.ov_wx_temp = label(clock, &orb_29, COLOR_WHITE);
    lv_obj_align(ui.ov_wx_temp, LV_ALIGN_RIGHT_MID, 0, 10);
    ui.ov_wx_line = label(clock, &mono_12, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.ov_wx_line, 1, 0);
    at_most(ui.ov_wx_line, WX_LINE_MAX); /* a long lunch text must not run into the clock */
    lv_obj_align(ui.ov_wx_line, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    build_tile(root, &ui.ov_tiles[0], PAD, "CLAUDE");
    build_tile(root, &ui.ov_tiles[1], PAD + 150, "MR'S");
    build_tile(root, &ui.ov_tiles[2], PAD + 300, "PIPE");
    build_agenda_tile(root);
    build_deploy_tile(root);

    lv_obj_t *bliep = ui.ov_bliep = tile(root, PAD, BLIEP_Y, SCREEN_SIZE - 2 * PAD, BLIEP_H);
    lv_obj_set_style_border_color(bliep, lv_color_hex(0x1F6F80), 0);
    lv_obj_set_style_pad_all(bliep, 0, 0);
    ui.ov_face = view_face(bliep, FACE_SIZE_TILE);
    lv_obj_align(face_obj(ui.ov_face), LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *text = column(bliep, 5);
    lv_obj_align(text, LV_ALIGN_LEFT_MID, FACE_SIZE_TILE + 16, 0);
    lv_obj_t *name = ui.ov_name = label(text, &mono_12, COLOR_MAGENTA);
    lv_obj_set_style_text_letter_space(name, 1, 0);
    lv_label_set_text(name, "BLIEP.EXE // STATUS");
    lv_obj_t *xp_track = filled(bliep, COLOR_BORDER, 0);
    lv_obj_set_size(xp_track, XP_W, 3);
    lv_obj_align(xp_track, LV_ALIGN_BOTTOM_LEFT, FACE_SIZE_TILE + 16, -8);
    ui.ov_xp = filled(xp_track, COLOR_MAGENTA, 0);
    lv_obj_set_size(ui.ov_xp, 0, 3);
    ui.ov_title = label(text, &orb_22, COLOR_WHITE);
    one_line(ui.ov_title, 300);
    segbar_create(&ui.ov_activity, text, SEGMENTS, 11, 6, 3);
    ui.ov_sub = label(text, &mono_12, COLOR_LABEL);
    one_line(ui.ov_sub, 300);

    lv_obj_t *hazard = filled(root, COLOR_YELLOW, 0);
    lv_obj_set_size(hazard, SCREEN_SIZE - 2 * PAD, HAZARD_H);
    lv_obj_set_pos(hazard, PAD, HAZARD_Y);
    lv_obj_add_event_cb(hazard, hazard_draw, LV_EVENT_DRAW_MAIN_END, NULL);
}

/* "2" -> "02", as in the design; other values ("5/5", "–") stay as they are */
static void render_tile(tile_t *t, const frame_tile_t *data)
{
    char value[16];
    bool single = data->value[0] >= '0' && data->value[0] <= '9' && data->value[1] == '\0';
    snprintf(value, sizeof(value), single ? "0%s" : "%s", data->value);
    chroma_set(&t->value, value);
    set_upper(t->text, data->text);
    set_color(t->label, data->dot);
    set_bg(t->accent, data->dot);
}

static void render_weather(void)
{
    const char *glyph = ui.frame.weather.valid ? weather_glyph(ui.frame.weather.icon) : NULL;
    set_text(ui.ov_wx_icon, glyph != NULL ? glyph : "");
    char temp[16];
    snprintf(temp, sizeof(temp), "%02d°C", atoi(ui.frame.weather.temp));
    set_text(ui.ov_wx_temp, ui.frame.weather.valid ? temp : "--°C");
    char line[64];
    snprintf(line, sizeof(line), "REGEN %s · %s", ui.frame.weather.precip, ui.frame.weather.wind);
    /* Rain during lunch replaces the weather line, in rain blue. */
    bool lunch = ui.frame.weather.lunch[0] != '\0';
    set_upper(ui.ov_wx_line, lunch ? ui.frame.weather.lunch : ui.frame.weather.valid ? line : "");
    set_color(ui.ov_wx_line, lunch ? COLOR_BLUE : COLOR_LABEL);
}

/* "LOCAL_TIME // DI 08.12" */
static void render_date(void)
{
    static const char *const DAYS[] = {"ZO", "MA", "DI", "WO", "DO", "VR", "ZA"};
    if (!time_known()) {
        set_text(ui.ov_date, "LOCAL_TIME");
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char text[40];
    snprintf(text, sizeof(text), "LOCAL_TIME // %s %02d.%02d", DAYS[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1);
    set_text(ui.ov_date, text);
}

/* Activity bar under Bliep's status: a light that sweeps through the segments while Bliep is busy. */
static void segments_cb(void *obj, int32_t lit)
{
    segbar_set(&ui.ov_activity, lit, ui.frame.overview.color);
}

static void render_segments(bool busy)
{
    bool running = lv_anim_get(ui.ov_activity.obj, segments_cb) != NULL;
    if (busy == running) {
        return;
    }
    lv_anim_delete(ui.ov_activity.obj, segments_cb);
    if (!busy) {
        segments_cb(NULL, 0);
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.ov_activity.obj);
    lv_anim_set_exec_cb(&anim, segments_cb);
    lv_anim_set_values(&anim, 0, SEGMENTS);
    lv_anim_set_duration(&anim, 1600);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_repeat_delay(&anim, 300);
    lv_anim_start(&anim);
}

static void render_deploy_tile(void)
{
    char pct[8];
    char line[80];
    snprintf(pct, sizeof(pct), "%d%%", ui.frame.deploy.pct);
    chroma_set(&ui.ov_dp_pct, pct);
    snprintf(line, sizeof(line), "%s · %s", ui.frame.deploy.title, ui.frame.deploy.ref);
    set_upper(ui.ov_dp_title, line);
    snprintf(line, sizeof(line), "STAGE: %s // JOB: %s", ui.frame.deploy.stage, ui.frame.deploy.job);
    set_upper(ui.ov_dp_line, line);
    segbar_set(&ui.ov_dp_bar, ui.frame.deploy.pct * DEPLOY_SEGMENTS / 100, COLOR_YELLOW);
}

/* Middle row: the three status tiles, or a running deploy, or a near appointment. With both a deploy and an
 * appointment the appointment goes below the deploy, where Bliep's status was. */
static void render_middle_row(void)
{
    bool deploy = ui.frame.deploy.valid;
    bool near = ui.frame.agenda.valid;
    for (int i = 0; i < 3; i++) {
        set_hidden(ui.ov_tiles[i].root, deploy || near);
    }
    set_hidden(ui.ov_deploy, !deploy);
    set_hidden(ui.ov_bliep, deploy && near);
    set_hidden(ui.ov_agenda, !near);
    lv_obj_set_y(ui.ov_agenda, deploy ? BLIEP_Y : TILE_Y);
    if (deploy) {
        render_deploy_tile();
    }
    if (!near) {
        return;
    }
    char line[64];
    snprintf(line, sizeof(line), "%s · %s", ui.frame.agenda.when, ui.frame.agenda.in);
    set_upper(ui.ov_ag_title, ui.frame.agenda.title);
    set_text(ui.ov_ag_line, line);
    set_hidden(ui.ov_ag_meet, !ui.frame.agenda.meet);
}

/* Level next to Bliep's name, and the XP towards the next level as a thin bar. */
static void render_level(void)
{
    int level = ui.frame.overview.level;
    char name[32];
    snprintf(name, sizeof(name), level > 0 ? "BLIEP.EXE // LVL %02d" : "BLIEP.EXE // STATUS", level);
    set_text(ui.ov_name, name);
    int pct = ui.frame.overview.xp_pct < 0 ? 0 : ui.frame.overview.xp_pct > 100 ? 100 : ui.frame.overview.xp_pct;
    lv_obj_set_width(ui.ov_xp, level > 0 ? XP_W * pct / 100 : 0);
    set_hidden(lv_obj_get_parent(ui.ov_xp), level <= 0);
}

static void render_overview(void)
{
    char clock[8];
    format_clock(clock, sizeof(clock));
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, "SYS://BLIEP.NET");
    render_date();
    chroma_set(&ui.ov_clock, clock);
    render_weather();
    render_middle_row();
    if (!lv_obj_is_hidden(ui.ov_tiles[0].root)) {
        render_tile(&ui.ov_tiles[0], &ui.frame.overview.claude);
        render_tile(&ui.ov_tiles[1], &ui.frame.overview.mrs);
        render_tile(&ui.ov_tiles[2], &ui.frame.overview.pipes);
    }
    face_id_t mood = face_id_from_name(ui.frame.overview.mood);
    face_set(ui.ov_face, mood, ui.frame.overview.color);
    set_upper(ui.ov_title, ui.frame.overview.title);
    set_upper(ui.ov_sub, ui.frame.overview.sub);
    render_level();
    render_segments(mood == FACE_WORKING || mood == FACE_WAITING);
}

/* --- sessions ------------------------------------------------------------------------ */

static void build_agent_row(lv_obj_t *parent, agent_row_t *a)
{
    a->row = row(parent, 8);
    lv_obj_set_size(a->row, lv_pct(100), 20);
    a->dot = dot(a->row, 6);
    a->name = label(a->row, &mono_14, COLOR_WHITE);
    lv_obj_set_flex_grow(a->name, 1);
    lv_label_set_long_mode(a->name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(a->name, lv_font_get_line_height(&mono_14));
    a->chip = label(a->row, &mono_12, COLOR_BLUE);
    lv_obj_set_style_border_width(a->chip, 1, 0);
    lv_obj_set_style_radius(a->chip, 0, 0);
    lv_obj_set_style_pad_hor(a->chip, 6, 0);
    a->tokens = label(a->row, &orb_13, COLOR_WHITE);
    lv_obj_set_width(a->tokens, 52);
    lv_obj_set_style_text_align(a->tokens, LV_TEXT_ALIGN_RIGHT, 0);
}

/* Black badge with a coloured background, e.g. "WACHT" or "OPEN" */
static lv_obj_t *badge(lv_obj_t *parent)
{
    lv_obj_t *obj = label(parent, &mono_11, 0x000000);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_hor(obj, 7, 0);
    lv_obj_set_style_pad_ver(obj, 3, 0);
    return obj;
}

/* A card in the session or MR/pipeline list: a column with a head row of big text, grey text and a badge. */
static lv_obj_t *list_card(lv_obj_t *list, lv_obj_t **head)
{
    lv_obj_t *card = tile(list, 0, 0, SCREEN_SIZE - 2 * PAD, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 4, 0);
    lv_obj_set_style_pad_hor(card, 14, 0);
    lv_obj_set_style_pad_ver(card, 10, 0);
    *head = row(card, 8);
    lv_obj_set_size(*head, lv_pct(100), 24);
    return card;
}

/* The grey text next to the big one takes the rest of the row, cut off with dots */
static lv_obj_t *head_text(lv_obj_t *head)
{
    lv_obj_t *obj = label(head, &mono_14, COLOR_LABEL);
    lv_obj_set_flex_grow(obj, 1);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(&mono_14));
    return obj;
}

#define HEAD_BIG_MAX 220 /* client or MR title in a card head, so the badge always fits */

static void build_sessions(void)
{
    lv_obj_t *root = ui.views[VIEW_SESSIONS] = view(0x000000);
    lv_obj_t *list = column(root, 8);
    lv_obj_set_pos(list, PAD, PAD + BAR_H + 8);
    lv_obj_set_width(list, SCREEN_SIZE - 2 * PAD);
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        session_card_t *c = &ui.ss_cards[i];
        lv_obj_t *head;
        c->card = list_card(list, &head);
        c->client = label(head, &orb_17, COLOR_WHITE);
        at_most(c->client, HEAD_BIG_MAX);
        c->title = head_text(head);
        c->badge = badge(head);
        for (int j = 0; j < FRAME_AGENTS; j++) {
            build_agent_row(c->card, &c->agents[j]);
        }
    }
    ui.ss_empty = label(root, &mono_16, COLOR_LABEL);
    lv_label_set_text(ui.ss_empty, "Geen lopende sessies");
    lv_obj_align(ui.ss_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ss_foot_left = label(root, &mono_13, COLOR_LABEL);
    lv_obj_align(ui.ss_foot_left, LV_ALIGN_BOTTOM_LEFT, PAD, -PAD);
    ui.ss_foot_right = label(root, &mono_13, COLOR_LABEL);
    lv_obj_align(ui.ss_foot_right, LV_ALIGN_BOTTOM_RIGHT, -PAD, -PAD);
}

static void render_agent(agent_row_t *a, const frame_agent_t *data, uint32_t status)
{
    uint32_t text = data->running ? COLOR_WHITE : COLOR_MUTED;
    uint32_t chip = data->running ? data->model_color : COLOR_MUTED;
    set_bg(a->dot, data->running ? status : COLOR_OFF);
    set_text(a->name, data->name);
    set_color(a->name, text);
    set_hidden(a->chip, data->model[0] == '\0');
    set_text(a->chip, data->model);
    set_color(a->chip, chip);
    set_border_color(a->chip, chip);
    set_text(a->tokens, data->tokens);
    set_color(a->tokens, text);
}

static void render_sessions(void)
{
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, ui.frame.sessions.head);
    int count = ui.frame.sessions.count;
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        session_card_t *c = &ui.ss_cards[i];
        set_hidden(c->card, i >= count);
        if (i >= count) {
            continue;
        }
        const frame_session_t *s = &ui.frame.sessions.items[i];
        set_upper(c->client, s->client);
        set_text(c->title, s->title);
        set_text(c->badge, s->badge);
        set_bg(c->badge, s->badge_color);
        for (int j = 0; j < FRAME_AGENTS; j++) {
            set_hidden(c->agents[j].row, j >= s->agent_count);
            if (j < s->agent_count) {
                render_agent(&c->agents[j], &s->agents[j], s->badge_color);
            }
        }
    }
    set_hidden(ui.ss_empty, count > 0);
    set_text(ui.ss_foot_left, ui.frame.sessions.foot_left);
    set_text(ui.ss_foot_right, ui.frame.sessions.foot_right);
}

/* --- MR and pipeline lists ------------------------------------------------------------ */

static void build_list(view_t index)
{
    lv_obj_t *root = ui.views[index] = view(0x000000);
    lv_obj_t *list = column(root, 8);
    lv_obj_set_pos(list, PAD, PAD + BAR_H + 8);
    for (int i = 0; i < FRAME_LIST; i++) {
        list_card_t *c = &ui.ls_cards[i];
        lv_obj_t *head;
        c->card = list_card(list, &head);
        c->big = label(head, &orb_17, COLOR_WHITE);
        at_most(c->big, HEAD_BIG_MAX);
        c->tag = head_text(head);
        c->badge = badge(head);
        c->line = label(c->card, &mono_14, COLOR_SECONDARY);
        one_line(c->line, SCREEN_SIZE - 2 * PAD - 28);
    }
    ui.ls_empty = label(root, &mono_16, COLOR_LABEL);
    lv_obj_align(ui.ls_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ls_foot = label(root, &mono_13, COLOR_LABEL);
    lv_obj_align(ui.ls_foot, LV_ALIGN_BOTTOM_LEFT, PAD, -PAD);
}

static void build_mrs(void)
{
    build_list(VIEW_MRS);
}

static void build_pipes(void)
{
    build_list(VIEW_PIPES);
}

static void render_list(const frame_list_t *list, const char *empty)
{
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, list->head);
    for (int i = 0; i < FRAME_LIST; i++) {
        list_card_t *c = &ui.ls_cards[i];
        set_hidden(c->card, i >= list->count);
        if (i >= list->count) {
            continue;
        }
        const frame_row_t *r = &list->rows[i];
        set_upper(c->big, r->big);
        set_text(c->tag, r->tag);
        set_text(c->badge, r->badge);
        set_bg(c->badge, r->badge_color);
        set_text(c->line, r->line);
    }
    set_text(ui.ls_empty, empty);
    set_hidden(ui.ls_empty, list->count > 0);
    set_text(ui.ls_foot, list->foot);
}

/* --- weather ------------------------------------------------------------------------- */

static void build_hour(lv_obj_t *parent, hour_col_t *h)
{
    h->col = column(parent, 0);
    lv_obj_set_flex_align(h->col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    h->time = label(h->col, &mono_13, COLOR_LABEL);
    h->icon = label(h->col, &wi_34, COLOR_SECONDARY);
    h->temp = label(h->col, &orb_19, COLOR_WHITE);
    h->chance = label(h->col, &mono_12, COLOR_BLUE);
}

static void build_weather(void)
{
    lv_obj_t *root = ui.views[VIEW_WEATHER] = view(0x000000);

    lv_obj_t *now = tile(root, PAD, 50, SCREEN_SIZE - 2 * PAD, 118);
    lv_obj_set_style_pad_hor(now, 18, 0);
    lv_obj_t *big = row(now, 12);
    lv_obj_align(big, LV_ALIGN_LEFT_MID, 0, -6);
    ui.wx_icon = label(big, &wi_52, COLOR_SUN);
    ui.wx_temp = label(big, &orb_45, COLOR_WHITE);
    lv_obj_t *text = column(now, 4);
    lv_obj_align(text, LV_ALIGN_LEFT_MID, 196, 0);
    ui.wx_text = label(text, &mono_16, COLOR_WHITE);
    one_line(ui.wx_text, 206);
    ui.wx_range = label(text, &mono_14, COLOR_SECONDARY);
    one_line(ui.wx_range, 206);
    ui.wx_sun = label(text, &mono_14, COLOR_LABEL);
    one_line(ui.wx_sun, 206);

    lv_obj_t *hours = tile(root, PAD, 178, SCREEN_SIZE - 2 * PAD, 152);
    lv_obj_set_style_pad_hor(hours, 16, 0);
    lv_obj_set_style_pad_ver(hours, 10, 0);
    caps(hours, "KOMENDE UREN");
    lv_obj_t *strip = row(hours, 0);
    lv_obj_set_width(strip, lv_pct(100));
    lv_obj_set_flex_align(strip, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_align(strip, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    for (int i = 0; i < FRAME_HOURS; i++) {
        build_hour(strip, &ui.wx_hours[i]);
    }

    lv_obj_t *rain = tile(root, PAD, 340, SCREEN_SIZE - 2 * PAD, 116);
    lv_obj_set_style_pad_hor(rain, 18, 0);
    lv_obj_set_style_pad_ver(rain, 12, 0);
    caps(rain, "NEERSLAG 2 UUR");
    ui.wx_note = label(rain, &mono_13, COLOR_BLUE);
    lv_obj_align(ui.wx_note, LV_ALIGN_TOP_RIGHT, 0, -2);
    int gap = (SCREEN_SIZE - 2 * PAD - 36 - FRAME_RAIN * RAIN_BAR_W) / (FRAME_RAIN - 1);
    for (int i = 0; i < FRAME_RAIN; i++) {
        ui.wx_rain[i] = filled(rain, COLOR_BORDER, 4);
        lv_obj_set_width(ui.wx_rain[i], RAIN_BAR_W);
        lv_obj_align(ui.wx_rain[i], LV_ALIGN_BOTTOM_LEFT, i * (RAIN_BAR_W + gap), -18);
    }
    static const char *const MARKS[] = {"nu", "+1 u", "+2 u"};
    static const lv_align_t ALIGNS[] = {LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_MID, LV_ALIGN_BOTTOM_RIGHT};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *mark = label(rain, &mono_12, COLOR_LABEL);
        lv_label_set_text(mark, MARKS[i]);
        lv_obj_align(mark, ALIGNS[i], 0, 0);
    }
}

static void render_hour(hour_col_t *h, const frame_hour_t *data)
{
    const char *glyph = weather_glyph(data->icon);
    set_text(h->time, data->time);
    set_text(h->icon, glyph != NULL ? glyph : "");
    set_text(h->temp, data->temp);
    set_text(h->chance, data->chance);
}

static void render_weather_detail(void)
{
    const frame_weather_t *wx = &ui.frame.weather;
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, "WEER");
    const char *glyph = wx->valid ? weather_glyph(wx->icon) : NULL;
    set_text(ui.wx_icon, glyph != NULL ? glyph : "");
    set_text(ui.wx_temp, wx->valid ? wx->temp : "–");
    set_text(ui.wx_text, wx->valid ? wx->text : "Geen weerdata");
    char range[48];
    snprintf(range, sizeof(range), "%s · %s", wx->range, wx->wind);
    set_text(ui.wx_range, wx->valid ? range : "");
    set_text(ui.wx_sun, wx->sun);
    for (int i = 0; i < FRAME_HOURS; i++) {
        set_hidden(ui.wx_hours[i].col, i >= wx->hour_count);
        if (i < wx->hour_count) {
            render_hour(&ui.wx_hours[i], &wx->hours[i]);
        }
    }
    for (int i = 0; i < FRAME_RAIN; i++) {
        int value = i < wx->rain_count ? wx->rain[i] : 0;
        int height = (value > RAIN_FULL ? RAIN_FULL : value) * RAIN_BAR_H / RAIN_FULL;
        lv_obj_set_height(ui.wx_rain[i], height < 4 ? 4 : height);
        set_bg(ui.wx_rain[i], value > 0 ? COLOR_BLUE : COLOR_BORDER);
    }
    set_text(ui.wx_note, wx->note);
}

/* --- usage --------------------------------------------------------------------------- */

#define USAGE_TRACK_W (SCREEN_SIZE - 2 * PAD - 32)

static void build_usage_bar(lv_obj_t *root, usage_bar_t *b, int y, const char *name)
{
    lv_obj_t *card = tile(root, PAD, y, SCREEN_SIZE - 2 * PAD, 134);
    lv_obj_set_style_pad_hor(card, 16, 0);
    lv_obj_set_style_pad_top(card, 12, 0);
    b->label = caps(card, name);
    b->reset = label(card, &mono_13, COLOR_SECONDARY);
    lv_obj_align(b->reset, LV_ALIGN_TOP_RIGHT, 0, -2);
    b->pct = label(card, &orb_42, COLOR_WHITE);
    lv_obj_set_pos(b->pct, 0, 24);
    b->track = filled(card, COLOR_BORDER, 10);
    lv_obj_set_size(b->track, USAGE_TRACK_W, 20);
    lv_obj_set_pos(b->track, 0, 84);
    b->fill = filled(b->track, COLOR_BLUE, 10);
    lv_obj_set_height(b->fill, 20);
    lv_obj_t *marker = filled(card, COLOR_DIM, 1);
    lv_obj_set_size(marker, 2, 28);
    lv_obj_set_pos(marker, USAGE_TRACK_W * 80 / 100 - 1, 80);
}

static void build_usage(void)
{
    lv_obj_t *root = ui.views[VIEW_USAGE] = view(0x000000);
    build_usage_bar(root, &ui.us_bars[0], 50, "5-UURSVENSTER");
    build_usage_bar(root, &ui.us_bars[1], 194, "DEZE WEEK");
    ui.us_box = tile(root, PAD, 338, SCREEN_SIZE - 2 * PAD, 118);
    lv_obj_set_style_pad_hor(ui.us_box, 18, 0);
    lv_obj_set_flex_flow(ui.us_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui.us_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ui.us_box, 16, 0);
    ui.us_face = view_face(ui.us_box, FACE_SIZE_USAGE);
    ui.us_msg = label(ui.us_box, &mono_16, COLOR_SECONDARY);
    lv_obj_set_flex_grow(ui.us_msg, 1);
    lv_label_set_long_mode(ui.us_msg, LV_LABEL_LONG_MODE_WRAP);
}

static void render_bar(usage_bar_t *b, const frame_bar_t *data)
{
    char pct[8];
    snprintf(pct, sizeof(pct), data->pct >= 0 ? "%d%%" : "–", data->pct);
    set_text(b->pct, pct);
    set_text(b->reset, data->reset);
    set_color(b->reset, data->high ? COLOR_ORANGE : COLOR_SECONDARY);
    int value = data->pct < 0 ? 0 : data->pct > 100 ? 100 : data->pct;
    set_hidden(b->fill, value == 0);
    lv_obj_set_width(b->fill, value * USAGE_TRACK_W / 100 < 20 ? 20 : value * USAGE_TRACK_W / 100);
    set_bg(b->fill, data->high ? COLOR_ORANGE : COLOR_BLUE);
}

static void render_usage(void)
{
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, "CLAUDE USAGE");
    render_bar(&ui.us_bars[0], &ui.frame.usage.five);
    render_bar(&ui.us_bars[1], &ui.frame.usage.week);
    bool sweat = strcmp(ui.frame.usage.mood, "sweat") == 0;
    set_bg(ui.us_box, sweat ? 0x1F0D00 : COLOR_TILE);
    set_border_color(ui.us_box, sweat ? COLOR_ORANGE : COLOR_BORDER);
    face_set(ui.us_face, face_id_from_name(ui.frame.usage.mood), sweat ? COLOR_ORANGE : COLOR_IDLE);
    set_text(ui.us_msg, ui.frame.usage.msg);
    set_color(ui.us_msg, sweat ? 0xFFC680 : COLOR_SECONDARY);
}

/* --- alerts -------------------------------------------------------------------------- */

static lv_point_precise_t s_tape_points[TAPE_STRIPES][2];
static lv_point_precise_t s_confetti_points[CONFETTI_COUNT][2];

static void build_tape(lv_obj_t *root)
{
    /* Centre of the 260x26 box at right -40 / top 96, axis rotated -35 degrees (right end up). */
    const float cx = SCREEN_SIZE + 40 - TAPE_LEN / 2.0f;
    const float cy = 96 + TAPE_W / 2.0f;
    const float dx = cosf(-35.0f * (float)M_PI / 180.0f);
    const float dy = sinf(-35.0f * (float)M_PI / 180.0f);
    for (int i = 0; i < TAPE_STRIPES; i++) {
        float from = -TAPE_LEN / 2.0f + i * 2 * TAPE_STRIPE;
        float to = from + TAPE_STRIPE > TAPE_LEN / 2.0f ? TAPE_LEN / 2.0f : from + TAPE_STRIPE;
        s_tape_points[i][0] = (lv_point_precise_t){cx + dx * from, cy + dy * from};
        s_tape_points[i][1] = (lv_point_precise_t){cx + dx * to, cy + dy * to};
        ui.al_tape[i] = line(root, s_tape_points[i], 2, TAPE_W, 0x000000);
        lv_obj_set_style_line_rounded(ui.al_tape[i], false, 0);
        lv_obj_set_style_line_opa(ui.al_tape[i], 217, 0); /* .85 */
        lv_obj_move_to_index(ui.al_tape[i], 0);          /* behind the alert's content */
    }
}

static void fall_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_y((lv_obj_t *)obj, value, 0);
}

static void build_confetti(lv_obj_t *root)
{
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        float angle = CONFETTI[i].angle * (float)M_PI / 180.0f;
        float half = (CONFETTI[i].w - CONFETTI[i].h) / 2.0f + 0.5f;
        float cx = CONFETTI[i].x + CONFETTI[i].w / 2.0f;
        float cy = CONFETTI[i].y + CONFETTI[i].h / 2.0f;
        s_confetti_points[i][0] = (lv_point_precise_t){cx - cosf(angle) * half, cy - sinf(angle) * half};
        s_confetti_points[i][1] = (lv_point_precise_t){cx + cosf(angle) * half, cy + sinf(angle) * half};
        ui.al_confetti[i] = line(root, s_confetti_points[i], 2, CONFETTI[i].h, COLOR_WHITE);
        lv_obj_set_hidden(ui.al_confetti[i], true);
        lv_obj_move_to_index(ui.al_confetti[i], 0); /* behind the alert's content */
    }
}

/* Confetti drifts down slowly and starts again at the top. */
static void start_confetti(bool run)
{
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        lv_anim_delete(ui.al_confetti[i], fall_cb);
        lv_obj_set_style_translate_y(ui.al_confetti[i], 0, 0);
        if (!run) {
            continue;
        }
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, ui.al_confetti[i]);
        lv_anim_set_exec_cb(&anim, fall_cb);
        lv_anim_set_values(&anim, -40, 300);
        lv_anim_set_duration(&anim, 5200 + (i % 5) * 700);
        lv_anim_set_delay(&anim, (i * 370) % 2600);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&anim);
    }
}

/* Blinking "_": the animation ticks every frame, the cursor only changes twice a second */
static void cursor_cb(void *obj, int32_t value)
{
    lv_opa_t opa = value > 50 ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (lv_obj_get_style_text_opa((lv_obj_t *)obj, 0) != opa) {
        lv_obj_set_style_text_opa((lv_obj_t *)obj, opa, 0);
    }
}

static lv_obj_t *cursor(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *obj = label(parent, &mono_13, color);
    lv_label_set_text(obj, "_");
    loop_anim(obj, cursor_cb, 0, 100, 1000, false);
    return obj;
}

static void build_alert(void)
{
    lv_obj_t *root = ui.views[VIEW_ALERT] = view(COLOR_RED); /* tape and confetti: built when an alert needs them */

    /* Face + tag/title/time, then the cards: one column so long titles push the cards down. */
    lv_obj_t *content = column(root, 12);
    lv_obj_set_pos(content, PAD_WIDE, PAD_WIDE + BAR_H + 10);
    lv_obj_t *top = row(content, 10);
    ui.al_face = view_face(top, FACE_SIZE_ALERT);
    lv_obj_t *head = column(top, 6);
    ui.al_tag = label(head, &mono_12, COLOR_RED);
    lv_obj_set_style_text_letter_space(ui.al_tag, 1, 0);
    lv_obj_set_style_bg_opa(ui.al_tag, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(ui.al_tag, 6, 0);
    lv_obj_set_style_pad_ver(ui.al_tag, 3, 0);
    chroma_create(&ui.al_chroma, head, &orb_29, 0x000000);
    lv_obj_set_style_text_line_space(ui.al_chroma.red, -4, 0);
    lv_obj_set_style_text_line_space(ui.al_chroma.cyan, -4, 0);
    lv_obj_set_style_text_line_space(ui.al_chroma.main, -4, 0);
    ui.al_ago = label(head, &mono_13, 0x000000);

    lv_obj_t *cards = column(content, 8);
    for (int i = 0; i < FRAME_CARDS; i++) {
        alert_card_t *c = &ui.al_cards[i];
        c->card = filled(cards, 0x000000, 0);
        lv_obj_set_size(c->card, SCREEN_SIZE - 2 * PAD_WIDE - 8, 46);
        lv_obj_set_style_pad_hor(c->card, 14, 0);
        lv_obj_add_event_cb(c->card, card_cut_draw, LV_EVENT_DRAW_POST, NULL);
        c->big = label(c->card, &orb_22, COLOR_YELLOW);
        one_line(c->big, 260);
        lv_obj_align(c->big, LV_ALIGN_LEFT_MID, 0, 0);
        c->small = label(c->card, &mono_13, COLOR_SKY);
        lv_obj_set_style_text_align(c->small, LV_TEXT_ALIGN_RIGHT, 0);
        one_line(c->small, 136);
        lv_obj_align(c->small, LV_ALIGN_RIGHT_MID, 0, 0);
    }

    ui.al_question = filled(cards, 0x000000, 0);
    lv_obj_set_size(ui.al_question, SCREEN_SIZE - 2 * PAD_WIDE - 8, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(ui.al_question, 14, 0);
    lv_obj_set_style_pad_ver(ui.al_question, 10, 0);
    lv_obj_add_event_cb(ui.al_question, card_cut_draw, LV_EVENT_DRAW_POST, NULL);
    ui.al_question_text = label(ui.al_question, &mono_14, COLOR_WHITE);
    lv_obj_set_width(ui.al_question_text, SCREEN_SIZE - 2 * PAD_WIDE - 8 - 28);
    lv_label_set_long_mode(ui.al_question_text, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *side = filled(root, COLOR_MAGENTA, 0);
    lv_obj_set_size(side, 5, 100);
    lv_obj_set_pos(side, SCREEN_SIZE - 9, 110);

    lv_obj_t *foot = row(root, 0);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 6));
    ui.al_foot_left = label(foot, &mono_13, 0x000000);
    lv_obj_set_style_text_letter_space(ui.al_foot_left, 1, 0);
    ui.al_cursor = cursor(foot, 0x000000);
    ui.al_question_lines = -1;
    lv_obj_t *barcode = label(root, &mono_13, 0x000000);
    lv_obj_set_size(barcode, 92, 28);
    lv_obj_align(barcode, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
    lv_obj_add_event_cb(barcode, barcode_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    ui.al_barcode = barcode;
    ui.al_button = pill(root, 0x000000, COLOR_WHITE, "", &ui.al_button_text);
    lv_obj_align(ui.al_button, LV_ALIGN_BOTTOM_MID, 0, -(PAD_WIDE + 44));
    ui.al_deny = pill(root, 0x000000, COLOR_RED, "<< AFWIJZEN", &ui.al_deny_text);
    lv_obj_align(ui.al_deny, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 44));
    lv_obj_add_event_cb(ui.al_deny, card_cut_draw, LV_EVENT_DRAW_POST, NULL);
    ui.al_allow = pill(root, 0x000000, COLOR_GREEN, "TOESTAAN >>", &ui.al_allow_text);
    lv_obj_align(ui.al_allow, LV_ALIGN_BOTTOM_RIGHT, -(PAD_WIDE + 8), -(PAD_WIDE + 44)); /* in line with the cards */
    lv_obj_add_event_cb(ui.al_allow, card_cut_draw, LV_EVENT_DRAW_POST, NULL);
}

/* Lines of Claude's question that fit under 0..3 cards: above the footer, or above the allow/deny pills. */
static const int QUESTION_LINES[2][FRAME_CARDS + 1] = {{4, 4, 4, 2}, {4, 4, 3, 0}};

/* Claude's question under the cards; measured only when the text or the room changes (it lays out the screen). */
static void render_question(uint32_t ink)
{
    const char *question = ui.frame.alert.question;
    bool asks = ui.frame.alert.permission[0] != '\0';
    int lines = QUESTION_LINES[asks][ui.frame.alert.card_count];
    set_hidden(ui.al_question, question[0] == '\0' || lines == 0);
    if (question[0] == '\0' || lines == 0) {
        return;
    }
    set_bg(ui.al_question, ink);
    char text[208];
    snprintf(text, sizeof(text), "> %s", question);
    bool changed = set_text(ui.al_question_text, text);
    if (!changed && lines == ui.al_question_lines) {
        return;
    }
    ui.al_question_lines = lines;
    int line_height = lv_font_get_line_height(&mono_14);
    lv_label_set_long_mode(ui.al_question_text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(ui.al_question_text, LV_SIZE_CONTENT);
    lv_obj_update_layout(ui.al_question_text);
    if (lv_obj_get_height(ui.al_question_text) > lines * line_height) {
        lv_obj_set_height(ui.al_question_text, lines * line_height);
        lv_label_set_long_mode(ui.al_question_text, LV_LABEL_LONG_MODE_DOTS);
    }
}

/* Warning tape on a failed pipeline, confetti on good news; made the first time an alert asks for them. */
static void render_effects(uint32_t ink)
{
    lv_obj_t *root = ui.views[VIEW_ALERT];
    bool tape = strcmp(ui.frame.alert.effect, "tape") == 0;
    bool confetti = strcmp(ui.frame.alert.effect, "confetti") == 0;
    if (tape && ui.al_tape[0] == NULL) {
        build_tape(root);
    }
    if (confetti && ui.al_confetti[0] == NULL) {
        build_confetti(root);
    }
    for (int i = 0; ui.al_tape[0] != NULL && i < TAPE_STRIPES; i++) {
        set_hidden(ui.al_tape[i], !tape);
        set_line_color(ui.al_tape[i], ink);
    }
    if (ui.al_confetti[0] == NULL) {
        return;
    }
    const uint32_t colors[] = {ink, COLOR_WHITE, COLOR_YELLOW, COLOR_SKY};
    bool falling = lv_anim_get(ui.al_confetti[0], fall_cb) != NULL;
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        set_hidden(ui.al_confetti[i], !confetti);
        set_line_color(ui.al_confetti[i], colors[CONFETTI[i].color]);
    }
    if (confetti != falling) {
        start_confetti(confetti);
    }
}

static void render_alert(void)
{
    uint32_t bg = ui.frame.alert.bg;
    uint32_t ink = ui.frame.alert.ink;
    char clock[8];
    char head[24];
    format_clock(clock, sizeof(clock));
    snprintf(head, sizeof(head), "// ALERT %s", clock);
    style_bar(PAD_WIDE, bg, bg, head); /* the bar is black, so it takes the alert's bright colour */
    set_bg(ui.views[VIEW_ALERT], bg);
    face_set(ui.al_face, face_id_from_name(ui.frame.alert.mood), ui.frame.alert.face);
    wear(ui.al_face);
    set_upper(ui.al_tag, ui.frame.alert.tag);
    set_color(ui.al_tag, bg);
    set_bg(ui.al_tag, ink);
    chroma_set(&ui.al_chroma, ui.frame.alert.title);
    set_color(ui.al_chroma.main, ink);
    set_upper(ui.al_ago, ui.frame.alert.ago);
    set_color(ui.al_ago, ink);
    for (int i = 0; i < FRAME_CARDS; i++) {
        alert_card_t *c = &ui.al_cards[i];
        set_hidden(c->card, i >= ui.frame.alert.card_count);
        if (i >= ui.frame.alert.card_count) {
            continue;
        }
        set_upper(c->big, ui.frame.alert.cards[i].big);
        set_color(c->big, bg);
        set_bg(c->card, ink);
        set_text(c->small, ui.frame.alert.cards[i].small);
    }
    render_question(ink);
    char foot[64];
    snprintf(foot, sizeof(foot), "> %s", ui.frame.alert.foot_left);
    set_upper(ui.al_foot_left, foot);
    set_color(ui.al_foot_left, ink);
    set_color(ui.al_cursor, ink);
    set_color(ui.al_barcode, ink);
    bool asks = ui.frame.alert.permission[0] != '\0';
    set_hidden(ui.al_button, ui.frame.alert.button[0] == '\0' || asks);
    set_upper(ui.al_button_text, ui.frame.alert.button);
    set_color(ui.al_button_text, bg);
    set_bg(ui.al_button, ink);
    set_hidden(ui.al_deny, !asks);
    set_hidden(ui.al_allow, !asks);
    set_bg(ui.al_deny, ink);
    set_bg(ui.al_allow, ink);
    render_effects(ink);
}

/* --- rest, bored, night ---------------------------------------------------------------- */

static void ring_cb(void *obj, int32_t value);
static void brackets_draw(lv_event_t *event);

static void build_rest(void)
{
    lv_obj_t *root = ui.views[VIEW_REST] = view(0x000000);
    /* HUD frame with corner brackets around the clock; its border opacity breathes */
    ui.rs_frame = box(root);
    lv_obj_set_size(ui.rs_frame, SCREEN_SIZE - 2 * PAD_WIDE, 178);
    lv_obj_set_pos(ui.rs_frame, PAD_WIDE, 58);
    lv_obj_set_style_border_color(ui.rs_frame, lv_color_hex(COLOR_SKY), 0);
    lv_obj_add_event_cb(ui.rs_frame, brackets_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    loop_anim(ui.rs_frame, ring_cb, 60, 200, 2400, true);
    lv_obj_t *mode = label(ui.rs_frame, &mono_12, COLOR_MAGENTA);
    lv_obj_set_style_text_letter_space(mode, 2, 0);
    lv_label_set_text(mode, "STANDBY_MODE // IDLE");
    lv_obj_align(mode, LV_ALIGN_TOP_MID, 0, 14);
    chroma_create(&ui.rs_clock, ui.rs_frame, &orb_96, COLOR_IDLE);
    lv_obj_align(ui.rs_clock.box, LV_ALIGN_CENTER, 0, 0);
    ui.rs_date = label(ui.rs_frame, &mono_16, COLOR_SECONDARY);
    lv_obj_set_style_text_letter_space(ui.rs_date, 2, 0);
    lv_obj_align(ui.rs_date, LV_ALIGN_BOTTOM_MID, 0, -14);

    lv_obj_t *wx = row(root, 10);
    lv_obj_set_pos(wx, PAD_WIDE, 254);
    ui.rs_wx_icon = label(wx, &wi_34, COLOR_MAGENTA);
    ui.rs_wx_temp = label(wx, &orb_19, COLOR_WHITE);
    ui.rs_wx_text = label(wx, &mono_14, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.rs_wx_text, 1, 0);

    lv_obj_t *term = column(root, 5);
    lv_obj_align(term, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 6));
    ui.rs_since = label(term, &mono_13, COLOR_LABEL);
    lv_obj_t *quiet = label(term, &mono_13, COLOR_DIM);
    lv_label_set_text(quiet, "> GEEN SESSIES OF MELDINGEN");
    lv_obj_t *act = row(term, 0);
    ui.rs_act = label(act, &mono_13, COLOR_SKY);
    ui.rs_cursor = cursor(act, COLOR_SKY);
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_text_letter_space(lv_obj_get_child(term, i), 1, 0);
    }
    ui.rs_face = view_face(root, FACE_SIZE_REST);
    lv_obj_align(face_obj(ui.rs_face), LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE + 6, -PAD_WIDE + 6);
}

static void build_bored(void)
{
    lv_obj_t *root = ui.views[VIEW_BORED] = view(0x000000);
    ui.bd_clock = label(root, &orb_118, 0x1E1538);
    lv_obj_set_style_text_letter_space(ui.bd_clock, -2, 0);
    lv_obj_align(ui.bd_clock, LV_ALIGN_TOP_MID, 0, 160);
    ui.bd_face = view_face(root, FACE_SIZE_BORED);
    lv_obj_align(face_obj(ui.bd_face), LV_ALIGN_CENTER, 0, 4);
    ui.bd_act = label(root, &mono_13, COLOR_LABEL);
    lv_obj_align(ui.bd_act, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -PAD_WIDE);
    lv_obj_t *hint = label(root, &mono_13, COLOR_DIM);
    lv_label_set_text(hint, "tik om wakker te maken");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
}

/* The webcam is on: Bliep wears one too, with a blinking REC light, until the camera goes off. */
static void rec_cb(void *obj, int32_t value)
{
    lv_opa_t opa = value > 50 ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (lv_obj_get_style_bg_opa((lv_obj_t *)obj, 0) != opa) {
        lv_obj_set_style_bg_opa((lv_obj_t *)obj, opa, 0);
    }
}

static void build_camera_agenda(lv_obj_t *root)
{
    ui.cm_agenda = tile(root, PAD, SCREEN_SIZE - PAD - CAMERA_AGENDA_H, SCREEN_SIZE - 2 * PAD, CAMERA_AGENDA_H);
    lv_obj_set_style_pad_hor(ui.cm_agenda, 16, 0);
    lv_obj_set_style_pad_ver(ui.cm_agenda, 10, 0);
    lv_obj_set_style_border_color(ui.cm_agenda, lv_color_hex(COLOR_EVENT), 0);
    caps(ui.cm_agenda, "VOLGENDE AFSPRAAK");
    ui.cm_ag_line = label(ui.cm_agenda, &mono_14, COLOR_EVENT);
    lv_obj_align(ui.cm_ag_line, LV_ALIGN_TOP_RIGHT, 0, -2);
    ui.cm_ag_title = label(ui.cm_agenda, &orb_22, COLOR_WHITE);
    at_most(ui.cm_ag_title, SCREEN_SIZE - 2 * PAD - 32);
    lv_obj_align(ui.cm_ag_title, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_hidden(ui.cm_agenda, true);
}

static void build_camera(void)
{
    lv_obj_t *root = ui.views[VIEW_CAMERA] = view(0x000000);
    ui.cm_face = view_face(root, FACE_SIZE_BORED);
    lv_obj_align(face_obj(ui.cm_face), LV_ALIGN_CENTER, 0, 4);
    ui.cm_rec = dot(root, 12);
    set_bg(ui.cm_rec, COLOR_RED);
    loop_anim(ui.cm_rec, rec_cb, 0, 100, 1000, false);
    ui.cm_since = label(root, &mono_13, COLOR_LABEL);
    ui.cm_hint = label(root, &mono_13, COLOR_DIM);
    lv_label_set_text(ui.cm_hint, "tik voor overzicht");
    lv_obj_align(ui.cm_hint, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
    build_camera_agenda(root);
}

/* With an appointment near, it takes the bottom and the REC line moves up above it. */
static void render_camera_agenda(void)
{
    bool near = ui.frame.agenda.valid;
    int bottom = near ? -PAD - CAMERA_AGENDA_H - 12 : -PAD_WIDE;
    lv_obj_align(ui.cm_rec, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, bottom - 2);
    lv_obj_align(ui.cm_since, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE + 20, bottom);
    set_hidden(ui.cm_hint, near);
    set_hidden(ui.cm_agenda, !near);
    if (!near) {
        return;
    }
    char line[64];
    snprintf(line, sizeof(line), "%s · %s", ui.frame.agenda.when, ui.frame.agenda.in);
    set_upper(ui.cm_ag_title, ui.frame.agenda.title);
    set_text(ui.cm_ag_line, line);
}

static void render_camera(void)
{
    char since[40];
    style_bar(PAD_WIDE, COLOR_RED, COLOR_DIM, "CAMERA//LIVE"); /* a red battery would read as an empty one */
    snprintf(since, sizeof(since), "REC · CAMERA AAN SINDS %s", ui.frame.camera_since);
    set_text(ui.cm_since, since);
    render_camera_agenda();
    face_set(ui.cm_face, FACE_IDLE, COLOR_IDLE);
    wear(ui.cm_face); /* view_face put on today's accessory before ui.cm_face pointed at it */
}

/* --- snake (hidden: five taps on the overview) ------------------------------------------ */

static void render(void);
static void send(const char *json);

#define SNAKE_TAPS 5
#define SNAKE_TAP_GAP_MS 600 /* taps further apart start counting again */
#define SNAKE_CELL 20
#define SNAKE_GAP 2         /* between the cells: each one stays a block of its own */
#define SNAKE_BORDER 1      /* the tile's border around the board */
#define SNAKE_FOOD_RADIUS 4
#define SNAKE_BODY_RADIUS 2
#define SNAKE_OVER_Y (-10)  /* "GAME OVER", and the hint below it */
#define SNAKE_HINT_Y 36
#define SNAKE_BOARD_Y 58
#define SNAKE_OVER_MS 4000  /* game over, then back to the overview unless tapped */
#define SNAKE_TAIL_OPA 40   /* the tail fades to this */
#define SNAKE_CYCLE_MS 6000 /* once through all colours of the snake */
#define SNAKE_HEAD_TINT 110 /* of 255: how much white lightens the head */
#define FOOD_PULSE_MS 700   /* the glow around the food swells and fades in this */
#define FOOD_GLOW_RINGS 3   /* soft rings around the food */
#define FOOD_RING_MIN 2     /* px between the rings at the smallest of the pulse */
#define FOOD_RING_GROW 3    /* px more at its largest */
#define FOOD_RING_OPA 70    /* of the innermost ring at the largest; outer rings are fainter */
#define BONUS_BLINK_MS 2000 /* a bonus blinks this long before it is gone */
#define BONUS_BLINK_EVERY 250

static lv_area_t cell_area(const lv_area_t *board, snake_cell_t cell)
{
    int x = board->x1 + SNAKE_BORDER + cell.x * SNAKE_CELL + SNAKE_GAP / 2;
    int y = board->y1 + SNAKE_BORDER + cell.y * SNAKE_CELL + SNAKE_GAP / 2;
    return (lv_area_t){x, y, x + SNAKE_CELL - SNAKE_GAP - 1, y + SNAKE_CELL - SNAKE_GAP - 1};
}

static void draw_cell(lv_layer_t *layer, const lv_area_t *board, snake_cell_t cell, lv_draw_rect_dsc_t *dsc)
{
    lv_area_t area = cell_area(board, cell);
    lv_draw_rect(layer, dsc, &area);
}

static void invalidate_food(lv_obj_t *board_obj, const lv_area_t *board, snake_cell_t cell)
{
    if (!snake_on_board(cell)) {
        return;
    }
    lv_area_t area = cell_area(board, cell);
    int reach = FOOD_GLOW_RINGS * (FOOD_RING_MIN + FOOD_RING_GROW) + 1;
    lv_area_increase(&area, reach, reach);
    lv_obj_invalidate_area(board_obj, &area);
}

/* Only the food, the bonus and their glow are drawn again for the pulse, not the whole board. */
static void food_glow_cb(void *obj, int32_t value)
{
    ui.food_glow = value;
    lv_area_t board;
    lv_obj_get_coords((lv_obj_t *)obj, &board);
    invalidate_food((lv_obj_t *)obj, &board, ui.snake.food);
    if (ui.snake.bonus_on) {
        invalidate_food((lv_obj_t *)obj, &board, ui.snake.bonus);
    }
}

/* The whole snake slowly runs through the palette, blending from one colour into the next (the food keeps magenta). */
static lv_color_t snake_color(void)
{
    static const uint32_t COLORS[] = {COLOR_SKY, COLOR_EVENT, COLOR_GREEN, COLOR_YELLOW, COLOR_ORANGE};
    const int count = sizeof(COLORS) / sizeof(COLORS[0]);
    uint32_t at = now_ms() % SNAKE_CYCLE_MS * (uint32_t)count; /* in colours, times SNAKE_CYCLE_MS */
    int from = (int)(at / SNAKE_CYCLE_MS);
    lv_opa_t mix = (lv_opa_t)(at % SNAKE_CYCLE_MS * LV_OPA_COVER / SNAKE_CYCLE_MS);
    return lv_color_mix(lv_color_hex(COLORS[(from + 1) % count]), lv_color_hex(COLORS[from]), mix);
}

/* Food with a pulsing glow: rings that swell and brighten, fainter further out. */
static void draw_food(lv_layer_t *layer, const lv_area_t *board, snake_cell_t cell, uint32_t color)
{
    if (!snake_on_board(cell)) {
        return; /* no room left for it */
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(color);
    lv_area_t food = cell_area(board, cell);
    int step = FOOD_RING_MIN + FOOD_RING_GROW * ui.food_glow / LV_OPA_COVER;
    for (int ring = FOOD_GLOW_RINGS; ring > 0; ring--) {
        lv_area_t area = food;
        lv_area_increase(&area, ring * step, ring * step);
        dsc.radius = SNAKE_FOOD_RADIUS + ring * step;
        dsc.bg_opa = (lv_opa_t)((LV_OPA_20 + (FOOD_RING_OPA - LV_OPA_20) * ui.food_glow / LV_OPA_COVER) / ring);
        lv_draw_rect(layer, &dsc, &area);
    }
    dsc.radius = SNAKE_FOOD_RADIUS;
    dsc.bg_opa = LV_OPA_COVER;
    lv_draw_rect(layer, &dsc, &food);
}

/* The bonus blinks in its last seconds: catch it now. */
static bool bonus_visible(void)
{
    if (!ui.snake.bonus_on) {
        return false;
    }
    int32_t left = (int32_t)(ui.snake.bonus_until - now_ms());
    return left > BONUS_BLINK_MS || left / BONUS_BLINK_EVERY % 2 == 0;
}

/* Drawn over the board instead of made of objects: up to 400 cells cost no LVGL memory. */
static void snake_draw(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t board;
    lv_obj_get_coords(lv_event_get_target_obj(event), &board);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    draw_food(layer, &board, ui.snake.food, COLOR_MAGENTA);
    if (bonus_visible()) {
        draw_food(layer, &board, ui.snake.bonus, COLOR_YELLOW);
    }
    dsc.radius = SNAKE_BODY_RADIUS;
    lv_color_t color = ui.snake.alive ? snake_color() : lv_color_hex(COLOR_RED);
    dsc.bg_color = color;
    int length = ui.snake.length;
    for (int i = length - 1; i > 0; i--) { /* head last: on top; less intense towards the tail */
        dsc.bg_opa = (lv_opa_t)(LV_OPA_COVER - (LV_OPA_COVER - SNAKE_TAIL_OPA) * i / length);
        draw_cell(layer, &board, snake_at(&ui.snake, i), &dsc);
    }
    dsc.bg_color = lv_color_mix(lv_color_white(), color, SNAKE_HEAD_TINT);
    dsc.bg_opa = LV_OPA_COVER;
    draw_cell(layer, &board, snake_at(&ui.snake, 0), &dsc);
}

static void build_snake(void)
{
    lv_obj_t *root = ui.views[VIEW_SNAKE] = view(0x000000);
    int size = SNAKE_COLS * SNAKE_CELL + 2 * SNAKE_BORDER;
    ui.sn_board = tile(root, (SCREEN_SIZE - size) / 2, SNAKE_BOARD_Y, size, size);
    lv_obj_add_event_cb(ui.sn_board, snake_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    loop_anim(ui.sn_board, food_glow_cb, 0, LV_OPA_COVER, FOOD_PULSE_MS, true);
    ui.sn_over = label(root, &orb_29, COLOR_RED);
    lv_label_set_text(ui.sn_over, "GAME OVER");
    lv_obj_align(ui.sn_over, LV_ALIGN_CENTER, 0, SNAKE_OVER_Y);
    ui.sn_hint = label(root, &mono_14, COLOR_WHITE);
    lv_label_set_text(ui.sn_hint, "> TIK VOOR NOG EEN POTJE_");
    lv_obj_align(ui.sn_hint, LV_ALIGN_CENTER, 0, SNAKE_HINT_Y);
}

static void render_snake(void)
{
    char text[40];
    snprintf(text, sizeof(text), "SNAKE//%d · HI %d", ui.snake.score, ui.snake_high);
    style_bar(PAD, COLOR_SKY, COLOR_MAGENTA, text);
    set_hidden(ui.sn_over, ui.snake.alive);
    set_hidden(ui.sn_hint, ui.snake.alive);
}

static void record_high(void)
{
    if (ui.snake.score <= ui.snake_high) {
        return;
    }
    ui.snake_high = ui.snake.score;
    if (ui.cb.save_snake_high != NULL) {
        ui.cb.save_snake_high(ui.snake_high);
    }
}

/* The game ends: back to whatever the frame shows. The caller renders. */
static void stop_snake(void)
{
    record_high();
    ui.playing = false;
    ui.snake_over_until = 0;
    if (ui.snake_timer != NULL) {
        lv_timer_delete(ui.snake_timer);
        ui.snake_timer = NULL;
    }
}

static void snake_step_cb(lv_timer_t *timer)
{
    if (ui.view != VIEW_SNAKE) { /* the connection screen took over: the game is lost anyway */
        stop_snake();
        render();
        return;
    }
    if (!snake_step(&ui.snake, now_ms())) {
        record_high();
        ui.snake_over_until = now_ms() + SNAKE_OVER_MS;
        lv_timer_pause(timer);
    }
    lv_timer_set_period(timer, (uint32_t)snake_interval_ms(&ui.snake));
    lv_obj_invalidate(ui.sn_board);
    render_snake();
}

static void start_snake(void)
{
    if (ui.snake_high < 0) {
        ui.snake_high = ui.cb.load_snake_high != NULL ? ui.cb.load_snake_high() : 0;
    }
    snake_reset(&ui.snake, (uint32_t)rand() ^ now_ms());
    ui.playing = true;
    ui.snake_over_until = 0;
    if (ui.snake_timer == NULL) {
        ui.snake_timer = lv_timer_create(snake_step_cb, (uint32_t)snake_interval_ms(&ui.snake), NULL);
    }
    lv_timer_set_period(ui.snake_timer, (uint32_t)snake_interval_ms(&ui.snake));
    lv_timer_resume(ui.snake_timer);
    lv_timer_reset(ui.snake_timer); /* a moment on the start position first */
    send("{\"t\":\"touch\"}"); /* playing is being at the desk */
    render();
    lv_obj_invalidate(ui.sn_board);
}

/* Five quick taps next to the tiles of the overview. */
static bool secret_tap(void)
{
    uint32_t now = now_ms();
    ui.secret_taps = now - ui.last_tap_at > SNAKE_TAP_GAP_MS ? 1 : ui.secret_taps + 1;
    ui.last_tap_at = now;
    if (ui.secret_taps < SNAKE_TAPS) {
        return false;
    }
    ui.secret_taps = 0;
    return true;
}

static void snake_swipe(lv_dir_t dir)
{
    static const struct {
        lv_dir_t dir;
        int dx;
        int dy;
    } TURNS[] = {{LV_DIR_LEFT, -1, 0}, {LV_DIR_RIGHT, 1, 0}, {LV_DIR_TOP, 0, -1}, {LV_DIR_BOTTOM, 0, 1}};
    for (size_t i = 0; i < sizeof(TURNS) / sizeof(TURNS[0]); i++) {
        if (TURNS[i].dir == dir) {
            snake_turn(&ui.snake, TURNS[i].dx, TURNS[i].dy);
        }
    }
}

static void build_night(void)
{
    lv_obj_t *root = ui.views[VIEW_NIGHT] = view(0x000000);
    lv_obj_remove_event_cb(root, grid_draw); /* pitch black at night: AMOLED pixels off */
    ui.nt_face = view_face(root, FACE_SIZE_REST);
    lv_obj_center(face_obj(ui.nt_face));
}

static void render_rest(void)
{
    char clock[8];
    char since[32];
    char act[40];
    format_clock(clock, sizeof(clock));
    style_bar(PAD_WIDE, COLOR_DIM, COLOR_DIM, "SYS://STANDBY");
    chroma_set(&ui.rs_clock, clock);
    set_upper(ui.rs_date, ui.frame.rest.date);
    const char *glyph = ui.frame.weather.valid ? weather_glyph(ui.frame.weather.icon) : NULL;
    set_text(ui.rs_wx_icon, glyph != NULL ? glyph : "");
    set_text(ui.rs_wx_temp, ui.frame.weather.valid ? ui.frame.weather.temp : "");
    set_upper(ui.rs_wx_text, ui.frame.rest.weather);
    snprintf(since, sizeof(since), "> IDLE SINDS %s", ui.frame.rest.since);
    set_text(ui.rs_since, since);
    snprintf(act, sizeof(act), "> %s", ui.act >= 0 ? ACTS[ui.act].name : "STANDBY");
    set_upper(ui.rs_act, act);
    if (ui.act < 0) {
        face_set(ui.rs_face, FACE_IDLE, COLOR_REST_FACE);
    }
}

static void render_bored(void)
{
    char clock[8];
    format_clock(clock, sizeof(clock));
    style_bar(PAD_WIDE, COLOR_DIM, COLOR_DIM, "BLIEP VERVEELT ZICH");
    set_text(ui.bd_clock, clock);
    set_text(ui.bd_act, ui.act >= 0 ? ACTS[ui.act].name : "");
    if (ui.act < 0) {
        face_set(ui.bd_face, FACE_IDLE, COLOR_IDLE);
    }
}

/* --- connection ------------------------------------------------------------------------ */

/* Bluetooth rune, 54x78 */
static const lv_point_precise_t BT_BIG[] = {{6, 21}, {48, 57}, {27, 75}, {27, 3}, {48, 21}, {6, 57}};
static const lv_point_precise_t BT_MID[] = {{2, 7}, {16, 19}, {9, 25}, {9, 1}, {16, 7}, {2, 19}};
/* A zigzag in the disc colour over the rune: the broken Bluetooth sign */
static const lv_point_precise_t CRACK[] = {{0, 44}, {14, 34}, {26, 46}, {40, 33}, {54, 42}};

typedef enum {
    CONNECT_SEARCH,
    CONNECT_UNPAIRED, /* no computer paired yet: explain the long press */
    CONNECT_PAIR,
    CONNECT_LOST,
    CONNECT_OK,
} connect_mode_t;

/* Still looking for the laptop: Bliep holds a magnifying glass. */
static bool searching(void)
{
    return ui.cn_mode == CONNECT_SEARCH || ui.cn_mode == CONNECT_UNPAIRED || ui.cn_mode == CONNECT_PAIR;
}

#define CONNECT_MORPH_MS 800 /* Bluetooth sign to Bliep, and back */
#define CONNECT_HOLD_MS 1400
#define MORPH_STEPS 1000
#define MORPH_RUNE_END 600   /* of MORPH_STEPS: the sign is gone */
#define MORPH_FACE_START 400 /* Bliep starts to grow while the sign still spins away */
#define MORPH_SPIN 180       /* degrees the sign turns as it goes */
#define MORPH_BUMP 32        /* overshoot as Bliep pops up, of 256 */
#define MORPH_PEAK 750       /* of the face's stage: largest here, then it settles */
#define RUNE_BOX 98          /* room for the sign to turn in */
#define RUNE_CX 27           /* centre of BT_BIG */
#define RUNE_CY 39
#define CELEBRATE_MS 2500
#define LINK_SOUND_GAP_MS 60000 /* each link sound at most once a minute: a flapping link stays bearable */

#define RUNE_GHOST 3   /* px the magenta and cyan runes sit beside the main one */
#define BRACKET_LEN 26 /* corner brackets around the connection tile */

/* The four corners of an object, BRACKET_LEN square: where its brackets are drawn */
static void bracket_corners(lv_obj_t *obj, lv_area_t corners[4])
{
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    corners[0] = (lv_area_t){a.x1, a.y1, a.x1 + BRACKET_LEN, a.y1 + BRACKET_LEN};
    corners[1] = (lv_area_t){a.x2 - BRACKET_LEN, a.y1, a.x2, a.y1 + BRACKET_LEN};
    corners[2] = (lv_area_t){a.x1, a.y2 - BRACKET_LEN, a.x1 + BRACKET_LEN, a.y2};
    corners[3] = (lv_area_t){a.x2 - BRACKET_LEN, a.y2 - BRACKET_LEN, a.x2, a.y2};
}

/* The brackets breathe: their opacity sits in the object's user data, in RING_STEP steps, and only the corners
 * are redrawn (a style change would redraw everything inside the frame, the big clock included). */
static void ring_cb(void *obj, int32_t value)
{
    intptr_t opa = value - value % RING_STEP;
    if ((intptr_t)lv_obj_get_user_data(obj) == opa) {
        return;
    }
    lv_obj_set_user_data(obj, (void *)opa);
    lv_area_t corners[4];
    bracket_corners(obj, corners);
    for (int i = 0; i < 4; i++) {
        lv_obj_invalidate_area(obj, &corners[i]);
    }
}

/* Four L-shaped corner brackets in the object's border colour, at the opacity ring_cb keeps */
static void brackets_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_obj_get_style_border_color(obj, 0);
    dsc.bg_opa = (lv_opa_t)(intptr_t)lv_obj_get_user_data(obj);
    const int t = 3;
    const lv_area_t parts[] = {
        {a.x1, a.y1, a.x1 + BRACKET_LEN, a.y1 + t - 1}, {a.x1, a.y1, a.x1 + t - 1, a.y1 + BRACKET_LEN},
        {a.x2 - BRACKET_LEN, a.y1, a.x2, a.y1 + t - 1}, {a.x2 - t + 1, a.y1, a.x2, a.y1 + BRACKET_LEN},
        {a.x1, a.y2 - t + 1, a.x1 + BRACKET_LEN, a.y2}, {a.x1, a.y2 - BRACKET_LEN, a.x1 + t - 1, a.y2},
        {a.x2 - BRACKET_LEN, a.y2 - t + 1, a.x2, a.y2}, {a.x2 - t + 1, a.y2 - BRACKET_LEN, a.x2, a.y2},
    };
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        lv_draw_rect(layer, &dsc, &parts[i]);
    }
}

/* --- firmware update ------------------------------------------------------------------- */

#define UPDATE_FAILED_MS 5000
#define UPDATE_HAPPY_PCT 90

/* Bliep big in the middle, the segmented progress bar under him, the percentage under that. */
static void build_update(void)
{
    lv_obj_t *root = ui.views[VIEW_UPDATE] = view(0x000000);
    lv_obj_t *head = label(root, &mono_13, COLOR_MAGENTA);
    lv_obj_set_style_text_letter_space(head, 2, 0);
    lv_label_set_text(head, "// FIRMWARE_UPDATE");
    lv_obj_set_pos(head, PAD, PAD);
    ui.up_title = label(root, &orb_17, COLOR_WHITE);
    lv_obj_align(ui.up_title, LV_ALIGN_TOP_RIGHT, -PAD, PAD - 2);
    ui.up_face = view_face(root, FACE_SIZE_BORED);
    lv_obj_align(face_obj(ui.up_face), LV_ALIGN_TOP_MID, 0, 52);
    segbar_create(&ui.up_bar, root, UPDATE_SEGMENTS, 14, 14, 4);
    lv_obj_align(ui.up_bar.obj, LV_ALIGN_TOP_MID, 0, 330);
    chroma_create(&ui.up_pct, root, &orb_42, COLOR_WHITE);
    lv_obj_align(ui.up_pct.box, LV_ALIGN_TOP_MID, 0, 356);
    lv_obj_t *foot = row(root, 0);
    lv_obj_align(foot, LV_ALIGN_TOP_LEFT, PAD, 420);
    ui.up_note = label(foot, &mono_13, COLOR_SKY);
    lv_obj_set_style_text_letter_space(ui.up_note, 1, 0);
    cursor(foot, COLOR_SKY);
    lv_obj_t *hazard = filled(root, COLOR_YELLOW, 0);
    lv_obj_set_size(hazard, SCREEN_SIZE - 2 * PAD, 10);
    lv_obj_set_pos(hazard, PAD, SCREEN_SIZE - PAD - 10);
    lv_obj_add_event_cb(hazard, hazard_draw, LV_EVENT_DRAW_MAIN_END, NULL);
}

static void render_update(void)
{
    static const char *const TITLES[] = {
        [UI_UPDATE_RUNNING] = "BIJWERKEN",
        [UI_UPDATE_DONE] = "KLAAR",
        [UI_UPDATE_FAILED] = "MISLUKT",
    };
    static const char *const NOTES[] = {
        [UI_UPDATE_RUNNING] = "> LAAT DE COMPUTER AAN EN DICHTBIJ",
        [UI_UPDATE_DONE] = "> BLIEP START OPNIEUW",
        [UI_UPDATE_FAILED] = "> DE HUIDIGE VERSIE BLIJFT DRAAIEN",
    };
    int value = ui.update_pct < 0 ? 0 : ui.update_pct > 100 ? 100 : ui.update_pct;
    face_id_t mood = value >= UPDATE_HAPPY_PCT ? FACE_HAPPY : FACE_WORKING;
    uint32_t color = COLOR_SKY;
    if (ui.update_state == UI_UPDATE_DONE) {
        mood = FACE_PARTY;
        color = COLOR_GREEN;
    }
    if (ui.update_state == UI_UPDATE_FAILED) {
        mood = FACE_FAILED;
        color = COLOR_RED;
    }
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", value);
    set_text(ui.up_title, TITLES[ui.update_state]);
    set_color(ui.up_title, color);
    chroma_set(&ui.up_pct, pct);
    set_text(ui.up_note, NOTES[ui.update_state]);
    face_set(ui.up_face, mood, color);
    segbar_set(&ui.up_bar, value * UPDATE_SEGMENTS / 100, color);
}

static void stop_act(void);

/* While an update runs, everything else stops: idle acts, pulses, toasts, overlays and the clock tick. */
static void stop_everything(void)
{
    stop_act();
    if (ui.pulse_timer != NULL) {
        lv_timer_delete(ui.pulse_timer);
        ui.pulse_timer = NULL;
    }
    set_hidden(ui.toast, true);
    set_hidden(ui.limit, true);
    set_hidden(ui.battery, true);
    lv_timer_pause(ui.tick_timer);
    ui.brightness = -1; /* a pulse may have been cut off halfway: set the level again */
}

static void build_connect(void)
{
    lv_obj_t *root = ui.views[VIEW_CONNECT] = view(0x000000);
    /* Pulsing HUD corner brackets around the tile (colour and opacity from the border style) */
    ui.cn_ring = box(root);
    lv_obj_set_size(ui.cn_ring, 182, 182);
    lv_obj_align(ui.cn_ring, LV_ALIGN_TOP_MID, 0, 54);
    lv_obj_set_style_border_color(ui.cn_ring, lv_color_hex(COLOR_BLUE), 0);
    lv_obj_add_event_cb(ui.cn_ring, brackets_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    loop_anim(ui.cn_ring, ring_cb, 30, 200, 1200, true);

    lv_obj_t *disc = tile(root, 0, 0, 150, 150);
    lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 70);
    ui.cn_rune_box = box(disc);
    lv_obj_set_size(ui.cn_rune_box, RUNE_BOX, RUNE_BOX);
    lv_obj_center(ui.cn_rune_box);
    /* The lines share the points the morph moves; RUNE_GHOST to the side for the magenta and cyan copies. */
    static const uint32_t GHOSTS[] = {COLOR_MAGENTA, COLOR_SKY};
    for (int i = 0; i < 2; i++) {
        ui.cn_ghosts[i] = line(ui.cn_rune_box, ui.cn_rune_pts, 6, 7, GHOSTS[i]);
        lv_obj_set_style_line_rounded(ui.cn_ghosts[i], false, 0);
        lv_obj_set_style_line_opa(ui.cn_ghosts[i], 170, 0);
        lv_obj_set_pos(ui.cn_ghosts[i], (i * 2 - 1) * RUNE_GHOST, 0);
    }
    ui.cn_rune = line(ui.cn_rune_box, ui.cn_rune_pts, 6, 7, COLOR_BLUE);
    lv_obj_set_style_line_rounded(ui.cn_rune, false, 0);
    ui.cn_crack = line(ui.cn_rune_box, ui.cn_crack_pts, 5, 8, COLOR_TILE);
    lv_obj_set_style_line_rounded(ui.cn_crack, false, 0);
    /* The face gets its own box: the face animates its own opacity, the morph fades this box. */
    ui.cn_face_box = box(disc);
    lv_obj_set_size(ui.cn_face_box, FACE_SIZE_ALERT, FACE_SIZE_ALERT);
    lv_obj_center(ui.cn_face_box);
    ui.cn_face = view_face(ui.cn_face_box, FACE_SIZE_ALERT);
    /* The pop-up overshoots its size: let it, and its glow, past the boxes. */
    lv_obj_set_overflow_visible(ui.cn_face_box, true);
    lv_obj_set_overflow_visible(face_obj(ui.cn_face), true);
    /* Bluetooth badge on the happy face once connected */
    ui.cn_badge = filled(root, COLOR_GREEN, 0);
    lv_obj_set_size(ui.cn_badge, 40, 40);
    lv_obj_align(ui.cn_badge, LV_ALIGN_TOP_MID, 60, 182);
    lv_obj_t *badge_rune = box(ui.cn_badge);
    lv_obj_set_size(badge_rune, 18, 26);
    lv_obj_center(badge_rune);
    line(badge_rune, BT_MID, 6, 3, 0x000000);
    ui.cn_mode = -1;

    ui.cn_title = label(root, &orb_24, COLOR_WHITE);
    lv_obj_align(ui.cn_title, LV_ALIGN_TOP_MID, 0, 254);
    ui.cn_body = label(root, &mono_16, COLOR_SECONDARY);
    lv_obj_set_width(ui.cn_body, SCREEN_SIZE - 2 * 48);
    lv_obj_set_style_text_align(ui.cn_body, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui.cn_body, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(ui.cn_body, LV_ALIGN_TOP_MID, 0, 298);
    ui.cn_chip = label(root, &mono_14, COLOR_SECONDARY);
    lv_obj_set_style_text_letter_space(ui.cn_chip, 1, 0);
    lv_obj_set_style_bg_opa(ui.cn_chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.cn_chip, lv_color_hex(COLOR_TILE), 0);
    lv_obj_set_style_border_width(ui.cn_chip, 1, 0);
    lv_obj_set_style_border_color(ui.cn_chip, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_radius(ui.cn_chip, 0, 0);
    lv_obj_set_style_pad_hor(ui.cn_chip, 14, 0);
    lv_obj_set_style_pad_ver(ui.cn_chip, 7, 0);
    lv_obj_align(ui.cn_chip, LV_ALIGN_BOTTOM_MID, 0, -46);
}

static connect_mode_t connect_mode(void)
{
    if (ui.frame.demo == DEMO_CONNECTED) {
        return CONNECT_OK;
    }
    if (ui.frame.demo == DEMO_LOST) {
        return CONNECT_LOST;
    }
    if (ui.frame.demo == DEMO_CONNECT) {
        return CONNECT_SEARCH;
    }
    if (ui.link.pairing_seconds_left > 0) {
        return CONNECT_PAIR;
    }
    if (ui.link.connected) {
        return CONNECT_OK;
    }
    if (!ui.link.bonded) {
        return CONNECT_UNPAIRED;
    }
    return ui.link.ever_connected ? CONNECT_LOST : CONNECT_SEARCH;
}

/* The sign turned by `degrees` and scaled (256 = 100 %) around its centre, in the middle of its box. */
static void turn_points(lv_point_precise_t *out, const lv_point_precise_t *in, int count, int32_t degrees, int32_t scale)
{
    int32_t sin = lv_trigo_sin((int16_t)degrees);
    int32_t cos = lv_trigo_cos((int16_t)degrees);
    for (int i = 0; i < count; i++) {
        int32_t dx = (int32_t)in[i].x - RUNE_CX;
        int32_t dy = (int32_t)in[i].y - RUNE_CY;
        int32_t x = ((dx * cos - dy * sin) >> LV_TRIGO_SHIFT) * scale / 256;
        int32_t y = ((dx * sin + dy * cos) >> LV_TRIGO_SHIFT) * scale / 256;
        out[i].x = RUNE_BOX / 2 + x;
        out[i].y = RUNE_BOX / 2 + y;
    }
}

/* Where a stage of the morph is, 0..MORPH_STEPS, from where the whole morph is. */
static int32_t stage(int32_t value, int32_t from, int32_t to)
{
    int32_t at = (value - from) * MORPH_STEPS / (to - from);
    return at < 0 ? 0 : at > MORPH_STEPS ? MORPH_STEPS : at;
}

static void morph_rune(int32_t gone)
{
    gone = gone * gone / MORPH_STEPS; /* slow at first, then away */
    int32_t degrees = gone * MORPH_SPIN / MORPH_STEPS;
    int32_t scale = 256 - 256 * gone / MORPH_STEPS;
    turn_points(ui.cn_rune_pts, BT_BIG, 6, degrees, scale);
    turn_points(ui.cn_crack_pts, CRACK, 5, degrees, scale);
    for (int i = 0; i < 2; i++) {
        lv_line_set_points_mutable(ui.cn_ghosts[i], ui.cn_rune_pts, 6);
    }
    lv_line_set_points_mutable(ui.cn_rune, ui.cn_rune_pts, 6);
    lv_line_set_points_mutable(ui.cn_crack, ui.cn_crack_pts, 5);
    lv_obj_set_style_opa(ui.cn_rune_box, (lv_opa_t)(LV_OPA_COVER - LV_OPA_COVER * gone / MORPH_STEPS), 0);
}

/* Grows past its size up to MORPH_PEAK, then settles: Bliep pops up. */
static void morph_face(int32_t grown)
{
    int32_t top = 256 + MORPH_BUMP;
    int32_t zoom = top * grown / MORPH_PEAK;
    if (grown > MORPH_PEAK) {
        zoom = 256 + MORPH_BUMP * (MORPH_STEPS - grown) / (MORPH_STEPS - MORPH_PEAK);
    }
    face_zoom(ui.cn_face, zoom);
    int32_t shown = grown * 3 > MORPH_STEPS ? MORPH_STEPS : grown * 3; /* fully there within its first third */
    lv_obj_set_style_opa(ui.cn_face_box, (lv_opa_t)(LV_OPA_COVER * shown / MORPH_STEPS), 0);
}

/* Bluetooth sign and Bliep take turns in the disc: the sign spins and shrinks away while Bliep pops up from the
 * middle, overshooting a little. Played backwards Bliep shrinks and the sign spins back. */
static void morph_cb(void *obj, int32_t value)
{
    LV_UNUSED(obj);
    morph_rune(stage(value, 0, MORPH_RUNE_END));
    morph_face(stage(value, MORPH_FACE_START, MORPH_STEPS));
}

static void start_morphing(void)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.cn_rune_box);
    lv_anim_set_exec_cb(&anim, morph_cb);
    lv_anim_set_values(&anim, 0, MORPH_STEPS);
    lv_anim_set_duration(&anim, CONNECT_MORPH_MS);
    lv_anim_set_reverse_duration(&anim, CONNECT_MORPH_MS);
    lv_anim_set_reverse_delay(&anim, CONNECT_HOLD_MS);
    lv_anim_set_repeat_delay(&anim, CONNECT_HOLD_MS);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_delay(&anim, CONNECT_HOLD_MS); /* start on the Bluetooth sign */
    lv_anim_start(&anim);
}

/* Look of each state: colour, Bliep's mood, broken sign, texts. Set once per change of state. */
static void style_connect(connect_mode_t mode)
{
    static const struct {
        uint32_t color;
        face_id_t mood;
        const char *title;
        const char *body;
    } MODES[] = {
        [CONNECT_SEARCH] = {COLOR_BLUE, FACE_WAITING, "Verbinden…", "Bliep zoekt via Bluetooth naar de Bliep-app op je laptop"},
        [CONNECT_UNPAIRED] = {COLOR_BLUE, FACE_WAITING, "Nog niet gekoppeld", "Houd het scherm 3 seconden vast om te koppelen met je laptop"},
        [CONNECT_PAIR] = {COLOR_YELLOW, FACE_WAITING, "Koppelen", "Kies Bliep in de Bliep-app op je laptop en klik op Koppelen"},
        [CONNECT_LOST] = {COLOR_RED, FACE_ANGRY, "Verbinding kwijt", "Bliep probeert opnieuw te verbinden met je laptop"},
        [CONNECT_OK] = {COLOR_GREEN, FACE_HAPPY, "Verbonden!", "Even wachten op de eerste gegevens"},
    };
    ui.cn_mode = mode;
    uint32_t color = MODES[mode].color;
    face_set(ui.cn_face, MODES[mode].mood, color);
    set_upper(ui.cn_title, MODES[mode].title);
    set_text(ui.cn_body, MODES[mode].body);
    set_line_color(ui.cn_rune, color);
    set_border_color(ui.cn_ring, color);
    lv_obj_invalidate(ui.cn_ring); /* the brackets take the new colour */
    set_hidden(ui.cn_crack, mode != CONNECT_LOST);
    set_hidden(ui.cn_badge, mode != CONNECT_OK);
    wear(ui.cn_face); /* searching: with a magnifying glass */
    lv_anim_delete(ui.cn_rune_box, morph_cb);
    if (mode == CONNECT_OK) { /* connected: only the happy face, with the badge */
        morph_cb(NULL, MORPH_STEPS);
        return;
    }
    morph_cb(NULL, 0);
    start_morphing();
}

static void render_connect(void)
{
    connect_mode_t mode = connect_mode();
    if ((int)mode != ui.cn_mode) {
        style_connect(mode);
    }
    char chip[64];
    strlcpy(chip, ui.link.name, sizeof(chip));
    if (mode == CONNECT_PAIR) {
        snprintf(chip, sizeof(chip), "%s · NOG %d:%02d", ui.link.name, ui.link.pairing_seconds_left / 60,
                 ui.link.pairing_seconds_left % 60);
    }
    style_bar(PAD_WIDE, COLOR_SKY, COLOR_MAGENTA, "SYS://BLUETOOTH");
    set_text(ui.cn_chip, chip);
    set_hidden(ui.cn_chip, chip[0] == '\0');
}

/* --- overlays -------------------------------------------------------------------------- */

static void build_toast(void)
{
    ui.toast = filled(lv_layer_top(), COLOR_BLUE, 0);
    lv_obj_set_size(ui.toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(ui.toast, 16, 0);
    lv_obj_set_style_pad_ver(ui.toast, 9, 0);
    lv_obj_align(ui.toast, LV_ALIGN_TOP_MID, 0, 14);
    ui.toast_text = label(ui.toast, &mono_14, COLOR_TOAST_INK);
    lv_obj_set_style_max_width(ui.toast_text, SCREEN_SIZE - 100, 0);
    lv_label_set_long_mode(ui.toast_text, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_hidden(ui.toast, true);
}

static void toast_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_y((lv_obj_t *)obj, value, 0);
}

static void render_toast(void)
{
    const char *id = ui.frame.toast.id;
    bool fresh = id[0] != '\0' && strcmp(id, ui.toast_id) != 0;
    if (fresh) {
        strlcpy(ui.toast_id, id, sizeof(ui.toast_id));
        set_upper(ui.toast_text, ui.frame.toast.text);
        set_hidden(ui.toast, false);
        ui.toast_until = now_ms() + TOAST_MS;
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, ui.toast);
        lv_anim_set_exec_cb(&anim, toast_cb);
        lv_anim_set_values(&anim, -70, 0);
        lv_anim_set_duration(&anim, 350);
        lv_anim_set_path_cb(&anim, lv_anim_path_overshoot);
        lv_anim_start(&anim);
        return;
    }
    if (!lv_obj_is_hidden(ui.toast) && passed(ui.toast_until)) {
        set_hidden(ui.toast, true);
    }
}

/* Dimmed full-screen layer with a centred card, closed by a tap. */
static lv_obj_t *overlay_card(lv_obj_t **scrim, uint32_t border)
{
    *scrim = filled(lv_layer_top(), 0x000000, 0);
    lv_obj_set_style_bg_opa(*scrim, 204, 0);
    lv_obj_set_size(*scrim, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_t *card = tile(*scrim, 0, 0, OVERLAY_W, OVERLAY_H);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border), 0);
    lv_obj_set_style_radius(card, TILE_RADIUS, 0);
    lv_obj_center(card);
    lv_obj_t *hint = label(card, &mono_13, COLOR_LABEL);
    lv_label_set_text(hint, "> TIK OM TE SLUITEN_");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_hidden(*scrim, true);
    return card;
}

static void send_ack(const char *id);

/* Sounds stay off until the first frame (which says whether they are on and whether it is night), when the companion
 * switched them off, at night and during a firmware update. */
static void play_sound(ui_sound_t sound)
{
    bool switched_on = ui.frame.valid && ui.frame.sound;
    bool night = ui.frame.idle == IDLE_NIGHT || ui.view == VIEW_NIGHT;
    if (ui.cb.play_sound != NULL && switched_on && !night && !ui.updating) {
        ui.cb.play_sound(sound);
    }
}

static void build_limit_overlay(void)
{
    ui.limit_card = overlay_card(&ui.limit, COLOR_ORANGE);
    lv_obj_t *track = filled(ui.limit_card, COLOR_BORDER, 7);
    lv_obj_set_size(track, LIMIT_TRACK_W, 14);
    lv_obj_align(track, LV_ALIGN_TOP_MID, 0, 36);
    ui.limit_fill = filled(track, COLOR_ORANGE, 7);
    lv_obj_set_height(ui.limit_fill, 14);
    ui.limit_title = label(ui.limit_card, &orb_24, COLOR_WHITE);
    lv_obj_align(ui.limit_title, LV_ALIGN_TOP_MID, 0, 80);
    ui.limit_text = label(ui.limit_card, &mono_16, COLOR_SECONDARY);
    lv_obj_align(ui.limit_text, LV_ALIGN_TOP_MID, 0, 124);
}

static bool limit_wanted(void)
{
    bool shown_view = ui.view != VIEW_NIGHT && ui.view != VIEW_CONNECT;
    return ui.frame.limit.pct > 0 && shown_view && strcmp(ui.frame.ack, ui.limit_dismissed) != 0;
}

static void render_limit_overlay(void)
{
    if (ui.frame.limit.pct <= 0) {
        ui.limit_dismissed[0] = '\0';
    }
    bool show = limit_wanted();
    set_hidden(ui.limit, !show);
    if (!show) {
        return;
    }
    if (strcmp(ui.frame.ack, ui.limit_sounded) != 0) { /* once per card: not again after night or a lost link */
        strlcpy(ui.limit_sounded, ui.frame.ack, sizeof(ui.limit_sounded));
        play_sound(UI_SOUND_CLAUDE_LIMIT);
    }
    uint32_t color = ui.frame.limit.pct >= LIMIT_URGENT ? COLOR_RED : COLOR_ORANGE;
    int pct = ui.frame.limit.pct > 100 ? 100 : ui.frame.limit.pct;
    set_border_color(ui.limit_card, color);
    set_bg(ui.limit_fill, color);
    int width = pct * LIMIT_TRACK_W / 100;
    lv_obj_set_width(ui.limit_fill, width < 14 ? 14 : width);
    set_upper(ui.limit_title, ui.frame.limit.title);
    set_upper(ui.limit_text, ui.frame.limit.line);
}

/* Tapping the limit card away acks it at the bridge: it returns at 95 % or in the next window. */
static bool dismiss_limit(void)
{
    if (lv_obj_is_hidden(ui.limit)) {
        return false;
    }
    strlcpy(ui.limit_dismissed, ui.frame.ack, sizeof(ui.limit_dismissed));
    send_ack(ui.frame.ack);
    set_hidden(ui.limit, true);
    return true;
}

static void build_battery_overlay(void)
{
    lv_obj_t *card = overlay_card(&ui.battery, COLOR_RED);
    lv_obj_t *icon = box(card);
    lv_obj_set_size(icon, 76, 34);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_t *body = box(icon);
    lv_obj_set_size(body, 70, 34);
    lv_obj_set_style_border_width(body, 3, 0);
    lv_obj_set_style_border_color(body, lv_color_hex(COLOR_RED), 0);
    lv_obj_set_style_radius(body, 7, 0);
    lv_obj_t *nub = filled(icon, COLOR_RED, 2);
    lv_obj_set_size(nub, 5, 12);
    lv_obj_set_pos(nub, 71, 11);
    ui.battery_fill = filled(icon, COLOR_RED, 3);
    lv_obj_set_pos(ui.battery_fill, 7, 7);
    lv_obj_set_size(ui.battery_fill, 10, 20); /* up to BATTERY_FILL_W wide inside the 70 px body */
    lv_obj_t *title = label(card, &orb_24, COLOR_WHITE);
    lv_label_set_text(title, "BATTERIJ BIJNA LEEG");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 80);
    ui.battery_text = label(card, &mono_16, COLOR_SECONDARY);
    lv_obj_align(ui.battery_text, LV_ALIGN_TOP_MID, 0, 124);
}

static bool battery_wanted(void)
{
    if (ui.frame.demo == DEMO_BATTERY) {
        return !ui.battery_demo_dismissed;
    }
    const board_battery_t *bat = &ui.bat;
    bool low = bat->present && bat->percent >= 0 && bat->percent < BATTERY_LOW && !bat->charging && !bat->usb;
    if (!low) {
        return false;
    }
    /* Tapped away at <20 %: back once it drops below 10 %. */
    return ui.battery_dismissed == 0 || (ui.battery_dismissed == BATTERY_LOW && bat->percent < BATTERY_CRITICAL);
}

/* Once below 20 % and once more below 10 %: a level hovering around a threshold or the charger coming and going
 * stays quiet. The demo sounds each time it appears. */
static void battery_sound(bool appears, bool real)
{
    if (!ui.frame.valid) {
        return; /* no sound before the first frame: keep it for then */
    }
    if (!real) {
        if (appears) {
            play_sound(UI_SOUND_BATTERY_LOW);
        }
        return;
    }
    int threshold = ui.bat.percent < BATTERY_CRITICAL ? BATTERY_CRITICAL : BATTERY_LOW;
    if (ui.battery_sounded == 0 || threshold < ui.battery_sounded) {
        ui.battery_sounded = threshold;
        play_sound(UI_SOUND_BATTERY_LOW);
    }
}

static void render_battery_overlay(void)
{
    const board_battery_t *bat = &ui.bat;
    if (bat->charging || bat->usb || bat->percent >= BATTERY_RESET) {
        ui.battery_dismissed = 0;
        ui.battery_sounded = 0;
    }
    if (ui.frame.demo != DEMO_BATTERY) {
        ui.battery_demo_dismissed = false;
    }
    bool show = battery_wanted();
    bool appears = show && lv_obj_is_hidden(ui.battery);
    set_hidden(ui.battery, !show);
    if (!show) {
        return;
    }
    bool real = bat->present && bat->percent >= 0 && bat->percent < BATTERY_LOW;
    battery_sound(appears, real && !bat->charging && !bat->usb); /* the demo on a charging board is not real */
    int pct = real ? bat->percent : 18; /* demo on a full battery: show a typical low value */
    char text[48];
    snprintf(text, sizeof(text), "Nog %d%% · sluit de USB-kabel aan", pct);
    set_upper(ui.battery_text, text);
    int width = pct * BATTERY_FILL_W / 100;
    lv_obj_set_width(ui.battery_fill, width < 4 ? 4 : width);
}

static bool dismiss_battery(void)
{
    if (lv_obj_is_hidden(ui.battery)) {
        return false;
    }
    if (ui.frame.demo == DEMO_BATTERY) {
        ui.battery_demo_dismissed = true;
    }
    if (ui.frame.demo != DEMO_BATTERY) {
        ui.battery_dismissed = ui.bat.percent < BATTERY_CRITICAL ? BATTERY_CRITICAL : BATTERY_LOW;
    }
    set_hidden(ui.battery, true);
    return true;
}

/* --- volume ------------------------------------------------------------------------------ */

/* A small bar at the bottom after a volume button: "VOLUME" and a cell per level. */
static void build_volume_overlay(void)
{
    ui.volume = tile(lv_layer_top(), 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_border_color(ui.volume, lv_color_hex(COLOR_SKY), 0);
    lv_obj_set_style_pad_hor(ui.volume, 18, 0);
    lv_obj_set_style_pad_ver(ui.volume, 12, 0);
    lv_obj_set_flex_flow(ui.volume, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui.volume, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ui.volume, 6, 0);
    ui.volume_title = label(ui.volume, &mono_16, COLOR_WHITE);
    lv_obj_set_style_margin_right(ui.volume_title, 8, 0);
    for (int i = 0; i < UI_VOLUME_STEPS; i++) {
        ui.volume_cells[i] = filled(ui.volume, COLOR_OFF, 0);
        lv_obj_set_size(ui.volume_cells[i], VOLUME_CELL_W, VOLUME_CELL_H);
    }
    lv_obj_align(ui.volume, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_set_hidden(ui.volume, true);
}

static void hide_volume(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    ui.volume_timer = NULL;
    set_hidden(ui.volume, true);
}

void ui_volume_changed(int level)
{
    const char *title = "VOLUME";
    if (ui.frame.valid && !ui.frame.sound) {
        title = "UIT IN DE APP";
    } else if (ui.frame.idle == IDLE_NIGHT || ui.view == VIEW_NIGHT) {
        title = "NACHT: STIL";
    } else if (level == 0) {
        title = "STIL";
    }
    set_text(ui.volume_title, title);
    for (int i = 0; i < UI_VOLUME_STEPS; i++) {
        set_bg(ui.volume_cells[i], i < level ? COLOR_SKY : COLOR_OFF);
    }
    set_hidden(ui.volume, false);
    lv_obj_move_foreground(ui.volume);
    if (ui.volume_timer != NULL) {
        lv_timer_reset(ui.volume_timer);
    } else {
        ui.volume_timer = lv_timer_create(hide_volume, VOLUME_SHOW_MS, NULL);
        lv_timer_set_repeat_count(ui.volume_timer, 1);
    }
    play_sound(UI_SOUND_VOLUME);
}

/* --- idle acts ------------------------------------------------------------------------- */

/* Ends an idle act without touching the face: for when the face goes away with its view */
static void cancel_act(void)
{
    if (ui.act_timer != NULL) {
        lv_timer_delete(ui.act_timer);
        ui.act_timer = NULL;
    }
    ui.act = -1;
    ui.act_face = NULL;
}

static void stop_act(void)
{
    if (ui.act_face != NULL) {
        face_move(ui.act_face, 0, 0, 0, 256);
        face_set(ui.act_face, FACE_IDLE, ui.act_color);
    }
    cancel_act();
}

static void act_step(lv_timer_t *timer)
{
    const act_t *act = &ACTS[ui.act];
    if (ui.act_step >= act->count) {
        stop_act();
        ui.next_act_at = now_ms() + ACT_PAUSE_MS + (uint32_t)(rand() % ACT_PAUSE_MS);
        return;
    }
    const act_step_t *step = &act->steps[ui.act_step++];
    face_set(ui.act_face, step->mood, ui.act_color);
    face_move(ui.act_face, step->dx, step->dy, step->rotation * 10, 256 + step->grow * 256 / 100);
}

static void start_act(face_t *face, uint32_t color)
{
    ui.act = rand() % ACT_COUNT;
    ui.act_step = 0;
    ui.act_face = face;
    ui.act_color = color;
    ui.act_timer = lv_timer_create(act_step, STEP_MS, NULL);
    act_step(ui.act_timer);
}

/* --- choosing and rendering ------------------------------------------------------------ */

static bool link_ok(void)
{
    if (ui.link.connected) {
        return true;
    }
    return ui.link.ever_connected && now_ms() - ui.link_lost_at < LINK_GRACE_S * 1000;
}

static idle_level_t effective_idle(void)
{
    return running(ui.wake_until) ? IDLE_NONE : ui.frame.idle;
}

static int base_brightness(void)
{
    return ui.frame.valid ? ui.frame.brightness : FRAME_BRIGHTNESS;
}

static view_t frame_page(void)
{
    if (ui.frame.screen == SCREEN_USAGE) {
        return VIEW_USAGE;
    }
    if (ui.frame.screen == SCREEN_SESSIONS) {
        return VIEW_SESSIONS;
    }
    if (ui.frame.screen == SCREEN_MRS) {
        return VIEW_MRS;
    }
    if (ui.frame.screen == SCREEN_PIPES) {
        return VIEW_PIPES;
    }
    if (ui.frame.screen == SCREEN_WEATHER) {
        return VIEW_WEATHER;
    }
    return VIEW_OVERVIEW;
}

static view_t choose_view(void)
{
    if (ui.updating) {
        return VIEW_UPDATE;
    }
    bool connecting = ui.link.pairing_seconds_left > 0 || !link_ok() || !ui.frame.valid;
    bool demo = ui.frame.demo == DEMO_CONNECT || ui.frame.demo == DEMO_CONNECTED || ui.frame.demo == DEMO_LOST;
    if (connecting || demo || running(ui.celebrate_until)) {
        return VIEW_CONNECT;
    }
    if (ui.playing) {
        return VIEW_SNAKE;
    }
    idle_level_t idle = effective_idle();
    if (ui.resting && idle != IDLE_NIGHT) { /* night mode wins: the rest screen is not meant to burn all night */
        return VIEW_REST;
    }
    switch (idle) {
    case IDLE_NIGHT:
        return VIEW_NIGHT;
    case IDLE_REST:
        return VIEW_REST;
    case IDLE_BORED:
        return VIEW_BORED;
    case IDLE_CAMERA:
        return VIEW_CAMERA;
    default:
        break;
    }
    if (ui.frame.screen == SCREEN_ALERT) {
        return VIEW_ALERT;
    }
    if (ui.swipe_view != VIEW_COUNT && running(ui.swipe_until)) {
        return ui.swipe_view;
    }
    return frame_page();
}

static bool needs_attention(view_t view)
{
    return view == VIEW_ALERT || !lv_obj_is_hidden(ui.limit);
}

static void apply_brightness(view_t view)
{
    if (ui.pulse_timer != NULL) {
        return;
    }
    int base = base_brightness();
    int level = base;
    if (needs_attention(view)) {
        level = ATTENTION_BRIGHTNESS;
    }
    if (view == VIEW_REST || view == VIEW_BORED || view == VIEW_CAMERA) {
        level = base * REST_BRIGHTNESS_PCT / 100;
    }
    if (view == VIEW_NIGHT) {
        level = NIGHT_BRIGHTNESS;
    }
    level = level < 1 ? 1 : level;
    if (level != ui.brightness) {
        ui.brightness = level;
        board_set_brightness((uint8_t)level);
    }
}

static void (*const BUILDERS[VIEW_COUNT])(void) = {
    [VIEW_CONNECT] = build_connect, [VIEW_OVERVIEW] = build_overview, [VIEW_SESSIONS] = build_sessions,
    [VIEW_USAGE] = build_usage,     [VIEW_ALERT] = build_alert,       [VIEW_REST] = build_rest,
    [VIEW_BORED] = build_bored,     [VIEW_NIGHT] = build_night,       [VIEW_MRS] = build_mrs,
    [VIEW_PIPES] = build_pipes,     [VIEW_WEATHER] = build_weather,   [VIEW_UPDATE] = build_update,
    [VIEW_CAMERA] = build_camera,   [VIEW_SNAKE] = build_snake,
};

static void slide_x_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_x((lv_obj_t *)obj, value, 0);
}

static void slide_y_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_y((lv_obj_t *)obj, value, 0);
}

/* The new view moves in from the side the finger came from. */
static void slide_in(lv_obj_t *root)
{
    lv_dir_t from = ui.slide_from;
    ui.slide_from = LV_DIR_NONE;
    if (from == LV_DIR_NONE) {
        return;
    }
    bool horizontal = from == LV_DIR_LEFT || from == LV_DIR_RIGHT;
    bool far_side = from == LV_DIR_RIGHT || from == LV_DIR_BOTTOM;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, root);
    lv_anim_set_exec_cb(&anim, horizontal ? slide_x_cb : slide_y_cb);
    lv_anim_set_values(&anim, far_side ? SCREEN_SIZE : -SCREEN_SIZE, 0);
    lv_anim_set_duration(&anim, SLIDE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_start(&anim);
}

/* --- static ------------------------------------------------------------------------- */

static uint32_t noise(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return *seed >> 8;
}

/* Static over the whole screen: specks, torn neon lines and a rolling band, new every frame of a burst. */
static void static_draw(lv_event_t *event)
{
    static const uint32_t COLORS[] = {COLOR_WHITE, COLOR_SKY, COLOR_MAGENTA};
    lv_layer_t *layer = lv_event_get_layer(event);
    uint32_t seed = ui.static_seed;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    for (int i = 0; i < STATIC_SPECKS * ui.static_strength; i++) {
        int x = (int)(noise(&seed) % SCREEN_SIZE);
        int y = (int)(noise(&seed) % SCREEN_SIZE);
        lv_area_t speck = {x, y, x + 1 + (int)(noise(&seed) % 5), y + (int)(noise(&seed) % 2)};
        dsc.bg_color = lv_color_hex(COLORS[noise(&seed) % 3]);
        dsc.bg_opa = (lv_opa_t)(60 + noise(&seed) % 110);
        lv_draw_rect(layer, &dsc, &speck);
    }
    for (int i = 0; i < STATIC_BARS * ui.static_strength; i++) {
        int y = (int)(noise(&seed) % SCREEN_SIZE);
        int x = (int)(noise(&seed) % (SCREEN_SIZE - 60));
        lv_area_t bar = {x, y, x + 60 + (int)(noise(&seed) % 260), y + (int)(noise(&seed) % 4)};
        dsc.bg_color = lv_color_hex(COLORS[1 + noise(&seed) % 2]);
        dsc.bg_opa = (lv_opa_t)(90 + noise(&seed) % 120);
        lv_draw_rect(layer, &dsc, &bar);
    }
    lv_area_t band = {0, ui.static_roll, SCREEN_SIZE - 1, ui.static_roll + 22};
    dsc.bg_color = lv_color_hex(COLOR_WHITE);
    dsc.bg_opa = 22;
    lv_draw_rect(layer, &dsc, &band);
}

/* Moving the stage lays out and redraws the whole screen: only when the offset really changes */
static void jolt_stage(int32_t x)
{
    if (lv_obj_get_style_translate_x(ui.stage, 0) != x) {
        lv_obj_set_style_translate_x(ui.stage, x, 0);
    }
}

static void static_step(lv_timer_t *timer)
{
    if (passed(ui.static_until)) {
        lv_timer_delete(timer);
        ui.static_timer = NULL;
        set_hidden(ui.static_layer, true);
        jolt_stage(0);
        return;
    }
    ui.static_seed = (uint32_t)rand();
    ui.static_roll = (ui.static_roll + 37) % SCREEN_SIZE;
    int reach = 3 * ui.static_strength;
    bool jolt = rand() % 2 == 0;
    jolt_stage(jolt ? rand() % (2 * reach + 1) - reach : 0);
    lv_obj_invalidate(ui.static_layer);
}

/* A burst of static: strength 1 on the dashboards, 2 on alerts. The screen jolts sideways meanwhile. */
static void static_burst(int strength, uint32_t ms)
{
    if (ui.updating || ui.static_timer != NULL) {
        return;
    }
    ui.static_strength = strength;
    ui.static_until = now_ms() + ms;
    ui.static_roll = rand() % SCREEN_SIZE;
    set_hidden(ui.static_layer, false);
    ui.static_timer = lv_timer_create(static_step, STATIC_FRAME_MS, NULL);
    static_step(ui.static_timer);
}

static void build_static(void)
{
    ui.static_layer = box(lv_layer_top());
    lv_obj_set_size(ui.static_layer, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_add_event_cb(ui.static_layer, static_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    lv_obj_set_hidden(ui.static_layer, true);
}

static bool calm_view(view_t view)
{
    bool resting = view == VIEW_REST || view == VIEW_BORED || view == VIEW_CAMERA;
    return resting || view == VIEW_NIGHT || view == VIEW_UPDATE;
}

/* Pointers into a view that is deleted: cleared, so nothing can reach freed memory (a new face may well get the
 * same address as the one that was freed). */
static void forget_view(void)
{
    ui.ov_face = NULL;
    ui.us_face = NULL;
    ui.al_face = NULL;
    ui.rs_face = NULL;
    ui.bd_face = NULL;
    ui.nt_face = NULL;
    ui.cm_face = NULL;
    ui.sn_board = NULL;
    ui.sn_over = NULL;
    ui.sn_hint = NULL;
    ui.cn_face = NULL;
    ui.up_face = NULL;
    ui.al_tape[0] = NULL;
    ui.al_confetti[0] = NULL;
    ui.face_count = 0;
}

static void switch_view(view_t next)
{
    if (next == ui.view) {
        return;
    }
    cancel_act();
    if (ui.view < VIEW_COUNT) {
        for (int i = 0; i < ui.face_count; i++) {
            face_destroy(ui.faces[i]);
        }
        lv_obj_delete(ui.views[ui.view]);
        ui.views[ui.view] = NULL;
    }
    forget_view();
    bool glitchy = ui.view < VIEW_COUNT && !calm_view(next) && next != VIEW_SNAKE; /* a jumping board misleads */
    BUILDERS[next]();
    slide_in(ui.views[next]);
    lv_obj_move_foreground(ui.bar_band);
    lv_obj_move_foreground(ui.bar);
    bool no_bar = next == VIEW_NIGHT || next == VIEW_UPDATE;
    set_hidden(ui.bar_band, no_bar);
    set_hidden(ui.bar, no_bar);
    if (next == VIEW_REST || next == VIEW_BORED) {
        ui.next_act_at = now_ms() + ACT_START_MS;
    }
    ui.view = next;
    if (glitchy) {
        static_burst(1, STATIC_SWITCH_MS);
    }
}

static void render(void)
{
    view_t next = choose_view();
    switch_view(next);
    switch (next) {
    case VIEW_OVERVIEW:
        render_overview();
        break;
    case VIEW_SESSIONS:
        render_sessions();
        break;
    case VIEW_USAGE:
        render_usage();
        break;
    case VIEW_ALERT:
        render_alert();
        break;
    case VIEW_REST:
        render_rest();
        break;
    case VIEW_BORED:
        render_bored();
        break;
    case VIEW_NIGHT:
        face_set(ui.nt_face, FACE_SLEEP, COLOR_SLEEP);
        break;
    case VIEW_CAMERA:
        render_camera();
        break;
    case VIEW_SNAKE:
        render_snake();
        break;
    case VIEW_MRS:
        render_list(&ui.frame.mrs, "Geen open MR's");
        break;
    case VIEW_PIPES:
        render_list(&ui.frame.pipes, "Nog geen pipelines vandaag");
        break;
    case VIEW_WEATHER:
        render_weather_detail();
        break;
    case VIEW_UPDATE:
        render_update();
        apply_brightness(next);
        return; /* no toasts or cards over the update */
    default:
        render_connect();
        break;
    }
    render_toast();
    render_limit_overlay();
    render_battery_overlay();
    apply_brightness(next);
}

/* --- periodic work ------------------------------------------------------------------- */

static face_t *active_face(void)
{
    switch (ui.view) {
    case VIEW_OVERVIEW:
        return ui.ov_face;
    case VIEW_USAGE:
        return ui.us_face;
    case VIEW_ALERT:
        return ui.al_face;
    case VIEW_REST:
        return ui.act < 0 ? ui.rs_face : NULL;
    case VIEW_BORED:
        return ui.act < 0 ? ui.bd_face : NULL;
    case VIEW_CAMERA:
        return ui.cm_face;
    default:
        return NULL;
    }
}

static void shift_stage(void)
{
    ui.shift_index = (ui.shift_index + 1) % (int)(sizeof(SHIFTS) / sizeof(SHIFTS[0]));
    lv_obj_set_pos(ui.stage, SHIFTS[ui.shift_index][0], SHIFTS[ui.shift_index][1]);
}

/* Deadlines that passed are switched off here, before they can wrap around */
static void expire_deadlines(void)
{
    expire(&ui.wake_until);
    expire(&ui.celebrate_until);
    expire(&ui.swipe_until);
    if (ui.swipe_until == 0) {
        ui.swipe_view = VIEW_COUNT;
    }
}

static void tick(lv_timer_t *timer)
{
    uint32_t now = now_ms();
    expire_deadlines();
    if (ui.snake_over_until != 0 && passed(ui.snake_over_until)) {
        stop_snake();
    }
    render();
    face_t *face = active_face();
    if (face != NULL && due(ui.next_blink_at)) {
        face_blink(face);
        ui.next_blink_at = now + BLINK_MS + (uint32_t)(rand() % BLINK_MS);
    }
    bool resting = ui.view == VIEW_REST || ui.view == VIEW_BORED;
    if (resting && ui.act < 0 && due(ui.next_act_at)) {
        bool bored = ui.view == VIEW_BORED;
        start_act(bored ? ui.bd_face : ui.rs_face, bored ? COLOR_IDLE : COLOR_REST_FACE);
    }
    if (due(ui.next_shift_at)) {
        shift_stage();
        bool still = resting || ui.view == VIEW_CAMERA; /* hours of the same picture during a call: burn-in */
        ui.next_shift_at = now + (still ? SHIFT_IDLE_S : SHIFT_EVERY_S) * 1000;
    }
    /* Now and then static over the screen: alive, and every pixel gets a break (burn-in). Alerts more often. */
    bool lively = ui.view != VIEW_NIGHT && ui.view != VIEW_UPDATE && ui.view != VIEW_CONNECT && ui.view != VIEW_SNAKE;
    if (lively && due(ui.next_static_at)) {
        bool alert = ui.view == VIEW_ALERT;
        static_burst(alert ? 2 : 1, alert ? STATIC_ALERT_MS : STATIC_IDLE_MS);
        ui.next_static_at = now + (uint32_t)(alert ? STATIC_ALERT_EVERY_MS + rand() % STATIC_ALERT_SPREAD_MS
                                                   : STATIC_IDLE_EVERY_MS + rand() % STATIC_IDLE_SPREAD_MS);
    }
}

/* --- brightness pulses ------------------------------------------------------------------- */

/* base -> 100 -> base ... ending on 100: one pulse per PULSE_MS, more pulses for more urgent alerts. */
static void pulse_step(lv_timer_t *timer)
{
    uint32_t t = now_ms() - ui.pulse_start;
    int base = base_brightness();
    if (t >= ui.pulse_length) {
        lv_timer_delete(timer);
        ui.pulse_timer = NULL;
        ui.brightness = -1;
        apply_brightness(ui.view);
        return;
    }
    int phase = (int)(t % PULSE_MS) - PULSE_MS / 2;
    int up = (PULSE_MS / 2) - abs(phase); /* 0 .. PULSE_MS/2 */
    board_set_brightness((uint8_t)(base + (ATTENTION_BRIGHTNESS - base) * up / (PULSE_MS / 2)));
}

/* Pulses once per new alert; a repeated frame with the same ack id stays quiet. */
static void maybe_pulse(const frame_t *frame)
{
    bool fresh = frame->ack[0] != '\0' && strcmp(frame->ack, ui.alert_ack) != 0;
    if (ui.updating || !fresh || frame->pulses <= 0 || frame->idle == IDLE_NIGHT) {
        return; /* during an update (also the failed screen) the alert keeps its pulse for later */
    }
    strlcpy(ui.alert_ack, frame->ack, sizeof(ui.alert_ack));
    static_burst(2, STATIC_ALERT_MS);
    ui.pulse_start = now_ms();
    ui.pulse_length = (uint32_t)(frame->pulses * PULSE_MS - PULSE_MS / 2);
    if (ui.pulse_timer == NULL) {
        ui.pulse_timer = lv_timer_create(pulse_step, PULSE_STEP_MS, NULL);
    }
}

/* An alert that comes with a sound plays it once, when it first shows. */
static void maybe_sound(const frame_t *frame)
{
    static const struct {
        const char *name;
        ui_sound_t sound;
    } SOUNDS[] = {{"site_down", UI_SOUND_SITE_DOWN}}; /* the battery and limit cards sound by themselves */
    bool fresh = frame->ack[0] != '\0' && strcmp(frame->ack, ui.alert_sounded) != 0;
    if (!fresh || frame->screen != SCREEN_ALERT || frame->alert.sound[0] == '\0') {
        return;
    }
    strlcpy(ui.alert_sounded, frame->ack, sizeof(ui.alert_sounded));
    for (size_t i = 0; i < sizeof(SOUNDS) / sizeof(SOUNDS[0]); i++) {
        if (strcmp(frame->alert.sound, SOUNDS[i].name) == 0) {
            play_sound(SOUNDS[i].sound);
            break;
        }
    }
}

/* --- touch ------------------------------------------------------------------------- */

static void send(const char *json)
{
    if (ui.cb.send != NULL) {
        ui.cb.send(json);
    }
}

/* {"t": type, "id": id}. The id is escaped: a quote in it must not break the JSON, or the bridge drops it. */
static void send_id(const char *type, const char *id)
{
    char json[224];
    snprintf(json, sizeof(json), "{\"t\":\"%s\",\"id\":\"", type);
    size_t len = strlen(json);
    for (const char *c = id; *c != '\0' && len < sizeof(json) - 5; c++) {
        bool special = *c == '"' || *c == '\\';
        if ((unsigned char)*c < 0x20) {
            continue;
        }
        if (special) {
            json[len++] = '\\';
        }
        json[len++] = *c;
    }
    strlcpy(json + len, "\"}", sizeof(json) - len);
    send(json);
}

static void send_ack(const char *id)
{
    send_id("ack", id);
}

static void wake(void)
{
    ui.resting = false;
    ui.wake_until = now_ms() + WAKE_MS;
    send("{\"t\":\"touch\"}");
    render();
}

static void open_view(view_t target, lv_dir_t from)
{
    ui.swipe_view = target == frame_page() ? VIEW_COUNT : target;
    ui.swipe_until = now_ms() + SWIPE_HOLD_MS;
    ui.slide_from = from;
    send("{\"t\":\"touch\"}");
    render();
    ui.slide_from = LV_DIR_NONE; /* no view switch happened: do not animate a later, frame-driven one */
}

/* Bliep opens the screen behind what it says: a red pipeline, a denied MR, high usage, otherwise the sessions. */
static view_t bliep_target(void)
{
    static const struct {
        const char *mood;
        view_t view;
    } TARGETS[] = {{"failed", VIEW_PIPES}, {"worried", VIEW_MRS}, {"sweat", VIEW_USAGE}};
    for (size_t i = 0; i < sizeof(TARGETS) / sizeof(TARGETS[0]); i++) {
        if (strcmp(ui.frame.overview.mood, TARGETS[i].mood) == 0) {
            return TARGETS[i].view;
        }
    }
    return VIEW_SESSIONS;
}

/* Weather, Claude Code, MR, pipeline and Bliep tiles on the overview open their screen. */
static view_t tile_at(const lv_point_t *point)
{
    static const view_t TARGETS[] = {VIEW_SESSIONS, VIEW_MRS, VIEW_PIPES};
    int x = point->x - lv_obj_get_x(ui.stage) - PAD;
    int y = point->y - lv_obj_get_y(ui.stage);
    bool weather = x >= WX_X - PAD && x < WX_X - PAD + WX_W && y >= WX_Y && y < WX_Y + WX_H;
    if (weather) {
        return VIEW_WEATHER;
    }
    bool bliep = !lv_obj_is_hidden(ui.ov_bliep) && x >= 0 && x < SCREEN_SIZE - 2 * PAD && y >= BLIEP_Y
                 && y < BLIEP_Y + BLIEP_H;
    if (bliep) {
        return bliep_target();
    }
    if (y < TILE_Y || y >= TILE_Y + TILE_H || x < 0) {
        return VIEW_COUNT;
    }
    int index = x / (TILE_W + 10);
    bool inside = x % (TILE_W + 10) < TILE_W && index < 3;
    return inside ? TARGETS[index] : VIEW_COUNT;
}

static bool tapped_on(lv_obj_t *obj, const lv_point_t *point)
{
    if (ui.view != VIEW_OVERVIEW) {
        return false; /* the overview's objects only exist while it is shown */
    }
    int y = point->y - lv_obj_get_y(ui.stage);
    int top = lv_obj_get_y(obj);
    return !lv_obj_is_hidden(obj) && y >= top && y < top + lv_obj_get_height(obj);
}

/* The deploy tile opens its pipeline, the agenda tile its Meet, on the laptop. */
static bool agenda_tapped(const lv_point_t *point)
{
    if (tapped_on(ui.ov_deploy, point)) {
        send_id("open", ui.frame.deploy.id);
        return true;
    }
    if (!tapped_on(ui.ov_agenda, point)) {
        return false;
    }
    lv_area_t meet;
    lv_obj_get_coords(ui.ov_ag_meet, &meet);
    bool inside = point->x >= meet.x1 && point->x <= meet.x2 && point->y >= meet.y1 && point->y <= meet.y2;
    bool on_meet = ui.frame.agenda.meet && inside;
    if (on_meet) {
        send_id("open", ui.frame.agenda.id);
        return true;
    }
    /* Elsewhere on the tile: the appointment goes off the overview (the 5-minute screen still comes). */
    char id[80];
    snprintf(id, sizeof(id), "agenda-%s", ui.frame.agenda.id);
    send_ack(id);
    ui.frame.agenda.valid = false;
    render();
    return true;
}

/* Tell the bridge and close the alert on the board right away (the next frame confirms it); it moves out the
 * way the finger went. */
static void close_alert(const char *type, const char *id, lv_dir_t from)
{
    send_id(type, id);
    ui.frame.screen = SCREEN_OVERVIEW;
    strlcpy(ui.alert_ack, ui.frame.ack, sizeof(ui.alert_ack));
    ui.slide_from = from;
    render();
    ui.slide_from = LV_DIR_NONE;
}

static void dismiss_alert(lv_dir_t from)
{
    close_alert("dismiss", ui.frame.ack, from);
}

static lv_dir_t opposite(lv_dir_t dir);

/* A permission prompt: a swipe right allows, left denies; the alert leaves the way the finger went. */
static bool answer_permission(lv_dir_t dir)
{
    bool sideways = dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT;
    if (ui.frame.alert.permission[0] == '\0' || !sideways) {
        return false;
    }
    close_alert(dir == LV_DIR_RIGHT ? "allow" : "deny", ui.frame.alert.permission, opposite(dir));
    return true;
}

/* An alert with a button (e.g. "Open Meet"): only the button opens; a tap next to it just closes the alert. */
static bool alert_dismissed_by_tap(const lv_point_t *point)
{
    bool has_button = ui.view == VIEW_ALERT && ui.frame.ack[0] != '\0' && !lv_obj_is_hidden(ui.al_button);
    if (!has_button) {
        return false;
    }
    lv_area_t button;
    lv_obj_get_coords(ui.al_button, &button);
    bool on_button = point->x >= button.x1 && point->x <= button.x2 && point->y >= button.y1 && point->y <= button.y2;
    if (on_button) {
        return false;
    }
    dismiss_alert(LV_DIR_NONE);
    return true;
}

static void on_tap(const lv_point_t *point)
{
    if (dismiss_battery() || dismiss_limit() || agenda_tapped(point)) {
        return;
    }
    if (ui.view == VIEW_SNAKE && !ui.snake.alive) {
        start_snake(); /* another round */
        return;
    }
    if (ui.view == VIEW_SNAKE) {
        return;
    }
    view_t tile_target = ui.view == VIEW_OVERVIEW ? tile_at(point) : VIEW_COUNT;
    if (tile_target != VIEW_COUNT) {
        open_view(tile_target, LV_DIR_RIGHT);
        return;
    }
    if (ui.view == VIEW_OVERVIEW && secret_tap()) {
        start_snake();
        return;
    }
    if (ui.view == VIEW_MRS || ui.view == VIEW_PIPES || ui.view == VIEW_WEATHER) {
        open_view(VIEW_OVERVIEW, LV_DIR_LEFT);
        return;
    }
    if (ui.view == VIEW_REST || ui.view == VIEW_BORED || ui.view == VIEW_NIGHT || ui.view == VIEW_CAMERA) {
        wake();
        return;
    }
    if (alert_dismissed_by_tap(point)) {
        return;
    }
    bool can_ack = ui.frame.ack[0] != '\0' && needs_attention(ui.view);
    if (can_ack) {
        send_ack(ui.frame.ack);
    }
    if (!can_ack) {
        send("{\"t\":\"touch\"}");
    }
    face_t *face = active_face();
    if (face != NULL) {
        face_blink(face);
    }
}

static lv_dir_t opposite(lv_dir_t dir)
{
    switch (dir) {
    case LV_DIR_LEFT:
        return LV_DIR_RIGHT;
    case LV_DIR_RIGHT:
        return LV_DIR_LEFT;
    case LV_DIR_TOP:
        return LV_DIR_BOTTOM;
    case LV_DIR_BOTTOM:
        return LV_DIR_TOP;
    default:
        return LV_DIR_NONE;
    }
}

static view_t swipe_target(lv_dir_t dir)
{
    for (size_t i = 0; i < sizeof(SWIPES) / sizeof(SWIPES[0]); i++) {
        if (SWIPES[i].swipe == dir) {
            return SWIPES[i].view;
        }
    }
    return VIEW_COUNT;
}

static void go_to_rest(void)
{
    ui.resting = true;
    strlcpy(ui.rest_ack, ui.frame.ack, sizeof(ui.rest_ack));
    ui.swipe_view = VIEW_COUNT;
    render();
}

static bool is_detail_view(view_t view)
{
    return view == VIEW_SESSIONS || view == VIEW_USAGE || view == VIEW_MRS || view == VIEW_PIPES ||
           view == VIEW_WEATHER;
}

static void on_gesture(void)
{
    /* LVGL still reports a click on release after a quick swipe: a swipe must never count as a tap. */
    lv_indev_wait_release(lv_indev_active());
    if (ui.view == VIEW_SNAKE) {
        snake_swipe(lv_indev_get_gesture_dir(lv_indev_active()));
        return;
    }
    if (dismiss_battery() || dismiss_limit()) {
        return; /* a card over the screen goes first, as with a tap: nothing changes underneath */
    }
    if (ui.view == VIEW_REST || ui.view == VIEW_BORED || ui.view == VIEW_NIGHT || ui.view == VIEW_CAMERA) {
        wake();
        return;
    }
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
    if (ui.view == VIEW_OVERVIEW && dir == LV_DIR_TOP) {
        go_to_rest();
        return;
    }
    if (ui.view == VIEW_ALERT && answer_permission(dir)) {
        return;
    }
    if (ui.view == VIEW_ALERT && ui.frame.ack[0] != '\0') {
        dismiss_alert(opposite(dir)); /* swipe an alert away: closed, nothing opened */
        return;
    }
    view_t target = ui.view == VIEW_OVERVIEW ? swipe_target(dir) : VIEW_COUNT;
    if (target != VIEW_COUNT) {
        open_view(target, opposite(dir));
        return;
    }
    /* Any swipe on a screen opened from the overview goes back, moving the way the finger went. */
    if (is_detail_view(ui.view)) {
        open_view(VIEW_OVERVIEW, opposite(dir));
    }
}

/* A tap is any press that ends without a swipe and before the long press: LVGL's own "short click" stops at
 * 400 ms, which makes slow taps go missing. */
static void on_touch(lv_event_t *event)
{
    if (ui.updating) {
        return; /* nothing to tap during an update */
    }
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        ui.press_start = now_ms();
        ui.long_press_done = false;
    }
    bool holding = code == LV_EVENT_PRESSING && !ui.long_press_done && ui.view != VIEW_SNAKE;
    if (holding && now_ms() - ui.press_start >= LONG_PRESS_MS) {
        ui.long_press_done = true;
        if (ui.cb.start_pairing != NULL) {
            ui.cb.start_pairing();
        }
    }
    if (code == LV_EVENT_CLICKED && !ui.long_press_done) {
        lv_point_t point;
        lv_indev_get_point(lv_indev_active(), &point);
        on_tap(&point);
    }
    if (code == LV_EVENT_GESTURE) {
        on_gesture();
    }
}

/* --- public ------------------------------------------------------------------------ */

void ui_init(const ui_callbacks_t *callbacks)
{
    ui.cb = *callbacks;
    ui.view = VIEW_COUNT;
    ui.act = -1;
    ui.brightness = -1;
    ui.swipe_view = VIEW_COUNT;
    ui.snake_high = -1;
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);
    static const lv_event_code_t TOUCH_EVENTS[] = {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_CLICKED,
                                                   LV_EVENT_GESTURE};
    for (size_t i = 0; i < sizeof(TOUCH_EVENTS) / sizeof(TOUCH_EVENTS[0]); i++) {
        lv_obj_add_event_cb(screen, on_touch, TOUCH_EVENTS[i], NULL);
    }
    ui.stage = box(screen);
    lv_obj_set_size(ui.stage, SCREEN_SIZE, SCREEN_SIZE);
    build_bar();
    build_toast();
    build_limit_overlay();
    build_battery_overlay(); /* above the limit card */
    build_volume_overlay();
    build_static();          /* above everything */
    ui.next_shift_at = now_ms() + SHIFT_EVERY_S * 1000;
    render();
    ui.tick_timer = lv_timer_create(tick, TICK_MS, NULL);
}

static void sync_clock(const frame_t *frame)
{
    if (frame->tz[0] != '\0' && strcmp(frame->tz, ui.frame.tz) != 0) {
        setenv("TZ", frame->tz, 1);
        tzset();
    }
    if (frame->time <= 0) {
        return;
    }
    int64_t drift = frame->time - (int64_t)time(NULL);
    if (drift > 2 || drift < -2) {
        struct timeval tv = {.tv_sec = (time_t)frame->time, .tv_usec = 0};
        settimeofday(&tv, NULL);
    }
}

/* A failed update stays on screen for a moment, then the normal screens come back. */
static void end_failed_update(lv_timer_t *timer)
{
    lv_timer_delete(timer);
    ui.failed_timer = NULL;
    if (ui.update_state != UI_UPDATE_FAILED) {
        return; /* a new attempt started meanwhile */
    }
    ui.updating = false;
    lv_timer_resume(ui.tick_timer);
    render();
}

void ui_set_update(ui_update_t state, int pct)
{
    bool starting = !ui.updating && state == UI_UPDATE_RUNNING;
    ui.update_state = state;
    ui.update_pct = state == UI_UPDATE_FAILED ? ui.update_pct : pct;
    ui.updating = true;
    if (starting) {
        stop_everything();
    }
    if (state == UI_UPDATE_FAILED && ui.failed_timer != NULL) {
        lv_timer_reset(ui.failed_timer); /* failed again: the full time from now */
    }
    if (state == UI_UPDATE_FAILED && ui.failed_timer == NULL) {
        ui.failed_timer = lv_timer_create(end_failed_update, UPDATE_FAILED_MS, NULL);
    }
    render();
}

void ui_apply_frame(const frame_t *frame)
{
    bool woke = ui.frame.valid && ui.frame.idle != IDLE_NONE && frame->idle == IDLE_NONE;
    bool screen_changed = frame->screen != ui.frame.screen;
    sync_clock(frame);
    bool new_alert = frame->ack[0] != '\0' && strcmp(frame->ack, ui.rest_ack) != 0;
    bool fresh_ack = frame->ack[0] != '\0' && strcmp(frame->ack, ui.frame.ack) != 0;
    if (ui.playing && fresh_ack) {
        stop_snake(); /* a new alert or card goes before the game */
    }
    if (ui.resting && (new_alert || frame->idle == IDLE_NIGHT)) {
        ui.resting = false; /* a new alert or limit card, or the night, ends the rest screen */
    }
    ui.frame = *frame;
    for (int i = 0; i < ui.face_count; i++) {
        wear(ui.faces[i]);
    }
    if (screen_changed) {
        ui.swipe_view = VIEW_COUNT;
    }
    render();
    maybe_pulse(frame);
    maybe_sound(frame);
    face_t *face = active_face();
    if (woke && face != NULL) {
        face_blink(face);
    }
}

static void link_sound(bool connected)
{
    uint32_t *last = &ui.link_sound_at[connected ? 1 : 0];
    uint32_t now = now_ms();
    if (*last != 0 && now - *last < LINK_SOUND_GAP_MS) {
        return;
    }
    *last = now;
    play_sound(connected ? UI_SOUND_CONNECTED : UI_SOUND_DISCONNECTED);
}

void ui_set_link(const ui_link_t *link)
{
    if (ui.link.connected && !link->connected) {
        ui.link_lost_at = now_ms();
    }
    if (ui.link.connected != link->connected) {
        link_sound(link->connected); /* silent after a restart: no frame yet */
    }
    bool found = !ui.link.connected && link->connected && ui.view == VIEW_CONNECT;
    if (found) {
        ui.celebrate_until = now_ms() + CELEBRATE_MS; /* a happy Bliep before the overview takes over */
    }
    ui.link = *link;
    render();
}

void ui_set_battery(const board_battery_t *battery)
{
    ui.bat = *battery;
    render();
    lv_obj_invalidate(ui.bat_box); /* the bolt comes and goes with charging */
}
