#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "face.h"

/* Cyberpunk fonts (tools/gen_fonts.sh): Orbitron (orb_) is digits-only at 13, 19 and from 31 up; Rajdhani raj_/rajb_. */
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
LV_FONT_DECLARE(orb_96);
LV_FONT_DECLARE(orb_118);
LV_FONT_DECLARE(rajb_13);
LV_FONT_DECLARE(rajb_14);
LV_FONT_DECLARE(raj_14);
LV_FONT_DECLARE(rajb_15);
LV_FONT_DECLARE(raj_15);
LV_FONT_DECLARE(raj_16);
LV_FONT_DECLARE(rajb_16);
LV_FONT_DECLARE(rajb_18);
LV_FONT_DECLARE(raj_19);
LV_FONT_DECLARE(raj_22);
LV_FONT_DECLARE(wi_16);
LV_FONT_DECLARE(wi_34);
LV_FONT_DECLARE(wi_52);

#define SCREEN_SIZE 480
#define PAD 20       /* dashboards */
#define PAD_WIDE 24  /* alerts, rest screens, connection */
#define BAR_H 20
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
#define COLOR_SUN 0xF9F002
#define COLOR_REST_SUN 0xB0A800
#define COLOR_TOAST_INK 0x001A20

#define TICK_MS 1000
#define LINK_GRACE_S 15
#define SWIPE_HOLD_MS 60000
#define WAKE_MS 60000
#define LONG_PRESS_MS 3000
#define SHIFT_EVERY_S 20
#define SHIFT_IDLE_S 5
#define STEP_MS 900
#define TOAST_MS 6000
#define NIGHT_BRIGHTNESS 3
#define REST_BRIGHTNESS_PCT 50
#define ATTENTION_BRIGHTNESS 100
#define PULSE_MS 600
#define PULSE_STEP_MS 40
#define BATTERY_LOW 20
#define BATTERY_CRITICAL 10
#define BATTERY_RESET 25
#define CARD_OPA 31 /* rgba(0,0,0,.12) */
#define SLIDE_MS 260
#define GLITCH_MS 240
#define GLITCH_BARS 3
/* Overview tiles that open a screen when tapped (x, y, w, h as in build_tile). */
#define TILE_Y 210
#define TILE_W 140
#define TILE_H 116
#define WX_X (PAD + 225) /* weather tile on the overview */
#define WX_Y 50
#define WX_W 215
#define WX_H 150
#define BLIEP_Y 336 /* Bliep tile on the overview */
#define BLIEP_H 120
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

typedef struct {
    lv_obj_t *root;
    lv_obj_t *label;
    lv_obj_t *value;
    lv_obj_t *dot;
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
    lv_obj_t *bar;
    lv_obj_t *bar_left;
    lv_obj_t *bar_bt;
    lv_obj_t *bat_box;
    lv_obj_t *bat_body;
    lv_obj_t *bat_nub;
    lv_obj_t *bat_fill;
    lv_obj_t *bat_bolt;
    lv_obj_t *bat_pct;

    /* overview */
    lv_obj_t *ov_clock;
    face_t *ov_tiny;
    lv_obj_t *ov_calm;
    lv_obj_t *ov_wx_label;
    lv_obj_t *ov_wx_icon;
    lv_obj_t *ov_wx_temp;
    lv_obj_t *ov_wx_line;
    lv_obj_t *ov_wx_precip;
    lv_obj_t *ov_wx_wind;
    lv_obj_t *ov_wx_range;
    tile_t ov_tiles[3];
    face_t *ov_face;
    lv_obj_t *ov_title;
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
    lv_obj_t *al_title;
    lv_obj_t *al_ago;
    alert_card_t al_cards[FRAME_CARDS];
    lv_obj_t *al_foot_left;
    lv_obj_t *al_foot_right;
    lv_obj_t *al_track;
    lv_obj_t *al_fill;
    lv_obj_t *al_tape[TAPE_STRIPES];
    lv_obj_t *al_confetti[CONFETTI_COUNT];

    /* rest, bored, night */
    lv_obj_t *rs_clock;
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

    /* connection */
    lv_obj_t *cn_ring;
    lv_obj_t *cn_rune;
    lv_obj_t *cn_title;
    lv_obj_t *cn_body;
    lv_obj_t *cn_chip;
    lv_obj_t *cn_rune_box;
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
    lv_obj_t *limit;
    lv_obj_t *limit_card;
    lv_obj_t *limit_fill;
    lv_obj_t *limit_title;
    lv_obj_t *limit_text;

    /* firmware update */
    lv_obj_t *up_title;
    lv_obj_t *up_fill;
    lv_obj_t *up_pct;
    lv_obj_t *up_note;
    face_t *up_face;
    bool updating;
    ui_update_t update_state;
    int update_pct;
    lv_timer_t *tick_timer;
    char limit_dismissed[96]; /* ack id of the limit card that was tapped away */

    face_t *faces[2]; /* faces of the visible view, freed when it is replaced */
    int face_count;

    frame_t frame;
    ui_link_t link;
    uint32_t link_lost_at;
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
    lv_obj_t *glitch_bars[GLITCH_BARS];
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

/* Upper-case tile label in HUD style: "// LOKALE TIJD" */
static lv_obj_t *caps(lv_obj_t *parent, const char *text)
{
    lv_obj_t *obj = label(parent, &rajb_13, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_label_set_text_fmt(obj, "// %s", text);
    return obj;
}

static void one_line(lv_obj_t *obj, int width)
{
    lv_obj_set_width(obj, width);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(lv_obj_get_style_text_font(obj, 0)));
}

static void set_text(lv_obj_t *obj, const char *text)
{
    if (strcmp(lv_label_get_text(obj), text) != 0) {
        lv_label_set_text(obj, text);
    }
}

static void set_color(lv_obj_t *obj, uint32_t color)
{
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
}

static void set_bg(lv_obj_t *obj, uint32_t color)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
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

/* Only the visible view exists: the C6 has too little RAM to keep every screen built. */
static lv_obj_t *view(uint32_t bg)
{
    lv_obj_t *obj = filled(ui.stage, bg, 0);
    lv_obj_set_size(obj, SCREEN_SIZE, SCREEN_SIZE);
    return obj;
}

static face_t *view_face(lv_obj_t *parent, int size)
{
    face_t *face = face_create(parent, size);
    if (ui.face_count < (int)(sizeof(ui.faces) / sizeof(ui.faces[0]))) {
        ui.faces[ui.face_count++] = face;
    }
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

/* Bluetooth rune, 9x13 */
static const lv_point_precise_t BT_SMALL[] = {{1, 3.5}, {8, 9.5}, {4.5, 12.5}, {4.5, 0.5}, {8, 3.5}, {1, 9.5}};
/* Bolt over the battery while charging */
static const lv_point_precise_t BOLT[] = {{13, 1}, {9, 6.5}, {14, 6.5}, {10, 12}};

static void build_bar(void)
{
    ui.bar = box(ui.stage);
    lv_obj_set_height(ui.bar, BAR_H);
    ui.bar_left = label(ui.bar, &rajb_15, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.bar_left, 1, 0);
    lv_obj_align(ui.bar_left, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *right = row(ui.bar, 6);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *bt = box(right);
    lv_obj_set_size(bt, 10, 14);
    ui.bar_bt = line(bt, BT_SMALL, 6, 2, COLOR_LABEL);

    ui.bat_box = box(right);
    lv_obj_set_size(ui.bat_box, 27, 13);
    ui.bat_body = box(ui.bat_box);
    lv_obj_set_size(ui.bat_body, 23, 13);
    lv_obj_set_style_border_width(ui.bat_body, 2, 0);
    lv_obj_set_style_radius(ui.bat_body, 3, 0);
    ui.bat_nub = filled(ui.bat_box, COLOR_LABEL, 1);
    lv_obj_set_size(ui.bat_nub, 2, 5);
    lv_obj_set_pos(ui.bat_nub, 24, 4);
    ui.bat_fill = filled(ui.bat_box, COLOR_GREEN, 2);
    lv_obj_set_pos(ui.bat_fill, 3, 3);
    lv_obj_set_size(ui.bat_fill, 17, 7);
    ui.bat_bolt = line(ui.bat_box, BOLT, 4, 2, COLOR_WHITE);
    ui.bat_pct = label(right, &rajb_15, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(ui.bat_pct, 1, 0);
}

static void style_bar(int pad, uint32_t color, uint32_t fill, const char *text)
{
    lv_obj_set_pos(ui.bar, pad, pad);
    lv_obj_set_width(ui.bar, SCREEN_SIZE - 2 * pad);
    set_text(ui.bar_left, text);
    set_color(ui.bar_left, color);
    set_color(ui.bat_pct, color);
    lv_obj_set_style_line_color(ui.bar_bt, lv_color_hex(color), 0);
    lv_obj_set_style_border_color(ui.bat_body, lv_color_hex(color), 0);
    set_bg(ui.bat_nub, color);

    const board_battery_t *bat = &ui.bat;
    bool show = bat->present && bat->percent >= 0;
    set_hidden(ui.bat_box, !show);
    set_hidden(ui.bat_pct, !show);
    if (!show) {
        return;
    }
    int pct = bat->percent > 100 ? 100 : bat->percent;
    lv_obj_set_width(ui.bat_fill, pct * 17 / 100 < 2 ? 2 : pct * 17 / 100);
    set_bg(ui.bat_fill, pct < BATTERY_LOW ? COLOR_RED : fill);
    set_hidden(ui.bat_bolt, !bat->charging);
    lv_obj_set_style_line_color(ui.bat_bolt, lv_color_hex(color), 0);
    char pct_text[16];
    snprintf(pct_text, sizeof(pct_text), "%d%%", pct);
    set_text(ui.bat_pct, pct_text);
}

/* --- overview ------------------------------------------------------------------------ */

static void build_tile(lv_obj_t *root, tile_t *t, int x, const char *name)
{
    t->root = tile(root, x, TILE_Y, TILE_W, TILE_H);
    lv_obj_set_style_pad_hor(t->root, 14, 0);
    lv_obj_set_style_pad_ver(t->root, 12, 0);
    t->label = caps(t->root, name);
    t->value = label(t->root, &orb_31, COLOR_WHITE);
    lv_obj_set_pos(t->value, 0, 26);
    lv_obj_t *bottom = row(t->root, 8);
    lv_obj_align(bottom, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    t->dot = dot(bottom, 8);
    t->text = label(bottom, &raj_15, COLOR_SECONDARY);
    one_line(t->text, 96);
}

static void build_overview(void)
{
    lv_obj_t *root = ui.views[VIEW_OVERVIEW] = view(0x000000);

    lv_obj_t *clock = tile(root, PAD, 50, 215, 150);
    lv_obj_set_style_pad_hor(clock, 16, 0);
    lv_obj_set_style_pad_ver(clock, 14, 0);
    caps(clock, "LOKALE TIJD");
    ui.ov_clock = label(clock, &orb_45, COLOR_WHITE);
    lv_obj_set_style_text_letter_space(ui.ov_clock, -1, 0);
    lv_obj_align(ui.ov_clock, LV_ALIGN_LEFT_MID, 0, 2);
    lv_obj_t *calm = row(clock, 8);
    lv_obj_align(calm, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    ui.ov_tiny = view_face(calm, FACE_SIZE_TINY);
    ui.ov_calm = label(calm, &raj_15, COLOR_SECONDARY);

    lv_obj_t *wx = tile(root, WX_X, WX_Y, WX_W, WX_H);
    lv_obj_set_style_pad_hor(wx, 16, 0);
    lv_obj_set_style_pad_ver(wx, 14, 0);
    ui.ov_wx_label = caps(wx, "WEER");
    one_line(ui.ov_wx_label, 183);
    lv_obj_t *now = row(wx, 10);
    lv_obj_align(now, LV_ALIGN_LEFT_MID, 0, -6); /* rain glyphs hang below the cloud: keep clear of the line below */
    ui.ov_wx_icon = label(now, &wi_52, COLOR_SUN);
    ui.ov_wx_temp = label(now, &orb_40, COLOR_WHITE);
    ui.ov_wx_line = row(wx, 4);
    lv_obj_align(ui.ov_wx_line, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_t *drop = label(ui.ov_wx_line, &wi_16, COLOR_BLUE);
    lv_label_set_text(drop, GLYPH_RAINDROP);
    ui.ov_wx_precip = label(ui.ov_wx_line, &raj_14, COLOR_SECONDARY);
    lv_obj_set_style_margin_right(ui.ov_wx_precip, 6, 0);
    lv_obj_t *wind = label(ui.ov_wx_line, &wi_16, COLOR_LABEL);
    lv_label_set_text(wind, GLYPH_WIND);
    ui.ov_wx_wind = label(ui.ov_wx_line, &raj_14, COLOR_SECONDARY);
    lv_obj_set_style_margin_right(ui.ov_wx_wind, 6, 0);
    ui.ov_wx_range = label(ui.ov_wx_line, &raj_14, COLOR_SECONDARY);

    build_tile(root, &ui.ov_tiles[0], PAD, "CLAUDE CODE");
    build_tile(root, &ui.ov_tiles[1], PAD + 150, "MIJN MR'S");
    build_tile(root, &ui.ov_tiles[2], PAD + 300, "PIPELINES");

    lv_obj_t *bliep = tile(root, PAD, BLIEP_Y, SCREEN_SIZE - 2 * PAD, BLIEP_H);
    lv_obj_set_style_pad_top(bliep, 7, 0);
    lv_obj_set_style_pad_left(bliep, 10, 0);
    lv_obj_set_style_pad_right(bliep, 18, 0);
    ui.ov_face = view_face(bliep, FACE_SIZE_TILE);
    lv_obj_t *text = column(bliep, 2);
    lv_obj_align(text, LV_ALIGN_LEFT_MID, FACE_SIZE_TILE + 14, -4);
    caps(text, "BLIEP");
    ui.ov_title = label(text, &orb_22, COLOR_IDLE);
    one_line(ui.ov_title, 290);
    ui.ov_sub = label(text, &raj_16, COLOR_SECONDARY);
    one_line(ui.ov_sub, 290);
}

static void render_tile(tile_t *t, const frame_tile_t *data)
{
    set_text(t->value, data->value);
    set_text(t->text, data->text);
    set_bg(t->dot, data->dot);
}

static void render_weather(void)
{
    const char *glyph = ui.frame.weather.valid ? weather_glyph(ui.frame.weather.icon) : NULL;
    set_text(ui.ov_wx_icon, glyph != NULL ? glyph : "");
    set_text(ui.ov_wx_temp, ui.frame.weather.valid ? ui.frame.weather.temp : "–");
    set_hidden(ui.ov_wx_line, !ui.frame.weather.valid);
    set_text(ui.ov_wx_precip, ui.frame.weather.precip);
    set_text(ui.ov_wx_wind, ui.frame.weather.wind);
    set_text(ui.ov_wx_range, ui.frame.weather.range);
    /* Rain during lunch replaces the tile label, in rain blue. */
    bool lunch = ui.frame.weather.lunch[0] != '\0';
    set_text(ui.ov_wx_label, lunch ? ui.frame.weather.lunch : "// WEER");
    set_color(ui.ov_wx_label, lunch ? COLOR_BLUE : COLOR_LABEL);
    lv_obj_set_style_text_font(ui.ov_wx_label, lunch ? &rajb_14 : &rajb_13, 0);
}

static void render_overview(void)
{
    char clock[8];
    format_clock(clock, sizeof(clock));
    style_bar(PAD, COLOR_LABEL, COLOR_GREEN, ui.frame.head);
    set_text(ui.ov_clock, clock);
    face_id_t mood = face_id_from_name(ui.frame.overview.mood);
    face_set(ui.ov_tiny, mood, ui.frame.overview.color);
    set_text(ui.ov_calm, ui.frame.overview.calm);
    render_weather();
    render_tile(&ui.ov_tiles[0], &ui.frame.overview.claude);
    render_tile(&ui.ov_tiles[1], &ui.frame.overview.mrs);
    render_tile(&ui.ov_tiles[2], &ui.frame.overview.pipes);
    face_set(ui.ov_face, mood, ui.frame.overview.color);
    set_text(ui.ov_title, ui.frame.overview.title);
    set_color(ui.ov_title, ui.frame.overview.color);
    set_text(ui.ov_sub, ui.frame.overview.sub);
}

/* --- sessions ------------------------------------------------------------------------ */

static void build_agent_row(lv_obj_t *parent, agent_row_t *a)
{
    a->row = row(parent, 8);
    lv_obj_set_size(a->row, lv_pct(100), 20);
    a->dot = dot(a->row, 6);
    a->name = label(a->row, &raj_16, COLOR_WHITE);
    lv_obj_set_flex_grow(a->name, 1);
    lv_label_set_long_mode(a->name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(a->name, lv_font_get_line_height(&raj_16));
    a->chip = label(a->row, &rajb_14, COLOR_BLUE);
    lv_obj_set_style_border_width(a->chip, 1, 0);
    lv_obj_set_style_radius(a->chip, 6, 0);
    lv_obj_set_style_pad_hor(a->chip, 6, 0);
    a->tokens = label(a->row, &orb_13, COLOR_WHITE);
    lv_obj_set_width(a->tokens, 52);
    lv_obj_set_style_text_align(a->tokens, LV_TEXT_ALIGN_RIGHT, 0);
}

static void build_sessions(void)
{
    lv_obj_t *root = ui.views[VIEW_SESSIONS] = view(0x000000);
    lv_obj_t *list = column(root, 8);
    lv_obj_set_pos(list, PAD, PAD + BAR_H + 8);
    lv_obj_set_width(list, SCREEN_SIZE - 2 * PAD);
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        session_card_t *c = &ui.ss_cards[i];
        c->card = tile(list, 0, 0, SCREEN_SIZE - 2 * PAD, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(c->card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(c->card, 4, 0);
        lv_obj_set_style_pad_hor(c->card, 14, 0);
        lv_obj_set_style_pad_ver(c->card, 10, 0);
        lv_obj_t *head = row(c->card, 8);
        lv_obj_set_size(head, lv_pct(100), 24);
        c->client = label(head, &orb_17, COLOR_WHITE);
        c->title = label(head, &raj_16, COLOR_LABEL);
        lv_obj_set_flex_grow(c->title, 1);
        lv_label_set_long_mode(c->title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(c->title, lv_font_get_line_height(&raj_16));
        c->badge = label(head, &rajb_13, 0x000000);
        lv_obj_set_style_text_letter_space(c->badge, 1, 0);
        lv_obj_set_style_bg_opa(c->badge, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(c->badge, 6, 0);
        lv_obj_set_style_pad_hor(c->badge, 7, 0);
        lv_obj_set_style_pad_ver(c->badge, 3, 0);
        for (int j = 0; j < FRAME_AGENTS; j++) {
            build_agent_row(c->card, &c->agents[j]);
        }
    }
    ui.ss_empty = label(root, &raj_19, COLOR_LABEL);
    lv_label_set_text(ui.ss_empty, "Geen lopende sessies");
    lv_obj_align(ui.ss_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ss_foot_left = label(root, &rajb_15, COLOR_LABEL);
    lv_obj_align(ui.ss_foot_left, LV_ALIGN_BOTTOM_LEFT, PAD, -PAD);
    ui.ss_foot_right = label(root, &rajb_15, COLOR_LABEL);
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
    lv_obj_set_style_border_color(a->chip, lv_color_hex(chip), 0);
    set_text(a->tokens, data->tokens);
    set_color(a->tokens, text);
}

static void render_sessions(void)
{
    style_bar(PAD, COLOR_LABEL, COLOR_GREEN, ui.frame.sessions.head);
    int count = ui.frame.sessions.count;
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        session_card_t *c = &ui.ss_cards[i];
        set_hidden(c->card, i >= count);
        if (i >= count) {
            continue;
        }
        const frame_session_t *s = &ui.frame.sessions.items[i];
        set_text(c->client, s->client);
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
        c->card = tile(list, 0, 0, SCREEN_SIZE - 2 * PAD, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(c->card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(c->card, 4, 0);
        lv_obj_set_style_pad_hor(c->card, 14, 0);
        lv_obj_set_style_pad_ver(c->card, 10, 0);
        lv_obj_t *head = row(c->card, 8);
        lv_obj_set_size(head, lv_pct(100), 24);
        c->big = label(head, &orb_17, COLOR_WHITE);
        c->tag = label(head, &raj_16, COLOR_LABEL);
        lv_obj_set_flex_grow(c->tag, 1);
        c->badge = label(head, &rajb_13, 0x000000);
        lv_obj_set_style_text_letter_space(c->badge, 1, 0);
        lv_obj_set_style_bg_opa(c->badge, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(c->badge, 6, 0);
        lv_obj_set_style_pad_hor(c->badge, 7, 0);
        lv_obj_set_style_pad_ver(c->badge, 3, 0);
        c->line = label(c->card, &raj_16, COLOR_SECONDARY);
        one_line(c->line, SCREEN_SIZE - 2 * PAD - 28);
    }
    ui.ls_empty = label(root, &raj_19, COLOR_LABEL);
    lv_obj_align(ui.ls_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ls_foot = label(root, &rajb_15, COLOR_LABEL);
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
    style_bar(PAD, COLOR_LABEL, COLOR_GREEN, list->head);
    for (int i = 0; i < FRAME_LIST; i++) {
        list_card_t *c = &ui.ls_cards[i];
        set_hidden(c->card, i >= list->count);
        if (i >= list->count) {
            continue;
        }
        const frame_row_t *r = &list->rows[i];
        set_text(c->big, r->big);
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
    h->time = label(h->col, &rajb_15, COLOR_LABEL);
    h->icon = label(h->col, &wi_34, COLOR_SECONDARY);
    h->temp = label(h->col, &orb_19, COLOR_WHITE);
    h->chance = label(h->col, &rajb_14, COLOR_BLUE);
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
    ui.wx_text = label(text, &raj_19, COLOR_WHITE);
    one_line(ui.wx_text, 206);
    ui.wx_range = label(text, &raj_16, COLOR_SECONDARY);
    one_line(ui.wx_range, 206);
    ui.wx_sun = label(text, &raj_16, COLOR_LABEL);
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
    ui.wx_note = label(rain, &rajb_15, COLOR_BLUE);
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
        lv_obj_t *mark = label(rain, &raj_14, COLOR_LABEL);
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
    style_bar(PAD, COLOR_LABEL, COLOR_GREEN, "WEER");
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
    b->reset = label(card, &rajb_15, COLOR_SECONDARY);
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
    ui.us_msg = label(ui.us_box, &rajb_18, COLOR_SECONDARY);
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
    style_bar(PAD, COLOR_LABEL, COLOR_GREEN, "CLAUDE USAGE");
    render_bar(&ui.us_bars[0], &ui.frame.usage.five);
    render_bar(&ui.us_bars[1], &ui.frame.usage.week);
    bool sweat = strcmp(ui.frame.usage.mood, "sweat") == 0;
    set_bg(ui.us_box, sweat ? 0x1F0D00 : COLOR_TILE);
    lv_obj_set_style_border_color(ui.us_box, lv_color_hex(sweat ? COLOR_ORANGE : COLOR_BORDER), 0);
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

static void build_alert(void)
{
    lv_obj_t *root = ui.views[VIEW_ALERT] = view(COLOR_RED);
    build_tape(root);
    build_confetti(root);

    /* Face + tag/title/time, then the cards: one column so long titles push the cards down. */
    lv_obj_t *content = column(root, 10);
    lv_obj_set_pos(content, PAD_WIDE, PAD_WIDE + BAR_H + 8);
    lv_obj_t *top = row(content, 12);
    ui.al_face = view_face(top, FACE_SIZE_ALERT);
    lv_obj_t *head = column(top, 6);
    ui.al_tag = label(head, &rajb_14, COLOR_RED);
    lv_obj_set_style_text_letter_space(ui.al_tag, 1, 0);
    lv_obj_set_style_bg_opa(ui.al_tag, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui.al_tag, 8, 0);
    lv_obj_set_style_pad_hor(ui.al_tag, 9, 0);
    lv_obj_set_style_pad_ver(ui.al_tag, 5, 0);
    ui.al_title = label(head, &orb_29, 0x000000);
    lv_obj_set_style_text_line_space(ui.al_title, -4, 0);
    ui.al_ago = label(head, &rajb_16, 0x000000);
    lv_obj_set_style_text_opa(ui.al_ago, 191, 0); /* .75 */

    lv_obj_t *cards = column(content, 8);
    for (int i = 0; i < FRAME_CARDS; i++) {
        alert_card_t *c = &ui.al_cards[i];
        c->card = filled(cards, 0x000000, 14);
        lv_obj_set_style_bg_opa(c->card, CARD_OPA, 0);
        lv_obj_set_size(c->card, SCREEN_SIZE - 2 * PAD_WIDE, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(c->card, 16, 0);
        lv_obj_set_style_pad_ver(c->card, 9, 0);
        lv_obj_set_flex_flow(c->card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(c->card, 2, 0);
        c->big = label(c->card, &orb_24, 0x000000);
        one_line(c->big, SCREEN_SIZE - 2 * PAD_WIDE - 32);
        c->small = label(c->card, &rajb_18, 0x000000);
        one_line(c->small, SCREEN_SIZE - 2 * PAD_WIDE - 32);
        lv_obj_set_style_text_opa(c->small, 204, 0); /* .8 */
    }

    ui.al_foot_left = label(root, &rajb_15, 0x000000);
    lv_obj_align(ui.al_foot_left, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 11));
    ui.al_foot_right = label(root, &rajb_15, 0x000000);
    lv_obj_set_style_text_opa(ui.al_foot_right, 191, 0);
    lv_obj_align(ui.al_foot_right, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -(PAD_WIDE + 11));
    ui.al_track = filled(root, 0x000000, 3);
    lv_obj_set_style_bg_opa(ui.al_track, CARD_OPA, 0);
    lv_obj_set_size(ui.al_track, SCREEN_SIZE - 2 * PAD_WIDE, 5);
    lv_obj_align(ui.al_track, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -PAD_WIDE);
    ui.al_fill = filled(ui.al_track, 0x000000, 3);
    lv_obj_set_style_bg_opa(ui.al_fill, LV_OPA_COVER, 0);
    lv_obj_set_height(ui.al_fill, 5);
}

static void render_progress(void)
{
    int width = SCREEN_SIZE - 2 * PAD_WIDE;
    int fill = width;
    if (ui.frame.alert.duration > 0 && time_known()) {
        int64_t left = ui.frame.alert.at + ui.frame.alert.duration - (int64_t)time(NULL);
        left = left < 0 ? 0 : left > ui.frame.alert.duration ? ui.frame.alert.duration : left;
        fill = (int)(left * width / ui.frame.alert.duration);
    }
    lv_obj_set_width(ui.al_fill, fill < 5 ? 5 : fill);
}

static void render_alert(void)
{
    uint32_t bg = ui.frame.alert.bg;
    uint32_t ink = ui.frame.alert.ink;
    char clock[8];
    char head[24];
    format_clock(clock, sizeof(clock));
    snprintf(head, sizeof(head), "MELDING · %s", clock);
    style_bar(PAD_WIDE, ink, ink, head);
    set_bg(ui.views[VIEW_ALERT], bg);
    face_set(ui.al_face, face_id_from_name(ui.frame.alert.mood), ink);
    set_text(ui.al_tag, ui.frame.alert.tag);
    set_color(ui.al_tag, bg);
    set_bg(ui.al_tag, ink);
    set_text(ui.al_title, ui.frame.alert.title);
    set_color(ui.al_title, ink);
    set_text(ui.al_ago, ui.frame.alert.ago);
    set_color(ui.al_ago, ink);
    for (int i = 0; i < FRAME_CARDS; i++) {
        alert_card_t *c = &ui.al_cards[i];
        set_hidden(c->card, i >= ui.frame.alert.card_count);
        if (i >= ui.frame.alert.card_count) {
            continue;
        }
        set_text(c->big, ui.frame.alert.cards[i].big);
        set_color(c->big, ink);
        set_text(c->small, ui.frame.alert.cards[i].small);
        set_color(c->small, ink);
        set_hidden(c->small, ui.frame.alert.cards[i].small[0] == '\0');
    }
    set_text(ui.al_foot_left, ui.frame.alert.foot_left);
    set_color(ui.al_foot_left, ink);
    set_text(ui.al_foot_right, ui.frame.alert.foot_right);
    set_color(ui.al_foot_right, ink);
    set_bg(ui.al_fill, ink);
    render_progress();

    bool tape = strcmp(ui.frame.alert.effect, "tape") == 0;
    for (int i = 0; i < TAPE_STRIPES; i++) {
        set_hidden(ui.al_tape[i], !tape);
        lv_obj_set_style_line_color(ui.al_tape[i], lv_color_hex(ink), 0);
    }
    bool confetti = strcmp(ui.frame.alert.effect, "confetti") == 0;
    const uint32_t colors[] = {ink, COLOR_WHITE, COLOR_YELLOW, COLOR_SKY};
    bool was_hidden = lv_obj_is_hidden(ui.al_confetti[0]);
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        set_hidden(ui.al_confetti[i], !confetti);
        lv_obj_set_style_line_color(ui.al_confetti[i], lv_color_hex(colors[CONFETTI[i].color]), 0);
    }
    if (confetti == was_hidden) {
        start_confetti(confetti);
    }
}

/* --- rest, bored, night ---------------------------------------------------------------- */

static void build_rest(void)
{
    lv_obj_t *root = ui.views[VIEW_REST] = view(0x000000);
    ui.rs_clock = label(root, &orb_96, COLOR_IDLE);
    lv_obj_set_style_text_letter_space(ui.rs_clock, -2, 0);
    lv_obj_set_pos(ui.rs_clock, PAD_WIDE - 4, 70);
    ui.rs_date = label(root, &raj_22, COLOR_LABEL);
    lv_obj_set_pos(ui.rs_date, PAD_WIDE, 192);
    lv_obj_t *wx = row(root, 8);
    lv_obj_set_pos(wx, PAD_WIDE, 228);
    ui.rs_wx_icon = label(wx, &wi_34, COLOR_REST_SUN);
    ui.rs_wx_temp = label(wx, &orb_19, COLOR_SECONDARY);
    ui.rs_wx_text = label(wx, &raj_19, COLOR_LABEL);

    lv_obj_t *left = column(root, 4);
    lv_obj_align(left, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 12));
    ui.rs_since = label(left, &rajb_15, COLOR_DIM);
    lv_obj_set_style_text_letter_space(ui.rs_since, 1, 0);
    lv_obj_t *quiet = label(left, &raj_15, COLOR_DIM);
    lv_label_set_text(quiet, "geen actieve sessies of meldingen");
    ui.rs_act = label(left, &raj_15, COLOR_LABEL);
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
    ui.bd_act = label(root, &raj_15, COLOR_LABEL);
    lv_obj_align(ui.bd_act, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -PAD_WIDE);
    lv_obj_t *hint = label(root, &raj_15, COLOR_DIM);
    lv_label_set_text(hint, "tik om wakker te maken");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
}

static void build_night(void)
{
    lv_obj_t *root = ui.views[VIEW_NIGHT] = view(0x000000);
    ui.nt_face = view_face(root, FACE_SIZE_REST);
    lv_obj_center(face_obj(ui.nt_face));
}

static void render_rest(void)
{
    char clock[8];
    char since[32];
    format_clock(clock, sizeof(clock));
    style_bar(PAD_WIDE, COLOR_DIM, COLOR_DIM, "RUSTSCHERM");
    set_text(ui.rs_clock, clock);
    set_text(ui.rs_date, ui.frame.rest.date);
    const char *glyph = ui.frame.weather.valid ? weather_glyph(ui.frame.weather.icon) : NULL;
    set_text(ui.rs_wx_icon, glyph != NULL ? glyph : "");
    set_text(ui.rs_wx_temp, ui.frame.weather.valid ? ui.frame.weather.temp : "");
    set_text(ui.rs_wx_text, ui.frame.rest.weather);
    snprintf(since, sizeof(since), "STIL SINDS %s", ui.frame.rest.since);
    set_text(ui.rs_since, since);
    set_text(ui.rs_act, ui.act >= 0 ? ACTS[ui.act].name : "");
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
    CONNECT_PAIR,
    CONNECT_LOST,
    CONNECT_OK,
} connect_mode_t;

#define CONNECT_SWAP_MS 350
#define CONNECT_HOLD_MS 1400
#define CELEBRATE_MS 2500

static void ring_cb(void *obj, int32_t value)
{
    lv_obj_set_style_border_opa((lv_obj_t *)obj, (lv_opa_t)value, 0);
}

/* --- firmware update ------------------------------------------------------------------- */

#define UPDATE_TRACK_W 360
#define UPDATE_FAILED_MS 5000

#define UPDATE_TRACK_Y 60
#define UPDATE_HAPPY_PCT 90

static void build_update(void)
{
    lv_obj_t *root = ui.views[VIEW_UPDATE] = view(0x000000);
    ui.up_title = label(root, &orb_24, COLOR_WHITE);
    lv_obj_align(ui.up_title, LV_ALIGN_CENTER, 0, -130);
    ui.up_pct = label(root, &orb_42, COLOR_BLUE);
    lv_obj_align(ui.up_pct, LV_ALIGN_CENTER, 0, -75);
    lv_obj_t *track = filled(root, COLOR_BORDER, 10);
    lv_obj_set_size(track, UPDATE_TRACK_W, 20);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, UPDATE_TRACK_Y);
    ui.up_fill = filled(track, COLOR_BLUE, 10);
    lv_obj_set_height(ui.up_fill, 20);
    /* Bliep rides along the bar: where he stands is how far the update is. */
    ui.up_face = view_face(root, FACE_SIZE_USAGE);
    ui.up_note = label(root, &rajb_18, COLOR_SECONDARY);
    lv_obj_align(ui.up_note, LV_ALIGN_CENTER, 0, 120);
}

static void render_update_face(int pct)
{
    face_id_t mood = pct >= UPDATE_HAPPY_PCT ? FACE_HAPPY : FACE_WORKING;
    uint32_t color = COLOR_BLUE;
    if (ui.update_state == UI_UPDATE_DONE) {
        mood = FACE_PARTY;
        color = COLOR_GREEN;
    }
    if (ui.update_state == UI_UPDATE_FAILED) {
        mood = FACE_FAILED;
        color = COLOR_RED;
    }
    face_set(ui.up_face, mood, color);
    int x = -UPDATE_TRACK_W / 2 + pct * UPDATE_TRACK_W / 100;
    lv_obj_align(face_obj(ui.up_face), LV_ALIGN_CENTER, x, UPDATE_TRACK_Y - 10 - FACE_SIZE_USAGE / 2);
}

static void render_update(void)
{
    static const char *const TITLES[] = {
        [UI_UPDATE_RUNNING] = "Bliep wordt bijgewerkt",
        [UI_UPDATE_DONE] = "Klaar",
        [UI_UPDATE_FAILED] = "Bijwerken mislukt",
    };
    static const char *const NOTES[] = {
        [UI_UPDATE_RUNNING] = "Laat de computer aan en dichtbij",
        [UI_UPDATE_DONE] = "Bliep start opnieuw",
        [UI_UPDATE_FAILED] = "De huidige versie blijft draaien",
    };
    char pct[8];
    int value = ui.update_pct < 0 ? 0 : ui.update_pct > 100 ? 100 : ui.update_pct;
    snprintf(pct, sizeof(pct), "%d%%", value);
    set_text(ui.up_title, TITLES[ui.update_state]);
    set_text(ui.up_pct, pct);
    set_text(ui.up_note, NOTES[ui.update_state]);
    set_bg(ui.up_fill, ui.update_state == UI_UPDATE_DONE ? COLOR_GREEN : COLOR_BLUE);
    set_hidden(ui.up_fill, value == 0);
    lv_obj_set_width(ui.up_fill, value * UPDATE_TRACK_W / 100 < 20 ? 20 : value * UPDATE_TRACK_W / 100);
    render_update_face(value);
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
    ui.cn_ring = box(root);
    lv_obj_set_size(ui.cn_ring, 176, 176);
    lv_obj_align(ui.cn_ring, LV_ALIGN_TOP_MID, 0, 57);
    lv_obj_set_style_radius(ui.cn_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ui.cn_ring, 3, 0);
    lv_obj_set_style_border_color(ui.cn_ring, lv_color_hex(COLOR_BLUE), 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.cn_ring);
    lv_anim_set_exec_cb(&anim, ring_cb);
    lv_anim_set_values(&anim, 30, 200);
    lv_anim_set_duration(&anim, 1200);
    lv_anim_set_reverse_duration(&anim, 1200);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);

    lv_obj_t *disc = tile(root, 0, 0, 150, 150);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 70);
    ui.cn_rune_box = box(disc);
    lv_obj_set_size(ui.cn_rune_box, 54, 78);
    lv_obj_center(ui.cn_rune_box);
    ui.cn_rune = line(ui.cn_rune_box, BT_BIG, 6, 7, COLOR_BLUE);
    ui.cn_crack = line(ui.cn_rune_box, CRACK, 5, 6, COLOR_TILE);
    /* The face gets its own box: the face animates its own opacity, the swap fades this box. */
    ui.cn_face_box = box(disc);
    lv_obj_set_size(ui.cn_face_box, FACE_SIZE_ALERT, FACE_SIZE_ALERT);
    lv_obj_center(ui.cn_face_box);
    ui.cn_face = view_face(ui.cn_face_box, FACE_SIZE_ALERT);
    /* Bluetooth badge on the happy face once connected */
    ui.cn_badge = filled(root, COLOR_GREEN, LV_RADIUS_CIRCLE);
    lv_obj_set_size(ui.cn_badge, 44, 44);
    lv_obj_align(ui.cn_badge, LV_ALIGN_TOP_MID, 52, 172);
    lv_obj_t *badge_rune = box(ui.cn_badge);
    lv_obj_set_size(badge_rune, 18, 26);
    lv_obj_center(badge_rune);
    line(badge_rune, BT_MID, 6, 3, 0x000000);
    ui.cn_mode = -1;

    ui.cn_title = label(root, &orb_24, COLOR_WHITE);
    lv_obj_align(ui.cn_title, LV_ALIGN_TOP_MID, 0, 254);
    ui.cn_body = label(root, &raj_19, COLOR_SECONDARY);
    lv_obj_set_width(ui.cn_body, SCREEN_SIZE - 2 * 48);
    lv_obj_set_style_text_align(ui.cn_body, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui.cn_body, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(ui.cn_body, LV_ALIGN_TOP_MID, 0, 298);
    ui.cn_chip = label(root, &rajb_16, COLOR_SECONDARY);
    lv_obj_set_style_text_letter_space(ui.cn_chip, 1, 0);
    lv_obj_set_style_bg_opa(ui.cn_chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.cn_chip, lv_color_hex(COLOR_TILE), 0);
    lv_obj_set_style_border_width(ui.cn_chip, 1, 0);
    lv_obj_set_style_border_color(ui.cn_chip, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_radius(ui.cn_chip, 12, 0);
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
    return ui.link.ever_connected ? CONNECT_LOST : CONNECT_SEARCH;
}

/* Bluetooth sign and Bliep take turns in the disc: the rune fades out while the face fades in. */
static void swap_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa(ui.cn_rune_box, (lv_opa_t)(LV_OPA_COVER - value), 0);
    lv_obj_set_style_opa(ui.cn_face_box, (lv_opa_t)value, 0);
}

static void start_swapping(void)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.cn_rune_box);
    lv_anim_set_exec_cb(&anim, swap_cb);
    lv_anim_set_values(&anim, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&anim, CONNECT_SWAP_MS);
    lv_anim_set_reverse_duration(&anim, CONNECT_SWAP_MS);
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
        [CONNECT_PAIR] = {COLOR_YELLOW, FACE_WAITING, "Koppelen", "Kies Bliep in de Bliep-app op je laptop en klik op Koppelen"},
        [CONNECT_LOST] = {COLOR_RED, FACE_ANGRY, "Verbinding kwijt", "Bliep probeert opnieuw te verbinden met je laptop"},
        [CONNECT_OK] = {COLOR_GREEN, FACE_HAPPY, "Verbonden!", "Even wachten op de eerste gegevens"},
    };
    ui.cn_mode = mode;
    uint32_t color = MODES[mode].color;
    face_set(ui.cn_face, MODES[mode].mood, color);
    set_text(ui.cn_title, MODES[mode].title);
    set_text(ui.cn_body, MODES[mode].body);
    lv_obj_set_style_line_color(ui.cn_rune, lv_color_hex(color), 0);
    lv_obj_set_style_border_color(ui.cn_ring, lv_color_hex(color), 0);
    set_hidden(ui.cn_crack, mode != CONNECT_LOST);
    set_hidden(ui.cn_badge, mode != CONNECT_OK);
    lv_anim_delete(ui.cn_rune_box, swap_cb);
    if (mode == CONNECT_OK) { /* connected: only the happy face, with the badge */
        swap_cb(NULL, LV_OPA_COVER);
        return;
    }
    swap_cb(NULL, LV_OPA_TRANSP);
    start_swapping();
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
    style_bar(PAD_WIDE, COLOR_LABEL, COLOR_GREEN, "BLUETOOTH");
    set_text(ui.cn_chip, chip);
    set_hidden(ui.cn_chip, chip[0] == '\0');
}

/* --- overlays -------------------------------------------------------------------------- */

static void build_toast(void)
{
    ui.toast = filled(lv_layer_top(), COLOR_BLUE, 16);
    lv_obj_set_size(ui.toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(ui.toast, 16, 0);
    lv_obj_set_style_pad_ver(ui.toast, 9, 0);
    lv_obj_align(ui.toast, LV_ALIGN_TOP_MID, 0, 14);
    ui.toast_text = label(ui.toast, &rajb_16, COLOR_TOAST_INK);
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
        set_text(ui.toast_text, ui.frame.toast.text);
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
    lv_obj_t *card = tile(*scrim, 0, 0, 360, 236);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border), 0);
    lv_obj_set_style_radius(card, 26, 0);
    lv_obj_center(card);
    lv_obj_t *hint = label(card, &raj_15, COLOR_LABEL);
    lv_label_set_text(hint, "Tik om te sluiten");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_hidden(*scrim, true);
    return card;
}

static void send_ack(const char *id);

static void build_limit_overlay(void)
{
    ui.limit_card = overlay_card(&ui.limit, COLOR_ORANGE);
    lv_obj_t *track = filled(ui.limit_card, COLOR_BORDER, 7);
    lv_obj_set_size(track, 200, 14);
    lv_obj_align(track, LV_ALIGN_TOP_MID, 0, 36);
    ui.limit_fill = filled(track, COLOR_ORANGE, 7);
    lv_obj_set_height(ui.limit_fill, 14);
    ui.limit_title = label(ui.limit_card, &orb_24, COLOR_WHITE);
    lv_obj_align(ui.limit_title, LV_ALIGN_TOP_MID, 0, 80);
    ui.limit_text = label(ui.limit_card, &rajb_18, COLOR_SECONDARY);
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
    uint32_t color = ui.frame.limit.pct >= LIMIT_URGENT ? COLOR_RED : COLOR_ORANGE;
    int pct = ui.frame.limit.pct > 100 ? 100 : ui.frame.limit.pct;
    lv_obj_set_style_border_color(ui.limit_card, lv_color_hex(color), 0);
    set_bg(ui.limit_fill, color);
    lv_obj_set_width(ui.limit_fill, pct * 2 < 14 ? 14 : pct * 2);
    set_text(ui.limit_title, ui.frame.limit.title);
    set_text(ui.limit_text, ui.frame.limit.line);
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
    lv_obj_set_size(ui.battery_fill, 10, 20);
    lv_obj_t *title = label(card, &orb_24, COLOR_WHITE);
    lv_label_set_text(title, "Batterij bijna leeg");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 80);
    ui.battery_text = label(card, &rajb_18, COLOR_SECONDARY);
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

static void render_battery_overlay(void)
{
    const board_battery_t *bat = &ui.bat;
    if (bat->charging || bat->usb || bat->percent >= BATTERY_RESET) {
        ui.battery_dismissed = 0;
    }
    if (ui.frame.demo != DEMO_BATTERY) {
        ui.battery_demo_dismissed = false;
    }
    bool show = battery_wanted();
    set_hidden(ui.battery, !show);
    if (!show) {
        return;
    }
    bool real = bat->present && bat->percent >= 0 && bat->percent < BATTERY_LOW;
    int pct = real ? bat->percent : 18; /* demo on a full battery: show a typical low value */
    char text[48];
    snprintf(text, sizeof(text), "Nog %d%% · sluit de USB-kabel aan", pct);
    set_text(ui.battery_text, text);
    lv_obj_set_width(ui.battery_fill, pct * 56 / 100 < 4 ? 4 : pct * 56 / 100);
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

/* --- idle acts ------------------------------------------------------------------------- */

static void stop_act(void)
{
    if (ui.act_timer != NULL) {
        lv_timer_delete(ui.act_timer);
        ui.act_timer = NULL;
    }
    if (ui.act_face != NULL) {
        face_move(ui.act_face, 0, 0, 0, 256);
        face_set(ui.act_face, FACE_IDLE, ui.act_color);
    }
    ui.act = -1;
    ui.act_face = NULL;
}

static void act_step(lv_timer_t *timer)
{
    const act_t *act = &ACTS[ui.act];
    if (ui.act_step >= act->count) {
        stop_act();
        ui.next_act_at = now_ms() + 20000 + (uint32_t)(rand() % 20000);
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
    if (!passed(ui.wake_until)) {
        return IDLE_NONE;
    }
    return ui.frame.idle;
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
    bool celebrating = ui.celebrate_until != 0 && !passed(ui.celebrate_until);
    if (!celebrating) {
        ui.celebrate_until = 0; /* 0 = off; a stale moment would wrap around after weeks of uptime */
    }
    if (connecting || demo || celebrating) {
        return VIEW_CONNECT;
    }
    if (ui.resting) {
        return VIEW_REST;
    }
    switch (effective_idle()) {
    case IDLE_NIGHT:
        return VIEW_NIGHT;
    case IDLE_REST:
        return VIEW_REST;
    case IDLE_BORED:
        return VIEW_BORED;
    default:
        break;
    }
    if (ui.frame.screen == SCREEN_ALERT) {
        return VIEW_ALERT;
    }
    if (ui.swipe_view != VIEW_COUNT && !passed(ui.swipe_until)) {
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
    int base = ui.frame.valid ? ui.frame.brightness : 60;
    int level = base;
    if (needs_attention(view)) {
        level = ATTENTION_BRIGHTNESS;
    }
    if (view == VIEW_REST || view == VIEW_BORED) {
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

/* --- glitch -------------------------------------------------------------------------- */

static void glitch_shift_cb(void *obj, int32_t step)
{
    static const int8_t OFFSETS[] = {0, 5, -4, 3, -2, 1, 0};
    lv_obj_set_style_translate_x((lv_obj_t *)obj, OFFSETS[step], 0);
}

static void glitch_end(lv_timer_t *timer)
{
    lv_timer_delete(timer);
    for (int i = 0; i < GLITCH_BARS; i++) {
        lv_obj_delete(ui.glitch_bars[i]);
        ui.glitch_bars[i] = NULL;
    }
}

/* A short cyberpunk glitch: the screen jitters sideways and neon bars flash across it. */
static void glitch(void)
{
    if (ui.glitch_bars[0] != NULL || ui.updating) {
        return;
    }
    for (int i = 0; i < GLITCH_BARS; i++) {
        lv_obj_t *bar = filled(lv_layer_top(), i % 2 ? COLOR_MAGENTA : COLOR_SKY, 0);
        lv_obj_set_style_bg_opa(bar, 200, 0);
        lv_obj_set_size(bar, 120 + rand() % 240, 2 + rand() % 4);
        lv_obj_set_pos(bar, rand() % (SCREEN_SIZE - 120), 40 + rand() % (SCREEN_SIZE - 80));
        ui.glitch_bars[i] = bar;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.stage);
    lv_anim_set_exec_cb(&anim, glitch_shift_cb);
    lv_anim_set_values(&anim, 0, 6);
    lv_anim_set_duration(&anim, GLITCH_MS);
    lv_anim_start(&anim);
    lv_timer_create(glitch_end, GLITCH_MS, NULL);
}

static bool calm_view(view_t view)
{
    return view == VIEW_NIGHT || view == VIEW_REST || view == VIEW_BORED || view == VIEW_UPDATE;
}

static void switch_view(view_t next)
{
    if (next == ui.view) {
        return;
    }
    stop_act();
    if (ui.view < VIEW_COUNT) {
        for (int i = 0; i < ui.face_count; i++) {
            face_destroy(ui.faces[i]);
        }
        lv_obj_delete(ui.views[ui.view]);
        ui.views[ui.view] = NULL;
    }
    ui.face_count = 0;
    bool glitchy = ui.view < VIEW_COUNT && !calm_view(next);
    BUILDERS[next]();
    slide_in(ui.views[next]);
    lv_obj_move_foreground(ui.bar);
    set_hidden(ui.bar, next == VIEW_NIGHT || next == VIEW_UPDATE);
    if (next == VIEW_REST || next == VIEW_BORED) {
        ui.next_act_at = now_ms() + 3000;
    }
    ui.view = next;
    if (glitchy) {
        glitch();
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
    default:
        return NULL;
    }
}

static void shift_stage(void)
{
    ui.shift_index = (ui.shift_index + 1) % (int)(sizeof(SHIFTS) / sizeof(SHIFTS[0]));
    lv_obj_set_pos(ui.stage, SHIFTS[ui.shift_index][0], SHIFTS[ui.shift_index][1]);
}

static void tick(lv_timer_t *timer)
{
    uint32_t now = now_ms();
    render();
    face_t *face = active_face();
    if (face != NULL && passed(ui.next_blink_at)) {
        face_blink(face);
        ui.next_blink_at = now + 4000 + (uint32_t)(rand() % 4000);
    }
    bool resting = ui.view == VIEW_REST || ui.view == VIEW_BORED;
    if (resting && ui.act < 0 && passed(ui.next_act_at)) {
        bool bored = ui.view == VIEW_BORED;
        start_act(bored ? ui.bd_face : ui.rs_face, bored ? COLOR_IDLE : COLOR_REST_FACE);
    }
    if (passed(ui.next_shift_at)) {
        shift_stage();
        ui.next_shift_at = now + (resting ? SHIFT_IDLE_S : SHIFT_EVERY_S) * 1000;
    }
}

/* --- brightness pulses ------------------------------------------------------------------- */

/* base -> 100 -> base ... ending on 100: one pulse per PULSE_MS, more pulses for more urgent alerts. */
static void pulse_step(lv_timer_t *timer)
{
    uint32_t t = now_ms() - ui.pulse_start;
    int base = ui.frame.brightness > 0 ? ui.frame.brightness : 60;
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
    if (!fresh || frame->pulses <= 0 || frame->idle == IDLE_NIGHT) {
        return;
    }
    strlcpy(ui.alert_ack, frame->ack, sizeof(ui.alert_ack));
    glitch();
    ui.pulse_start = now_ms();
    ui.pulse_length = (uint32_t)(frame->pulses * PULSE_MS - PULSE_MS / 2);
    if (ui.pulse_timer == NULL) {
        ui.pulse_timer = lv_timer_create(pulse_step, PULSE_STEP_MS, NULL);
    }
}

/* --- touch ------------------------------------------------------------------------- */

static void send(const char *json)
{
    if (ui.cb.send != NULL) {
        ui.cb.send(json);
    }
}

/* The id is escaped: a quote in it must not break the JSON, or the bridge drops the ack. */
static void send_ack(const char *id)
{
    char json[224] = "{\"t\":\"ack\",\"id\":\"";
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
    bool bliep = x >= 0 && x < SCREEN_SIZE - 2 * PAD && y >= BLIEP_Y && y < BLIEP_Y + BLIEP_H;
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

static void on_tap(const lv_point_t *point)
{
    if (dismiss_battery() || dismiss_limit()) {
        return;
    }
    view_t tile_target = ui.view == VIEW_OVERVIEW ? tile_at(point) : VIEW_COUNT;
    if (tile_target != VIEW_COUNT) {
        open_view(tile_target, LV_DIR_RIGHT);
        return;
    }
    if (ui.view == VIEW_MRS || ui.view == VIEW_PIPES || ui.view == VIEW_WEATHER) {
        open_view(VIEW_OVERVIEW, LV_DIR_LEFT);
        return;
    }
    if (ui.view == VIEW_REST || ui.view == VIEW_BORED || ui.view == VIEW_NIGHT) {
        wake();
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
    /* LVGL still reports a short click on release after a quick swipe: a swipe must never count as a tap. */
    lv_indev_wait_release(lv_indev_active());
    if (ui.view == VIEW_REST || ui.view == VIEW_BORED || ui.view == VIEW_NIGHT) {
        wake();
        return;
    }
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
    if (ui.view == VIEW_OVERVIEW && dir == LV_DIR_TOP) {
        go_to_rest();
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
    if (code == LV_EVENT_PRESSING && !ui.long_press_done && now_ms() - ui.press_start >= LONG_PRESS_MS) {
        ui.long_press_done = true;
        if (ui.cb.start_pairing != NULL) {
            ui.cb.start_pairing();
        }
    }
    if (code == LV_EVENT_SHORT_CLICKED) {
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
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);
    lv_obj_add_event_cb(screen, on_touch, LV_EVENT_ALL, NULL);
    ui.stage = box(screen);
    lv_obj_set_size(ui.stage, SCREEN_SIZE, SCREEN_SIZE);
    build_bar();
    build_toast();
    build_limit_overlay();
    build_battery_overlay(); /* above the limit card */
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
    if (state == UI_UPDATE_FAILED) {
        lv_timer_create(end_failed_update, UPDATE_FAILED_MS, NULL);
    }
    render();
}

void ui_apply_frame(const frame_t *frame)
{
    bool woke = ui.frame.valid && ui.frame.idle != IDLE_NONE && frame->idle == IDLE_NONE;
    bool screen_changed = frame->screen != ui.frame.screen;
    sync_clock(frame);
    bool new_alert = frame->ack[0] != '\0' && strcmp(frame->ack, ui.rest_ack) != 0;
    if (ui.resting && new_alert) {
        ui.resting = false; /* a new alert or limit card ends the rest screen */
    }
    ui.frame = *frame;
    if (screen_changed) {
        ui.swipe_view = VIEW_COUNT;
    }
    render();
    maybe_pulse(frame);
    face_t *face = active_face();
    if (woke && face != NULL) {
        face_blink(face);
    }
}

void ui_set_link(const ui_link_t *link)
{
    if (ui.link.connected && !link->connected) {
        ui.link_lost_at = now_ms();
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
}
