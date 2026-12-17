#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "termi.h"
#include "snake.h"

/* Fonts (tools/gen_fonts.sh) */
LV_FONT_DECLARE(wi_21);
LV_FONT_DECLARE(wi_34);
/* Outfit (outfit_ 800, outfit7_ 700) for time, headings and numbers; Nunito Sans (nunito_ 800, nunito7_ 700) for the
 * rest. Outfit 22, 30, 38, 46, 108 and 130 hold digits only. */
LV_FONT_DECLARE(outfit_18);
LV_FONT_DECLARE(outfit_20);
LV_FONT_DECLARE(outfit_22);
LV_FONT_DECLARE(outfit_26);
LV_FONT_DECLARE(outfit_30);
LV_FONT_DECLARE(outfit_32);
LV_FONT_DECLARE(outfit_34);
LV_FONT_DECLARE(outfit_36);
LV_FONT_DECLARE(outfit_38);
LV_FONT_DECLARE(outfit_40);
LV_FONT_DECLARE(outfit_46);
LV_FONT_DECLARE(outfit_108);
LV_FONT_DECLARE(outfit_130);
LV_FONT_DECLARE(outfit7_15);
LV_FONT_DECLARE(outfit7_24);
LV_FONT_DECLARE(nunito_15);
LV_FONT_DECLARE(nunito_16);
LV_FONT_DECLARE(nunito7_15);
LV_FONT_DECLARE(nunito7_17);
LV_FONT_DECLARE(nunito7_20);
LV_FONT_DECLARE(wi_52);

#define SCREEN_SIZE 480
#define PAD 22       /* dashboards */
#define LIST_PAD 20  /* session, MR and pipeline lists */
#define LIST_BAR_H 8 /* progress bar of a running pipeline in the list */
#define PAD_WIDE 24  /* alerts, rest screens, connection */
#define BAR_H 20
#define BAR_BAND_GAP 4 /* black strip below the bar text */
#define TILE_RADIUS 20

/* Palette (HANDOFF.md §5; keep in step with the colours in bridge/bliep/screen.py) */
#define COLOR_BG 0x140B2E
#define COLOR_INK 0x140B2E /* dark text on a coloured bar or badge */
#define COLOR_TILE 0x221650
#define COLOR_TRACK 0x33246B
#define COLOR_WHITE 0xF4F0FF
#define COLOR_LABEL 0xA99BD6
#define COLOR_DIM 0x6E62A0
#define COLOR_BORDER COLOR_TRACK
#define COLOR_LIME 0xC6F432
#define COLOR_BORED_CLOCK 0x2A1C5C /* the big time behind Termi when he is bored */
#define COLOR_VIOLET 0x8B5CF6
#define COLOR_BLACK 0x000000
#define COLOR_RED 0xFF4D5E
#define COLOR_ORANGE 0xFFA23A
#define COLOR_YELLOW 0xFFD03A
#define COLOR_CYAN 0x7FE3F0 /* Bluetooth (same as CYAN in the bridge) */

#define TICK_MS 1000
#define LINK_GRACE_S 15
#define SWIPE_HOLD_MS 60000
#define WAKE_MS 60000
#define LONG_PRESS_MS 3000
#define MAX_AHEAD_MS 600000 /* no "next ..." moment is planned further ahead: one that is, is stale (wraparound) */
#define BLINK_MS 4000       /* Termi blinks every 4 to 8 s */
#define ACT_START_MS 3000   /* first idle act this long after the rest or bored screen appears */
#define ACT_PAUSE_MS 20000  /* then one every 20 to 40 s */
#define OVERLAY_W 360
#define OVERLAY_H 236
#define OVERLAY_RADIUS 28
#define LIMIT_TRACK_W 200
#define BATTERY_FILL_W 56
#define SHIFT_EVERY_S 20
#define SHIFT_IDLE_S 5
#define STEP_MS 900
#define TOAST_MS 6000
#define TOAST_OUT_MS 220     /* a toast swiped away flies off in the swipe's direction */
#define ALERT_IN_MS 420      /* a new alert: the hero drops in from above, the cards rise from below */
#define ALERT_IN_STAGGER 70
#define VOLUME_SHOW_MS 1500 /* the volume bar after a button press */
#define VOLUME_BAR_W 180
#define VOLUME_BAR_H 14
#define VOLUME_EDGE 6        /* the black edge under the white card, like a shadow */
#define VOLUME_TRACK 0xE4DEF5 /* the empty part of the bar */
#define NIGHT_BRIGHTNESS 3
#define REST_BRIGHTNESS_PCT 50
#define CAMERA_AGENDA_H 84 /* the next appointment at the bottom of the camera screen */
#define ATTENTION_BRIGHTNESS 100
#define PULSE_MS 1200 /* one breath of an alert: up and down again */
#define FADE_MS 500   /* every other change of brightness fades in this */
#define BRIGHTNESS_STEP_MS 20
#define BATTERY_LOW 20
#define BATTERY_CRITICAL 10
#define BATTERY_RESET 25
#define CARD_OPA 31 /* rgba(0,0,0,.12) */
#define ALERT_HERO_RADIUS 26 /* the coloured card on top of an alert */
#define ALERT_FULL_RADIUS 22 /* the dark cards on a full-colour alert */
#define ALERT_NUMBER 34      /* numbered sessions on "Claude wacht op jou" */
#define ALERT_CHIPS_TEXT (SCREEN_SIZE - 2 * PAD - 8 - 4 * 14) /* text room of both pills: minus gap and padding */
#define ALERT_QUESTION_PAD 12
/* Buttons: big enough for a finger on the small screen (72 px is about 6 mm). */
#define BUTTON_H 72
#define BUTTON_RADIUS 20
#define BUTTON_GAP 16
#define ALERT_BUTTON_Y (PAD + 30) /* allow/deny and the button: from the bottom, above the footer */
#define AGENDA_MEET_W 104         /* the Meet button fills the right of the agenda tile */
#define AGENDA_MEET_INSET 6
#define AGENDA_TEXT_W 286 /* title and line, clear of the Meet button */
#define ALERT_FOOT_H 19
#define REST_CLOCK_Y 77
#define BORED_CLOCK_Y 168
#define ALERT_FOOT_OPA 178 /* the right of the footer on a full-colour alert: .7 */
#define SLIDE_MS 260
/* Overview: status card, Termi, three tiles and the clock tile; x, y, w, h also for the taps. */
#define OV_CARD_Y (PAD + BAR_H + 10)
#define OV_CARD_H 80
#define OV_CARD_RADIUS 24
#define OV_ICON 52
#define TILE_Y 294
#define TILE_W 140
#define TILE_H 92
#define TILE_GAP 8
#define TERMI_Y 155 /* centred between the card and the tiles */
#define AGENDA_UP_Y 167 /* the appointment centred where Termi was, when a deploy takes the tiles */
#define DEPLOY_TRACK_W 120
#define CLOCK_Y 396
#define CLOCK_H 62
#define WX_X (PAD + 180) /* the weather half of the clock tile: a tap opens the weather screen */
#define WX_Y CLOCK_Y
#define WX_W (SCREEN_SIZE - PAD - WX_X)
#define WX_H CLOCK_H
#define WX_LINE_MAX 170 /* weather or lunch lines after the temperature, clear of the clock */
#define USAGE_BOX_H 79
#define COLOR_DOT_RING 0x33295D /* white at 8 % over a tile, around a tile's dot */
#define COLOR_SWEAT_BG 0x3A2412
#define COLOR_SWEAT_TEXT 0xFFE1C2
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
    termi_mood_t mood;
    int8_t dx;
    int8_t dy;
    int8_t rotation; /* degrees */
    uint8_t grow;    /* percent above 100 */
} act_step_t;

/* Timing and moves from steps() in the rest screen design */
static const act_step_t ACT_LOOK[] = {
    {TERMI_IDLE, 0, 0, 0, 0}, {TERMI_LOOK_LEFT, -12, 0, 0, 0}, {TERMI_LOOK_RIGHT, 12, 0, 0, 0},
    {TERMI_BLINK, 0, 0, 0, 0}, {TERMI_IDLE, 0, 0, 0, 0},
};
static const act_step_t ACT_WHISTLE[] = {
    {TERMI_WHISTLE, 0, -6, -5, 0}, {TERMI_WHISTLE, 0, 0, 5, 0}, {TERMI_WHISTLE, 0, -6, -5, 0}, {TERMI_WHISTLE, 0, 0, 5, 0},
};
static const act_step_t ACT_BOUNCE[] = {
    {TERMI_HAPPY, 0, -40, 0, 0}, {TERMI_HAPPY, 0, 0, 0, 0}, {TERMI_HAPPY, 0, -22, 0, 0}, {TERMI_HAPPY, 0, 0, 0, 0},
};
static const act_step_t ACT_DOZE[] = {
    {TERMI_YAWN, 0, 0, 0, 6}, {TERMI_BLINK, 0, 0, 0, 0}, {TERMI_SLEEP, 0, 0, 0, 0}, {TERMI_SLEEP, 0, 0, 0, 0},
};

typedef struct {
    const char *name;
    const act_step_t *steps;
    int count;
} act_t;

static const act_t ACTS[] = {
    {"Termi kijkt rond", ACT_LOOK, sizeof(ACT_LOOK) / sizeof(ACT_LOOK[0])},
    {"Termi fluit een deuntje", ACT_WHISTLE, sizeof(ACT_WHISTLE) / sizeof(ACT_WHISTLE[0])},
    {"Termi stuitert", ACT_BOUNCE, sizeof(ACT_BOUNCE) / sizeof(ACT_BOUNCE[0])},
    {"Termi dut in", ACT_DOZE, sizeof(ACT_DOZE) / sizeof(ACT_DOZE[0])},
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

/* Confetti dots on good news (design/screens): x, y, size, colour {violet, ink, white} */
static const struct {
    int16_t x, y;
    uint8_t size;
    uint8_t color;
} CONFETTI[] = {
    {300, 56, 14, 0}, {420, 90, 10, 1}, {380, 330, 18, 0}, {60, 380, 12, 1},
    {250, 300, 8, 0}, {440, 175, 12, 2}, {150, 405, 9, 2},
};
#define CONFETTI_COUNT (int)(sizeof(CONFETTI) / sizeof(CONFETTI[0]))
#define CONFETTI_BOB 6 /* px up and down */

typedef struct {
    lv_obj_t *root;
    lv_obj_t *accent;
    lv_obj_t *label;
    lv_obj_t *value;
    lv_obj_t *text;
} tile_t;

typedef struct {
    lv_obj_t *row;
    lv_obj_t *dot;
    lv_obj_t *name;
    lv_obj_t *model;
} agent_row_t;

#define TASK_BLOCKS 12 /* a block per task; a longer list shares them out */

typedef struct {
    lv_obj_t *card;
    lv_obj_t *client;
    lv_obj_t *title;
    lv_obj_t *badge;
    lv_obj_t *meta; /* the main agent's model, its tokens and how long it works, waits or is done */
    lv_obj_t *model_dot;
    lv_obj_t *model;
    lv_obj_t *meta_text;
    lv_obj_t *detail; /* what a waiting session asks */
    lv_obj_t *task;   /* Claude's task list: "2/5", the step underway and the time left */
    lv_obj_t *task_count;
    lv_obj_t *task_step;
    lv_obj_t *task_eta;
    lv_obj_t *task_blocks;
    lv_obj_t *task_block[TASK_BLOCKS];
    agent_row_t agents[FRAME_AGENTS];
} session_card_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *number; /* "Claude wacht op jou" numbers its sessions */
    lv_obj_t *big;
    lv_obj_t *small;
    lv_obj_t *right; /* a time, or on a full-colour alert a pill */
    lv_obj_t *right_text;
} alert_card_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *big;
    lv_obj_t *tag;
    lv_obj_t *badge;
    lv_obj_t *line;
    lv_obj_t *track; /* progress of a running pipeline */
    lv_obj_t *fill;
} list_card_t;

typedef struct {
    lv_obj_t *col;
    lv_obj_t *time;
    lv_obj_t *icon;
    lv_obj_t *temp;
    lv_obj_t *chance;
} hour_col_t;

typedef struct {
    lv_obj_t *ring; /* two rings: the time passed outside, the use inside */
    lv_obj_t *pct;
    lv_obj_t *time; /* "tijd 84%": names the outer ring */
    lv_obj_t *reset;
    lv_obj_t *pace; /* a chip: where the use ends up at the reset at this pace */
    lv_obj_t *pace_text;
    frame_bar_t data; /* what the rings draw */
} usage_bar_t;

static struct {
    ui_callbacks_t cb;
    lv_obj_t *stage;
    lv_obj_t *views[VIEW_COUNT];

    /* status bar */
    lv_obj_t *bar_band; /* black strip behind the bar, so it reads on any screen colour */
    lv_obj_t *bar;
    lv_obj_t *bar_left;
    lv_obj_t *bat_box; /* the battery icon, with a lightning bolt drawn through it while charging */
    lv_obj_t *bat_outline;
    lv_obj_t *bat_nub;
    lv_obj_t *bat_fill_obj;
    lv_obj_t *bat_pct;
    uint32_t bat_fill; /* colour of the charge on this screen */
    int bat_step;      /* while charging: cells lit on top of the level, running up */

    /* overview */
    lv_obj_t *ov_card;
    lv_obj_t *ov_check;
    lv_obj_t *ov_mark;
    lv_obj_t *ov_title;
    lv_obj_t *ov_sub;
    termi_t *ov_face;
    tile_t ov_tiles[3];
    lv_obj_t *ov_deploy; /* a running deploy takes the bottom row; an appointment then goes where Termi was */
    lv_obj_t *ov_dp_title;
    lv_obj_t *ov_dp_pct;
    lv_obj_t *ov_dp_track;
    lv_obj_t *ov_dp_fill;
    lv_obj_t *ov_dp_line;
    lv_obj_t *ov_agenda; /* replaces the three tiles when an appointment is near */
    lv_obj_t *ov_ag_title;
    lv_obj_t *ov_ag_line;
    lv_obj_t *ov_ag_meet; /* a tap here opens the Meet, elsewhere on the tile dismisses the appointment */
    lv_obj_t *ov_clock;
    lv_obj_t *ov_wx_icon;
    lv_obj_t *ov_wx_temp;
    lv_obj_t *ov_wx_line;

    /* sessions */
    session_card_t ss_cards[FRAME_SESSIONS];
    lv_obj_t *ss_empty;
    lv_obj_t *ss_foot_left;
    lv_obj_t *ss_tokens;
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
    termi_t *us_face;
    lv_obj_t *us_msg;

    /* alert */
    int al_style;          /* layout * 4 + numbered * 2 + compact the view is styled for; -1: not yet */
    lv_obj_t *al_content;  /* everything under the status bar, in a column */
    lv_obj_t *al_hero;     /* Termi with tag and title */
    termi_t *al_face;
    lv_obj_t *al_head;
    lv_obj_t *al_tag;
    lv_obj_t *al_title;
    lv_obj_t *al_chips; /* centre layout: the first card as two pills */
    lv_obj_t *al_chip_big;
    lv_obj_t *al_chip_big_text;
    lv_obj_t *al_chip_small;
    lv_obj_t *al_chip_small_text;
    alert_card_t al_cards[FRAME_CARDS];
    lv_obj_t *al_question; /* what Claude asks, under the cards */
    lv_obj_t *al_question_text;
    int al_question_key;   /* cards and buttons the question was measured for */
    int al_question_lines; /* lines of it that fit; 0: no room */
    int al_confetti_cards; /* cards the confetti was placed around; -1: not yet */
    lv_obj_t *al_foot_left;
    lv_obj_t *al_foot_right;
    lv_obj_t *al_button;
    lv_obj_t *al_button_text;
    lv_obj_t *al_deny; /* buttons on a permission prompt; a swipe answers too */
    lv_obj_t *al_allow;
    lv_obj_t *al_confetti[CONFETTI_COUNT];

    /* rest, bored, night */
    lv_obj_t *rs_clock;
    lv_obj_t *rs_date;
    lv_obj_t *rs_wx_icon;
    lv_obj_t *rs_wx_temp;
    lv_obj_t *rs_wx_text;
    lv_obj_t *rs_since;
    lv_obj_t *rs_act;
    termi_t *rs_face;
    lv_obj_t *bd_clock;
    lv_obj_t *bd_act;
    termi_t *bd_face;
    termi_t *nt_face;
    lv_obj_t *cm_rec;
    lv_obj_t *cm_since;
    lv_obj_t *cm_hint;
    lv_obj_t *cm_agenda; /* the next appointment, when it is within 30 minutes */
    lv_obj_t *cm_ag_title;
    lv_obj_t *cm_ag_line;
    termi_t *cm_face;

    /* connection */
    lv_obj_t *cn_rune;
    lv_obj_t *cn_disc;     /* the tile in the state's colour */
    lv_obj_t *cn_pulse[2]; /* rings that swell out of the tile while it searches */
    lv_obj_t *cn_title;
    lv_obj_t *cn_body;
    lv_obj_t *cn_chip; /* the board's name in a pill */
    lv_obj_t *cn_chip_text;
    lv_obj_t *cn_rune_box;
    lv_point_precise_t cn_rune_pts[6]; /* the rune and its crack as the morph turns and shrinks them */
    lv_point_precise_t cn_crack_pts[5];
    lv_obj_t *cn_face_box;
    lv_obj_t *cn_crack;
    lv_obj_t *cn_badge;
    termi_t *cn_face;
    int cn_mode; /* connect_mode_t shown, -1 = none yet */
    uint32_t celebrate_until;

    /* overlays */
    lv_obj_t *toast;
    lv_obj_t *toast_title;
    lv_obj_t *toast_text;
    char toast_id[32];
    char al_shown[96]; /* the alert that last made its entrance: a new one animates in, one swiped back to not */
    uint32_t toast_until;
    lv_point_t press_point; /* where the finger came down: a swipe on the toast closes it */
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
    lv_obj_t *up_state; /* the state in a pill, top right */
    lv_obj_t *up_state_text;
    lv_obj_t *up_fill;
    lv_obj_t *up_pct;
    lv_obj_t *up_note;
    termi_t *up_face;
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
    lv_obj_t *volume_fill;
    lv_timer_t *volume_timer;

    termi_t *faces[2]; /* faces of the visible view, freed when it is replaced */
    int face_count;

    frame_t frame;
    ui_link_t link;
    uint32_t link_lost_at;
    uint32_t link_sound_at[2]; /* when the disconnected [0] and connected [1] sounds last played */
    board_battery_t bat;
    view_t view;
    int brightness; /* the level wanted, -1: set it again */
    int lit;        /* the level on the panel now, -1: unknown */
    lv_timer_t *fade_timer;
    int fade_from;
    int fade_to;
    uint32_t fade_start;
    view_t swipe_view; /* VIEW_COUNT: no swipe active */
    lv_dir_t slide_from; /* side the next view slides in from, LV_DIR_NONE = no animation */
    uint32_t swipe_until;
    uint32_t wake_until;
    uint32_t press_start;
    bool long_press_done;
    int act;
    int act_step;
    termi_t *act_face;
    lv_timer_t *act_timer;
    uint32_t next_act_at;
    uint32_t next_blink_at;
    uint32_t next_shift_at;
    int shift_index;
    lv_timer_t *pulse_timer;
    uint32_t pulse_start;
    uint32_t pulse_length;
    char alert_ack[96];
    char snoozed[96]; /* ack id of the alert put off with a swipe down, until it is gone from the frames */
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
    lv_obj_t *sn_result;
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

/* Small upper-case name at the top of a tile, e.g. "KOMENDE UREN" */
static lv_obj_t *caps(lv_obj_t *parent, const char *text)
{
    lv_obj_t *obj = label(parent, &nunito_15, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_label_set_text(obj, text);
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

static lv_obj_t *tile(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = filled(parent, COLOR_TILE, TILE_RADIUS);
    lv_obj_set_style_border_color(obj, lv_color_hex(COLOR_BORDER), 0); /* shown only where a tile asks for a border */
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

static termi_t *view_face(lv_obj_t *parent, int size)
{
    if (ui.face_count >= (int)(sizeof(ui.faces) / sizeof(ui.faces[0]))) {
        LV_LOG_ERROR("a view has at most two faces");
        abort(); /* a bug in a builder: a face that is not tracked would never be freed */
    }
    termi_t *face = termi_create(parent, size);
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

/* Battery icon as in the designs (27 x 13): an outline with a nub, filled for the charge. */
#define BAT_W 23
#define BAT_H 13
#define BAT_FILL_W 17 /* inside the outline */
#define BAT_CELLS 5   /* while charging the fill runs up in fifths */
#define BAT_RUN_MS 450
#define BOLT_EDGE 4 /* px of dark edge around the bolt, so it reads over the fill and the outline */
#define BOLT_WIDTH 2

static void bolt_draw(lv_event_t *event);
static void bolt_room(lv_event_t *event);
static void battery_run(lv_timer_t *timer);

static void build_bar(void)
{
    ui.bar_band = filled(ui.stage, COLOR_BG, 0);
    lv_obj_set_width(ui.bar_band, SCREEN_SIZE);
    ui.bar = box(ui.stage);
    lv_obj_set_height(ui.bar, BAR_H);
    ui.bar_left = label(ui.bar, &nunito_15, COLOR_LABEL);
    lv_obj_align(ui.bar_left, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *right = row(ui.bar, 6);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
    ui.bat_box = box(right);
    lv_obj_set_size(ui.bat_box, BAT_W + 4, BAT_H);
    lv_obj_add_event_cb(ui.bat_box, bolt_draw, LV_EVENT_DRAW_POST, NULL);
    lv_obj_add_event_cb(ui.bat_box, bolt_room, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    ui.bat_outline = box(ui.bat_box);
    lv_obj_set_size(ui.bat_outline, BAT_W, BAT_H);
    lv_obj_set_style_radius(ui.bat_outline, 4, 0);
    lv_obj_set_style_border_width(ui.bat_outline, 2, 0);
    ui.bat_nub = filled(ui.bat_box, COLOR_LABEL, 1);
    lv_obj_set_size(ui.bat_nub, 2, 5);
    lv_obj_set_pos(ui.bat_nub, BAT_W + 1, 4);
    ui.bat_fill_obj = filled(ui.bat_box, COLOR_LIME, 2);
    lv_obj_set_pos(ui.bat_fill_obj, 3, 3);
    lv_obj_set_height(ui.bat_fill_obj, BAT_H - 6);
    ui.bat_pct = label(right, &nunito_15, COLOR_LABEL);
    lv_timer_create(battery_run, BAT_RUN_MS, NULL);
}

/* Charging: a yellow lightning bolt with a dark edge, drawn through the battery. */
static void bolt_draw(lv_event_t *event)
{
    if (!ui.bat.charging) {
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(event), &a);
    int cx = (a.x1 + a.x2 - 4) / 2;
    int cy = (a.y1 + a.y2) / 2;
    const lv_point_precise_t bolt[] = {{cx + 4, cy - 8}, {cx - 3, cy + 1}, {cx + 3, cy - 1}, {cx - 4, cy + 8}};
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.round_start = true;
    line.round_end = true;
    for (int pass = 0; pass < 2; pass++) { /* the edge first, the bolt on top */
        line.color = lv_color_hex(pass == 0 ? COLOR_INK : COLOR_YELLOW);
        line.width = pass == 0 ? BOLT_WIDTH + BOLT_EDGE : BOLT_WIDTH;
        for (int i = 0; i < 3; i++) {
            line.p1 = bolt[i];
            line.p2 = bolt[i + 1];
            lv_draw_line(lv_event_get_layer(event), &line);
        }
    }
}

/* The bolt reaches above and below the battery. */
static void bolt_room(lv_event_t *event)
{
    lv_event_set_ext_draw_size(event, BOLT_EDGE + 4);
}

/* All fifths lit, but not full yet: the last one is still filling. */
static bool last_cell_filling(void)
{
    return (ui.bat.percent + 19) / 20 >= BAT_CELLS && ui.bat.percent < 100;
}

static void render_battery_cells(void)
{
    const board_battery_t *bat = &ui.bat;
    bool show = bat->present && bat->percent >= 0;
    set_hidden(ui.bat_pct, !show);
    set_hidden(ui.bat_box, !show);
    int pct = bat->percent > 100 ? 100 : bat->percent < 0 ? 0 : bat->percent;
    int width = pct * BAT_FILL_W / 100;
    if (bat->charging) { /* the fill runs up in fifths from the level; once full the last fifth blinks */
        int lit = (pct + 19) / 20;
        int shown = last_cell_filling() ? lit - ui.bat_step : lit + ui.bat_step;
        width = (shown > BAT_CELLS ? BAT_CELLS : shown) * BAT_FILL_W / BAT_CELLS;
    }
    set_hidden(ui.bat_fill_obj, width == 0);
    lv_obj_set_width(ui.bat_fill_obj, width);
    set_bg(ui.bat_fill_obj, pct < BATTERY_LOW ? COLOR_RED : ui.bat_fill);
    char pct_text[16];
    snprintf(pct_text, sizeof(pct_text), "%d%%", pct);
    set_text(ui.bat_pct, pct_text);
}

/* While charging the fill runs up from the level to full, again and again; once all fifths are lit the last one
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

/* Status bar: context on the left (date or screen), the battery on the right, in color; fill: the battery's charge.
 * The band behind it takes the screen's background, so nothing that slides or scrolls shows through. */
static void style_bar(int pad, uint32_t color, uint32_t fill, const char *text)
{
    lv_obj_set_height(ui.bar_band, pad + BAR_H + BAR_BAND_GAP);
    set_bg(ui.bar_band, lv_color_to_u32(lv_obj_get_style_bg_color(ui.views[ui.view], 0)) & 0xFFFFFF);
    lv_obj_set_pos(ui.bar, pad, pad);
    lv_obj_set_width(ui.bar, SCREEN_SIZE - 2 * pad);
    set_text(ui.bar_left, text);
    set_color(ui.bar_left, color);
    set_color(ui.bat_pct, color);
    set_border_color(ui.bat_outline, color);
    set_bg(ui.bat_nub, color);
    ui.bat_fill = fill;
    render_battery_cells();
}

/* --- overview ------------------------------------------------------------------------ */

/* Bottom-row tile: a coloured dot with the name, a big value and a line under it. */
static void build_tile(lv_obj_t *root, tile_t *t, int x, const char *name)
{
    t->root = tile(root, x, TILE_Y, TILE_W, TILE_H);
    lv_obj_set_style_pad_hor(t->root, 14, 0);
    lv_obj_set_style_pad_ver(t->root, 10, 0);
    lv_obj_t *head = row(t->root, 6);
    lv_obj_set_overflow_visible(head, true); /* the ring around the dot */
    t->accent = dot(head, 9);
    lv_obj_set_style_outline_width(t->accent, 3, 0);
    lv_obj_set_style_outline_color(t->accent, lv_color_hex(COLOR_DOT_RING), 0);
    t->label = label(head, &nunito_15, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(t->label, 1, 0);
    lv_label_set_text(t->label, name);
    t->value = label(t->root, &outfit_30, COLOR_WHITE);
    lv_obj_set_pos(t->value, 0, 20);
    t->text = label(t->root, &nunito7_15, COLOR_LABEL);
    one_line(t->text, TILE_W - 28);
    lv_obj_align(t->text, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

/* A pill: a label on a rounded colour, sized to its text (chips, states, "Tik voor nog een potje"). */
static lv_obj_t *pill(lv_obj_t *parent, uint32_t bg, uint32_t ink, const char *text, lv_obj_t **label_out)
{
    lv_obj_t *obj = filled(parent, bg, LV_RADIUS_CIRCLE);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(obj, 18, 0);
    lv_obj_set_style_pad_ver(obj, 8, 0);
    lv_obj_t *text_label = label(obj, &nunito_16, ink);
    lv_label_set_text(text_label, text);
    if (label_out != NULL) {
        *label_out = text_label;
    }
    return obj;
}

/* A button: a coloured block with dark text in the middle (Meet, allow and deny). */
static lv_obj_t *button(lv_obj_t *parent, uint32_t bg, int w, int h, const char *text, lv_obj_t **label_out)
{
    lv_obj_t *obj = filled(parent, bg, BUTTON_RADIUS);
    lv_obj_set_size(obj, w, h);
    lv_obj_t *text_label = label(obj, &outfit_20, COLOR_INK);
    lv_label_set_text(text_label, text);
    lv_obj_center(text_label);
    if (label_out != NULL) {
        *label_out = text_label;
    }
    return obj;
}

/* A wide tile in place of the three small ones: a small upper-case name, a title and a line. */
static lv_obj_t *wide_tile(lv_obj_t *root, const char *name, lv_obj_t **title, lv_obj_t **line, uint32_t accent)
{
    lv_obj_t *obj = tile(root, PAD, TILE_Y, SCREEN_SIZE - 2 * PAD, TILE_H);
    lv_obj_set_style_pad_hor(obj, 18, 0);
    lv_obj_set_style_pad_ver(obj, 12, 0);
    lv_obj_t *head = label(obj, &nunito_15, accent);
    lv_obj_set_style_text_letter_space(head, 1, 0);
    lv_label_set_text(head, name);
    *title = label(obj, &outfit_20, COLOR_WHITE);
    one_line(*title, 300);
    lv_obj_set_pos(*title, 0, 20);
    *line = label(obj, &nunito7_15, COLOR_LABEL);
    one_line(*line, 300); /* clear of the percentage */
    lv_obj_align(*line, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_hidden(obj, true);
    return obj;
}

static void build_agenda_tile(lv_obj_t *root)
{
    ui.ov_agenda = wide_tile(root, "VOLGENDE AFSPRAAK", &ui.ov_ag_title, &ui.ov_ag_line, COLOR_LABEL);
    one_line(ui.ov_ag_title, AGENDA_TEXT_W);
    one_line(ui.ov_ag_line, AGENDA_TEXT_W);
    ui.ov_ag_meet = button(ui.ov_agenda, COLOR_LIME, AGENDA_MEET_W, TILE_H - 2 * AGENDA_MEET_INSET, "Meet", NULL);
    lv_obj_set_style_radius(ui.ov_ag_meet, TILE_RADIUS - AGENDA_MEET_INSET, 0);
    /* over the tile's padding, to its edge minus the inset */
    lv_obj_align(ui.ov_ag_meet, LV_ALIGN_RIGHT_MID, lv_obj_get_style_pad_right(ui.ov_agenda, 0) - AGENDA_MEET_INSET, 0);
}

static void build_deploy_tile(lv_obj_t *root)
{
    ui.ov_deploy = wide_tile(root, "DEPLOY · PRODUCTIE", &ui.ov_dp_title, &ui.ov_dp_line, COLOR_YELLOW);
    ui.ov_dp_pct = label(ui.ov_deploy, &outfit_30, COLOR_WHITE);
    lv_obj_align(ui.ov_dp_pct, LV_ALIGN_TOP_RIGHT, 0, -4);
    ui.ov_dp_track = filled(ui.ov_deploy, COLOR_TRACK, 4);
    lv_obj_set_size(ui.ov_dp_track, DEPLOY_TRACK_W, 8);
    lv_obj_align(ui.ov_dp_track, LV_ALIGN_BOTTOM_RIGHT, 0, -4);
    ui.ov_dp_fill = filled(ui.ov_dp_track, COLOR_YELLOW, 4);
    lv_obj_set_height(ui.ov_dp_fill, 8);
}

/* The status card: a lime (or yellow, orange, red) card with a check or "!" and what Termi is up to. */
typedef struct {
    lv_obj_t *card;
    lv_obj_t *check; /* in the icon: a check line, or a sign */
    lv_obj_t *mark;
    lv_obj_t *title;
    lv_obj_t *sub;
} status_card_t;

/* The card on top of the overview: an icon in a dark square, a title and a line, in ink on the card's colour.
 * Toasts look the same. */
static status_card_t status_card(lv_obj_t *parent, uint32_t color, const char *mark)
{
    status_card_t c;
    c.card = filled(parent, color, OV_CARD_RADIUS);
    lv_obj_set_pos(c.card, PAD, OV_CARD_Y);
    lv_obj_set_size(c.card, SCREEN_SIZE - 2 * PAD, OV_CARD_H);
    lv_obj_t *icon = filled(c.card, COLOR_INK, 16);
    lv_obj_set_size(icon, OV_ICON, OV_ICON);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 18, 0);
    static const lv_point_precise_t CHECK[] = {{18, 26}, {23, 32}, {34, 20}};
    c.check = line(icon, CHECK, 3, 4, color);
    c.mark = label(icon, &outfit_26, color);
    lv_label_set_text(c.mark, mark);
    lv_obj_center(c.mark);
    int text_x = 18 + OV_ICON + 14;
    c.title = label(c.card, &outfit_26, COLOR_INK);
    one_line(c.title, SCREEN_SIZE - 2 * PAD - text_x - 18);
    lv_obj_set_pos(c.title, text_x, 12);
    c.sub = label(c.card, &nunito7_15, COLOR_INK);
    one_line(c.sub, SCREEN_SIZE - 2 * PAD - text_x - 18);
    lv_obj_set_pos(c.sub, text_x, 44);
    return c;
}

static void build_status_card(lv_obj_t *root)
{
    status_card_t c = status_card(root, COLOR_LIME, "!");
    ui.ov_card = c.card;
    ui.ov_check = c.check;
    ui.ov_mark = c.mark;
    ui.ov_title = c.title;
    ui.ov_sub = c.sub;
}

static void build_overview(void)
{
    lv_obj_t *root = ui.views[VIEW_OVERVIEW] = view(COLOR_BG);
    build_status_card(root);
    ui.ov_face = view_face(root, TERMI_SIZE_OVERVIEW);
    lv_obj_set_pos(termi_obj(ui.ov_face), (SCREEN_SIZE - TERMI_SIZE_OVERVIEW) / 2, TERMI_Y);

    build_tile(root, &ui.ov_tiles[0], PAD, "CLAUDE");
    build_tile(root, &ui.ov_tiles[1], PAD + TILE_W + TILE_GAP, "MR'S");
    build_tile(root, &ui.ov_tiles[2], PAD + 2 * (TILE_W + TILE_GAP), "PIPELINES");
    build_agenda_tile(root);
    build_deploy_tile(root);

    lv_obj_t *clock = tile(root, PAD, CLOCK_Y, SCREEN_SIZE - 2 * PAD, CLOCK_H);
    lv_obj_set_style_radius(clock, 22, 0);
    lv_obj_set_style_pad_hor(clock, 18, 0);
    ui.ov_clock = label(clock, &outfit_38, COLOR_WHITE);
    lv_obj_align(ui.ov_clock, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *weather = row(clock, 6);
    lv_obj_align(weather, LV_ALIGN_RIGHT_MID, 0, 0);
    ui.ov_wx_icon = label(weather, &wi_21, COLOR_LIME);
    ui.ov_wx_temp = label(weather, &outfit7_24, COLOR_WHITE);
    ui.ov_wx_line = label(weather, &nunito7_15, COLOR_LABEL);
    at_most(ui.ov_wx_line, WX_LINE_MAX); /* a long lunch text must not run into the clock */
    lv_obj_set_height(ui.ov_wx_line, LV_SIZE_CONTENT); /* two short lines read better than one long one */
    lv_obj_set_style_max_height(ui.ov_wx_line, 2 * lv_font_get_line_height(&nunito7_15), 0);
}

static void render_tile(tile_t *t, const frame_tile_t *data)
{
    set_text(t->value, data->value);
    set_text(t->text, data->text);
    set_bg(t->accent, data->dot);
}

static void render_weather(void)
{
    const char *glyph = ui.frame.weather.valid ? weather_glyph(ui.frame.weather.icon) : NULL;
    set_text(ui.ov_wx_icon, glyph != NULL ? glyph : "");
    set_text(ui.ov_wx_temp, ui.frame.weather.valid ? ui.frame.weather.temp : "");
    /* Rain during lunch replaces the weather line, in yellow. */
    bool lunch = ui.frame.weather.lunch[0] != '\0';
    char text[sizeof(ui.frame.weather.text)];
    strlcpy(text, ui.frame.weather.valid ? ui.frame.weather.text : "", sizeof(text));
    static const char JOINT[] = " · ";
    char *joint = strstr(text, JOINT); /* "half bewolkt · 20% regen" on two lines */
    if (joint != NULL) {
        joint[0] = '\n';
        memmove(joint + 1, joint + strlen(JOINT), strlen(joint + strlen(JOINT)) + 1);
    }
    set_text(ui.ov_wx_line, lunch ? ui.frame.weather.lunch : text);
    set_color(ui.ov_wx_line, lunch ? COLOR_YELLOW : COLOR_LABEL);
}

/* "DI 8 DEC" in the status bar */
static void format_date(char *out, size_t size)
{
    static const char *const DAYS[] = {"ZO", "MA", "DI", "WO", "DO", "VR", "ZA"};
    static const char *const MONTHS[] = {"JAN", "FEB", "MRT", "APR", "MEI", "JUN", "JUL", "AUG", "SEP", "OKT", "NOV", "DEC"};
    if (!time_known()) {
        snprintf(out, size, "OVERZICHT");
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    snprintf(out, size, "%s %d %s", DAYS[tm.tm_wday], tm.tm_mday, MONTHS[tm.tm_mon]);
}

static void render_deploy_tile(void)
{
    char pct[8];
    char line[80];
    snprintf(pct, sizeof(pct), "%d%%", ui.frame.deploy.pct);
    set_text(ui.ov_dp_pct, pct);
    snprintf(line, sizeof(line), "%s · %s", ui.frame.deploy.title, ui.frame.deploy.ref);
    set_text(ui.ov_dp_title, line);
    snprintf(line, sizeof(line), "%s · %s", ui.frame.deploy.stage, ui.frame.deploy.job);
    set_text(ui.ov_dp_line, line);
    int pct_value = ui.frame.deploy.pct < 0 ? 0 : ui.frame.deploy.pct > 100 ? 100 : ui.frame.deploy.pct;
    lv_obj_set_width(ui.ov_dp_fill, pct_value * DEPLOY_TRACK_W / 100);
    set_hidden(ui.ov_dp_fill, pct_value == 0);
}

/* Bottom row: the three status tiles, or a running deploy, or a near appointment. With both a deploy and an
 * appointment the appointment goes where Termi was. */
static void render_middle_row(void)
{
    bool deploy = ui.frame.deploy.valid;
    bool near = ui.frame.agenda.valid;
    for (int i = 0; i < 3; i++) {
        set_hidden(ui.ov_tiles[i].root, deploy || near);
    }
    set_hidden(ui.ov_deploy, !deploy);
    set_hidden(termi_obj(ui.ov_face), deploy && near);
    set_hidden(ui.ov_agenda, !near);
    lv_obj_set_y(ui.ov_agenda, deploy ? AGENDA_UP_Y : TILE_Y);
    if (deploy) {
        render_deploy_tile();
    }
    if (!near) {
        return;
    }
    char line[64];
    snprintf(line, sizeof(line), "%s · %s", ui.frame.agenda.when, ui.frame.agenda.in);
    set_text(ui.ov_ag_title, ui.frame.agenda.title);
    set_text(ui.ov_ag_line, line);
    set_hidden(ui.ov_ag_meet, !ui.frame.agenda.meet);
}

/* A check while all is well, "!" when something needs a look; the card takes the colour the bridge gives. */
static void render_status_card(termi_mood_t mood)
{
    uint32_t color = ui.frame.overview.color;
    bool fine = mood == TERMI_IDLE || mood == TERMI_WORKING || mood == TERMI_HAPPY || mood == TERMI_PARTY;
    set_bg(ui.ov_card, color);
    set_line_color(ui.ov_check, color);
    set_color(ui.ov_mark, color);
    set_hidden(ui.ov_check, !fine);
    set_hidden(ui.ov_mark, fine);
    set_text(ui.ov_title, ui.frame.overview.title);
    set_text(ui.ov_sub, ui.frame.overview.sub);
}

static void render_overview(void)
{
    char text[16];
    format_date(text, sizeof(text));
    style_bar(PAD, COLOR_LABEL, COLOR_LIME, text);
    format_clock(text, sizeof(text));
    set_text(ui.ov_clock, text);
    render_weather();
    render_middle_row();
    if (!lv_obj_is_hidden(ui.ov_tiles[0].root)) {
        render_tile(&ui.ov_tiles[0], &ui.frame.overview.claude);
        render_tile(&ui.ov_tiles[1], &ui.frame.overview.mrs);
        render_tile(&ui.ov_tiles[2], &ui.frame.overview.pipes);
    }
    termi_mood_t mood = termi_mood_from_name(ui.frame.overview.mood);
    termi_set(ui.ov_face, mood);
    render_status_card(mood);
}

/* --- sessions ------------------------------------------------------------------------ */

#define SESSION_GAP 10 /* CARD_GAP in the bridge, which works out how many cards and rows fit */
#define SESSION_STRIPE_W 4
#define SESSION_FRAME_W 2
#define SESSION_TEXT_X 20 /* from the card's left edge */
#define AGENT_ROW_H 20
#define AGENT_INDENT 4
#define TASK_BLOCK_H 8
#define TASK_BLOCK_GAP 4

/* A running subagent, indented under its session: a dot and the model in the model's colour, what it does in white */
static void build_agent_row(lv_obj_t *parent, agent_row_t *a)
{
    a->row = row(parent, 8);
    lv_obj_set_size(a->row, lv_pct(100), AGENT_ROW_H);
    lv_obj_set_style_pad_left(a->row, AGENT_INDENT, 0);
    a->dot = dot(a->row, 7);
    a->name = label(a->row, &nunito7_15, COLOR_WHITE);
    lv_obj_set_flex_grow(a->name, 1);
    lv_label_set_long_mode(a->name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(a->name, lv_font_get_line_height(&nunito7_15));
    a->model = label(a->row, &nunito7_15, COLOR_LABEL);
}

static void render_agent(agent_row_t *a, const frame_agent_t *data)
{
    set_bg(a->dot, data->model_color);
    set_text(a->name, data->name);
    set_text(a->model, data->model);
    set_color(a->model, data->model_color);
}

/* Dark text on a coloured pill, e.g. "WACHT" or "OPEN" */
static lv_obj_t *badge(lv_obj_t *parent)
{
    lv_obj_t *obj = label(parent, &nunito_15, COLOR_INK);
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(obj, 9, 0);
    lv_obj_set_style_pad_ver(obj, 3, 0);
    return obj;
}

/* A card in the session or MR/pipeline list: a column with a head row of big text, grey text and a badge. */
static lv_obj_t *list_card(lv_obj_t *list, lv_obj_t **head)
{
    lv_obj_t *card = tile(list, 0, 0, SCREEN_SIZE - 2 * LIST_PAD, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 4, 0);
    lv_obj_set_style_pad_hor(card, 14, 0);
    lv_obj_set_style_pad_ver(card, 10, 0);
    *head = row(card, 8);
    lv_obj_set_size(*head, lv_pct(100), 24);
    lv_obj_set_style_margin_bottom(*head, 2, 0);
    return card;
}

/* The grey text next to the big one takes the rest of the row, cut off with dots */
static lv_obj_t *head_text(lv_obj_t *head)
{
    lv_obj_t *obj = label(head, &nunito7_15, COLOR_LABEL);
    lv_obj_set_flex_grow(obj, 1);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(&nunito7_15));
    return obj;
}

#define HEAD_BIG_MAX 220 /* client or MR title in a card head, so the badge always fits */

/* Claude's task list: "2/5", the step underway and the time left, with a block per task under it */
static void build_task(session_card_t *c)
{
    c->task = row(c->card, 8);
    lv_obj_set_size(c->task, lv_pct(100), lv_font_get_line_height(&nunito7_17));
    lv_obj_set_style_margin_top(c->task, 2, 0);
    c->task_count = label(c->task, &outfit7_15, COLOR_LIME);
    c->task_step = label(c->task, &nunito7_17, COLOR_WHITE);
    lv_obj_set_flex_grow(c->task_step, 1);
    lv_label_set_long_mode(c->task_step, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(c->task_step, lv_font_get_line_height(&nunito7_17));
    c->task_eta = label(c->task, &nunito7_15, COLOR_LIME);
    c->task_blocks = row(c->card, TASK_BLOCK_GAP);
    lv_obj_set_size(c->task_blocks, lv_pct(100), TASK_BLOCK_H);
    lv_obj_set_style_margin_bottom(c->task_blocks, 2, 0);
    for (int i = 0; i < TASK_BLOCKS; i++) {
        c->task_block[i] = filled(c->task_blocks, COLOR_TRACK, TASK_BLOCK_H / 2);
        lv_obj_set_height(c->task_block[i], TASK_BLOCK_H);
        lv_obj_set_flex_grow(c->task_block[i], 1);
    }
}

static void render_task(session_card_t *c, const frame_session_t *s)
{
    bool has_task = s->task_total > 0;
    set_hidden(c->task, !has_task);
    set_hidden(c->task_blocks, !has_task);
    if (!has_task) {
        return;
    }
    char count[12];
    snprintf(count, sizeof(count), "%d/%d", s->task_done, s->task_total);
    set_text(c->task_count, count);
    set_text(c->task_step, s->task_step);
    set_text(c->task_eta, s->task_eta);
    /* a block per task; a longer list shares the blocks out */
    int blocks = s->task_total < TASK_BLOCKS ? s->task_total : TASK_BLOCKS;
    int done = s->task_done * blocks / s->task_total;
    for (int i = 0; i < TASK_BLOCKS; i++) {
        set_hidden(c->task_block[i], i >= blocks);
        set_bg(c->task_block[i], i < done ? COLOR_LIME : i == done ? COLOR_WHITE : COLOR_TRACK);
    }
}

static void build_session_card(lv_obj_t *list, session_card_t *c)
{
    lv_obj_t *head;
    c->card = list_card(list, &head);
    c->client = label(head, &outfit_20, COLOR_WHITE);
    at_most(c->client, HEAD_BIG_MAX);
    c->title = head_text(head);
    lv_obj_set_style_text_font(c->title, &nunito7_17, 0);
    lv_obj_set_height(c->title, lv_font_get_line_height(&nunito7_17));
    c->badge = badge(head);
    c->meta = row(c->card, 6);
    lv_obj_set_size(c->meta, lv_pct(100), lv_font_get_line_height(&nunito7_15));
    c->model_dot = dot(c->meta, 7);
    c->model = label(c->meta, &nunito7_15, COLOR_LABEL);
    c->meta_text = label(c->meta, &nunito7_15, COLOR_LABEL);
    lv_obj_set_flex_grow(c->meta_text, 1);
    lv_label_set_long_mode(c->meta_text, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(c->meta_text, lv_font_get_line_height(&nunito7_15));
    c->detail = label(c->card, &nunito7_15, COLOR_YELLOW);
    one_line(c->detail, 0);
    lv_obj_set_width(c->detail, lv_pct(100));
    build_task(c);
    for (int j = 0; j < FRAME_AGENTS; j++) {
        build_agent_row(c->card, &c->agents[j]);
    }
}

static void build_sessions(void)
{
    lv_obj_t *root = ui.views[VIEW_SESSIONS] = view(COLOR_BG);
    lv_obj_t *list = column(root, SESSION_GAP);
    lv_obj_set_pos(list, LIST_PAD, LIST_PAD + BAR_H + 8);
    lv_obj_set_width(list, SCREEN_SIZE - 2 * LIST_PAD);
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        build_session_card(list, &ui.ss_cards[i]);
    }
    ui.ss_empty = label(root, &nunito7_15, COLOR_LABEL);
    lv_label_set_text(ui.ss_empty, "Geen lopende sessies");
    lv_obj_align(ui.ss_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ss_foot_left = label(root, &nunito7_15, COLOR_LABEL);
    lv_obj_align(ui.ss_foot_left, LV_ALIGN_BOTTOM_LEFT, LIST_PAD, -LIST_PAD);
    ui.ss_foot_right = row(root, 4);
    lv_obj_align(ui.ss_foot_right, LV_ALIGN_BOTTOM_RIGHT, -LIST_PAD, -LIST_PAD);
    lv_label_set_text(label(ui.ss_foot_right, &nunito7_15, COLOR_LABEL), "totaal");
    ui.ss_tokens = label(ui.ss_foot_right, &outfit7_15, COLOR_WHITE);
    lv_label_set_text(label(ui.ss_foot_right, &nunito7_15, COLOR_LABEL), "tokens");
}

/* The state in a stripe down the left; a waiting session gets a whole frame, it asks for you */
static void render_session_frame(lv_obj_t *card, uint32_t color, bool waiting)
{
    lv_border_side_t side = waiting ? LV_BORDER_SIDE_FULL : LV_BORDER_SIDE_LEFT;
    int width = waiting ? SESSION_FRAME_W : SESSION_STRIPE_W;
    if (lv_obj_get_style_border_side(card, 0) != side || lv_obj_get_style_border_width(card, 0) != width) {
        lv_obj_set_style_border_side(card, side, 0);
        lv_obj_set_style_border_width(card, width, 0);
        lv_obj_set_style_pad_left(card, SESSION_TEXT_X - width, 0); /* the text starts at the same place in each card */
    }
    set_border_color(card, color);
}

static void render_session(session_card_t *c, const frame_session_t *s)
{
    bool done = strcmp(s->badge, "KLAAR") == 0;
    render_session_frame(c->card, s->badge_color, s->detail[0] != '\0');
    set_text(c->client, s->client);
    set_color(c->client, done ? COLOR_LABEL : COLOR_WHITE);
    set_text(c->title, s->title);
    set_text(c->badge, s->badge);
    set_bg(c->badge, s->badge_color);
    bool has_model = s->model[0] != '\0';
    set_hidden(c->model_dot, !has_model);
    set_hidden(c->model, !has_model);
    set_text(c->model, s->model);
    set_color(c->model, s->model_color);
    set_bg(c->model_dot, s->model_color);
    char meta[sizeof(s->meta) + 8];
    snprintf(meta, sizeof(meta), has_model ? "· %s" : "%s", s->meta);
    set_text(c->meta_text, meta);
    set_hidden(c->detail, s->detail[0] == '\0');
    set_text(c->detail, s->detail);
    render_task(c, s);
    for (int j = 0; j < FRAME_AGENTS; j++) {
        set_hidden(c->agents[j].row, j >= s->agent_count);
        if (j < s->agent_count) {
            render_agent(&c->agents[j], &s->agents[j]);
        }
    }
}

static void render_sessions(void)
{
    style_bar(LIST_PAD, COLOR_LABEL, COLOR_LIME, ui.frame.sessions.head);
    int count = ui.frame.sessions.count;
    for (int i = 0; i < FRAME_SESSIONS; i++) {
        set_hidden(ui.ss_cards[i].card, i >= count);
        if (i < count) {
            render_session(&ui.ss_cards[i], &ui.frame.sessions.items[i]);
        }
    }
    set_hidden(ui.ss_empty, count > 0);
    set_text(ui.ss_foot_left, ui.frame.sessions.foot_left);
    set_text(ui.ss_tokens, ui.frame.sessions.foot_right);
    set_hidden(ui.ss_foot_right, ui.frame.sessions.foot_right[0] == '\0');
}

/* --- MR and pipeline lists ------------------------------------------------------------ */

static void build_list(view_t index)
{
    lv_obj_t *root = ui.views[index] = view(COLOR_BG);
    lv_obj_t *list = column(root, 8);
    lv_obj_set_pos(list, LIST_PAD, LIST_PAD + BAR_H + 8);
    for (int i = 0; i < FRAME_LIST; i++) {
        list_card_t *c = &ui.ls_cards[i];
        lv_obj_t *head;
        c->card = list_card(list, &head);
        c->big = label(head, &outfit_20, COLOR_WHITE);
        at_most(c->big, HEAD_BIG_MAX);
        c->tag = head_text(head);
        c->badge = badge(head);
        c->line = label(c->card, &nunito7_15, COLOR_LABEL);
        one_line(c->line, SCREEN_SIZE - 2 * LIST_PAD - 28);
        c->track = filled(c->card, COLOR_TRACK, LIST_BAR_H / 2);
        lv_obj_set_size(c->track, lv_pct(100), LIST_BAR_H);
        lv_obj_set_style_margin_top(c->track, 4, 0);
        c->fill = filled(c->track, COLOR_VIOLET, LIST_BAR_H / 2);
        lv_obj_set_height(c->fill, LIST_BAR_H);
    }
    ui.ls_empty = label(root, &nunito7_15, COLOR_LABEL);
    lv_obj_align(ui.ls_empty, LV_ALIGN_CENTER, 0, 0);
    ui.ls_foot = label(root, &nunito7_15, COLOR_LABEL);
    lv_obj_align(ui.ls_foot, LV_ALIGN_BOTTOM_LEFT, LIST_PAD, -LIST_PAD);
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
    style_bar(LIST_PAD, COLOR_LABEL, COLOR_LIME, list->head);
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
        set_hidden(c->track, r->pct < 0);
        lv_obj_set_width(c->fill, lv_pct(r->pct < 0 ? 0 : r->pct));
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
    h->time = label(h->col, &nunito7_15, COLOR_LABEL);
    h->icon = label(h->col, &wi_34, COLOR_WHITE);
    h->temp = label(h->col, &outfit_22, COLOR_WHITE);
    h->chance = label(h->col, &nunito_15, COLOR_CYAN);
}

static void build_weather(void)
{
    lv_obj_t *root = ui.views[VIEW_WEATHER] = view(COLOR_BG);

    lv_obj_t *now = tile(root, PAD, 50, SCREEN_SIZE - 2 * PAD, 118);
    lv_obj_set_style_pad_hor(now, 18, 0);
    lv_obj_t *big = row(now, 12);
    lv_obj_align(big, LV_ALIGN_LEFT_MID, 0, -6);
    ui.wx_icon = label(big, &wi_52, COLOR_LIME);
    ui.wx_temp = label(big, &outfit_46, COLOR_WHITE);
    lv_obj_t *text = column(now, 4);
    lv_obj_align(text, LV_ALIGN_LEFT_MID, 196, 0);
    ui.wx_text = label(text, &nunito7_17, COLOR_WHITE);
    one_line(ui.wx_text, 206);
    ui.wx_range = label(text, &nunito7_15, COLOR_LABEL);
    one_line(ui.wx_range, 206);
    ui.wx_sun = label(text, &nunito7_15, COLOR_DIM);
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
    ui.wx_note = label(rain, &nunito7_15, COLOR_CYAN);
    lv_obj_align(ui.wx_note, LV_ALIGN_TOP_RIGHT, 0, -2);
    int gap = (SCREEN_SIZE - 2 * PAD - 36 - FRAME_RAIN * RAIN_BAR_W) / (FRAME_RAIN - 1);
    for (int i = 0; i < FRAME_RAIN; i++) {
        ui.wx_rain[i] = filled(rain, COLOR_TRACK, 4);
        lv_obj_set_width(ui.wx_rain[i], RAIN_BAR_W);
        lv_obj_align(ui.wx_rain[i], LV_ALIGN_BOTTOM_LEFT, i * (RAIN_BAR_W + gap), -18);
    }
    static const char *const MARKS[] = {"nu", "+1 u", "+2 u"};
    static const lv_align_t ALIGNS[] = {LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_MID, LV_ALIGN_BOTTOM_RIGHT};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *mark = label(rain, &nunito7_15, COLOR_DIM);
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
    style_bar(PAD, COLOR_LABEL, COLOR_LIME, "WEER");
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
        set_bg(ui.wx_rain[i], value > 0 ? COLOR_CYAN : COLOR_TRACK);
    }
    set_text(ui.wx_note, wx->note);
}

/* --- usage --------------------------------------------------------------------------- */

#define USAGE_GAP 12
#define USAGE_CARD_Y (PAD + BAR_H + USAGE_GAP)
#define USAGE_CARD_W ((SCREEN_SIZE - 2 * PAD - USAGE_GAP) / 2)
#define USAGE_CARD_H (SCREEN_SIZE - PAD - USAGE_BOX_H - USAGE_GAP - USAGE_CARD_Y)
#define USAGE_CARD_PAD 14
#define RING_Y 26
#define RING_SIZE (USAGE_CARD_W - 2 * USAGE_CARD_PAD) /* the box the rings and the "now" dot are drawn in */
#define RING_TIME_W 6 /* the outer ring: how much of the window has passed */
#define RING_USE_GAP 4
#define RING_USE_W 18 /* the inner ring: the use, and faint behind it where it ends up at this pace */
#define RING_GHOST_OPA 90
#define RING_DOT 14 /* "now" on the time ring */
#define USAGE_FULL_PCT 95 /* red from here */

/* An arc from the top, clockwise, over `pct` of the circle. */
static void ring_arc(lv_layer_t *layer, lv_point_t centre, int radius, int width, int pct, uint32_t color, lv_opa_t opa)
{
    if (pct <= 0) {
        return;
    }
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.center = centre;
    arc.radius = radius;
    arc.width = width;
    arc.color = lv_color_hex(color);
    arc.opa = opa;
    arc.rounded = pct < 100;
    int end = 270 + pct * 360 / 100;
    arc.start_angle = pct < 100 ? 270 : 0;
    arc.end_angle = pct < 100 ? (end >= 360 ? end - 360 : end) : 360;
    lv_draw_arc(layer, &arc);
}

static uint32_t usage_color(const frame_bar_t *data)
{
    return data->pct >= USAGE_FULL_PCT ? COLOR_RED : data->high ? COLOR_ORANGE : COLOR_LIME;
}

/* "Now": a dot at the end of the time ring. Is the use ring past it, the use runs ahead of the time. */
static void ring_now(lv_layer_t *layer, lv_point_t centre, int radius, int elapsed)
{
    int16_t angle = (int16_t)(270 + elapsed * 360 / 100);
    int x = centre.x + ((radius * lv_trigo_cos(angle)) >> LV_TRIGO_SHIFT);
    int y = centre.y + ((radius * lv_trigo_sin(angle)) >> LV_TRIGO_SHIFT);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.bg_color = lv_color_hex(COLOR_WHITE);
    dsc.border_color = lv_color_hex(COLOR_TILE);
    dsc.border_width = 3;
    lv_area_t spot = {x - RING_DOT / 2, y - RING_DOT / 2, x + RING_DOT / 2, y + RING_DOT / 2};
    lv_draw_rect(layer, &dsc, &spot);
}

static void ring_draw(lv_event_t *event)
{
    const frame_bar_t *data = &((const usage_bar_t *)lv_event_get_user_data(event))->data;
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_target_obj(event), &a);
    lv_point_t centre = {a.x1 + RING_SIZE / 2, a.y1 + RING_SIZE / 2}; /* an arc covers centre - r .. centre + r - 1 */
    int outer = RING_SIZE / 2 - RING_DOT / 2; /* room for the dot outside the ring */
    int inner = outer - RING_TIME_W - RING_USE_GAP;
    int use = data->pct < 0 ? 0 : data->pct > 100 ? 100 : data->pct;
    int ahead = data->projected > 100 ? 100 : data->projected;
    ring_arc(layer, centre, outer, RING_TIME_W, 100, COLOR_TRACK, LV_OPA_COVER);
    ring_arc(layer, centre, outer, RING_TIME_W, data->elapsed, COLOR_LABEL, LV_OPA_COVER);
    ring_arc(layer, centre, inner, RING_USE_W, 100, COLOR_TRACK, LV_OPA_COVER);
    if (ahead > use) {
        ring_arc(layer, centre, inner, RING_USE_W, ahead, data->pace_color, RING_GHOST_OPA);
    }
    ring_arc(layer, centre, inner, RING_USE_W, use, usage_color(data), LV_OPA_COVER);
    if (data->elapsed >= 0) {
        ring_now(layer, centre, outer - RING_TIME_W / 2, data->elapsed);
    }
}

static void build_usage_bar(lv_obj_t *root, usage_bar_t *b, int x, const char *name)
{
    lv_obj_t *card = tile(root, x, USAGE_CARD_Y, USAGE_CARD_W, USAGE_CARD_H);
    lv_obj_set_style_radius(card, 22, 0);
    lv_obj_set_style_pad_all(card, USAGE_CARD_PAD, 0);
    lv_obj_align(caps(card, name), LV_ALIGN_TOP_MID, 0, 0);
    b->ring = box(card);
    lv_obj_set_size(b->ring, RING_SIZE, RING_SIZE);
    lv_obj_align(b->ring, LV_ALIGN_TOP_MID, 0, RING_Y);
    lv_obj_add_event_cb(b->ring, ring_draw, LV_EVENT_DRAW_MAIN, b);
    b->pct = label(b->ring, &outfit_38, COLOR_WHITE);
    lv_obj_align(b->pct, LV_ALIGN_CENTER, 0, -8);
    b->time = label(b->ring, &nunito7_15, COLOR_LABEL); /* in the colour of the time ring, so it names that ring */
    lv_obj_align(b->time, LV_ALIGN_CENTER, 0, 22);
    b->reset = label(card, &nunito7_15, COLOR_WHITE);
    lv_obj_align(b->reset, LV_ALIGN_TOP_MID, 0, RING_Y + RING_SIZE + 10);
    b->pace = pill(card, COLOR_LIME, COLOR_INK, "", &b->pace_text);
    lv_obj_set_style_pad_ver(b->pace, 5, 0);
    lv_obj_set_style_pad_hor(b->pace, 12, 0);
    lv_obj_set_style_text_font(b->pace_text, &nunito7_15, 0);
    lv_obj_align(b->pace, LV_ALIGN_BOTTOM_MID, 0, 0);
}

static void build_usage(void)
{
    lv_obj_t *root = ui.views[VIEW_USAGE] = view(COLOR_BG);
    build_usage_bar(root, &ui.us_bars[0], PAD, "5 UUR");
    build_usage_bar(root, &ui.us_bars[1], PAD + USAGE_CARD_W + USAGE_GAP, "DEZE WEEK");
    ui.us_box = tile(root, PAD, SCREEN_SIZE - PAD - USAGE_BOX_H, SCREEN_SIZE - 2 * PAD, USAGE_BOX_H);
    lv_obj_set_style_radius(ui.us_box, 22, 0);
    lv_obj_set_style_pad_left(ui.us_box, 6, 0);
    lv_obj_set_style_pad_right(ui.us_box, 16, 0);
    lv_obj_set_flex_flow(ui.us_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui.us_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ui.us_box, 12, 0);
    ui.us_face = view_face(ui.us_box, TERMI_SIZE_USAGE);
    ui.us_msg = label(ui.us_box, &nunito7_15, COLOR_LABEL);
    lv_obj_set_flex_grow(ui.us_msg, 1);
    lv_label_set_long_mode(ui.us_msg, LV_LABEL_LONG_MODE_WRAP);
}

static void render_bar(usage_bar_t *b, const frame_bar_t *data)
{
    if (memcmp(&b->data, data, sizeof(*data)) != 0) { /* render() runs every second: draw the rings only on a change */
        b->data = *data;
        lv_obj_invalidate(b->ring);
    }
    char text[24];
    snprintf(text, sizeof(text), data->pct >= 0 ? "%d%%" : "–", data->pct);
    set_text(b->pct, text);
    set_color(b->pct, data->pct >= USAGE_FULL_PCT ? COLOR_RED : COLOR_WHITE);
    snprintf(text, sizeof(text), "tijd %d%%", data->elapsed);
    set_text(b->time, text);
    set_hidden(b->time, data->elapsed < 0);
    set_text(b->reset, data->reset);
    set_color(b->reset, data->high ? COLOR_ORANGE : COLOR_WHITE);
    set_text(b->pace_text, data->pace);
    set_bg(b->pace, data->pace_color);
    set_hidden(b->pace, data->pace[0] == '\0');
}

static void render_usage(void)
{
    style_bar(PAD, COLOR_LABEL, COLOR_LIME, "CLAUDE USAGE");
    render_bar(&ui.us_bars[0], &ui.frame.usage.five);
    render_bar(&ui.us_bars[1], &ui.frame.usage.week);
    bool sweat = strcmp(ui.frame.usage.mood, "sweat") == 0;
    set_bg(ui.us_box, sweat ? COLOR_SWEAT_BG : COLOR_TILE);
    termi_set(ui.us_face, termi_mood_from_name(ui.frame.usage.mood));
    set_text(ui.us_msg, ui.frame.usage.msg);
    set_color(ui.us_msg, sweat ? COLOR_SWEAT_TEXT : COLOR_LABEL);
}

/* --- alerts -------------------------------------------------------------------------- */

/* Per layout (the bridge's "ly"): Termi's size and the title's font with the line spacing of a two-line title. */
static const struct {
    int termi;
    const lv_font_t *title;
    int title_space;
} ALERT_LAYOUT[] = {
    [FRAME_LAYOUT_HERO] = {TERMI_SIZE_ALERT, &outfit_32, -5},
    [FRAME_LAYOUT_CENTER] = {TERMI_SIZE_FAILED, &outfit_36, -4},
    [FRAME_LAYOUT_FULL] = {TERMI_SIZE_DONE, &outfit_34, -6},
};

/* A face of another size in place of one of the view's faces, at the same spot among its siblings */
static termi_t *swap_face(termi_t *old, int size)
{
    lv_obj_t *box = termi_obj(old);
    int index = lv_obj_get_index(box);
    termi_t *face = termi_create(lv_obj_get_parent(box), size);
    lv_obj_move_to_index(termi_obj(face), index);
    for (int i = 0; i < ui.face_count; i++) {
        if (ui.faces[i] == old) {
            ui.faces[i] = face;
        }
    }
    termi_destroy(old);
    return face;
}

static void bob_cb(void *obj, int32_t value)
{
    lv_obj_set_style_translate_y((lv_obj_t *)obj, value, 0);
}

static void build_confetti(lv_obj_t *root)
{
    const uint32_t colors[] = {COLOR_VIOLET, COLOR_INK, COLOR_WHITE};
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        lv_obj_t *dot = filled(root, colors[CONFETTI[i].color], LV_RADIUS_CIRCLE);
        lv_obj_set_size(dot, CONFETTI[i].size, CONFETTI[i].size);
        lv_obj_set_pos(dot, CONFETTI[i].x, CONFETTI[i].y);
        lv_obj_move_to_index(dot, 0); /* behind the alert's content */
        ui.al_confetti[i] = dot;
    }
}

/* A label that fills its parent's width on one line, cut off with dots */
static lv_obj_t *full_line(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = label(parent, font, color);
    lv_obj_set_width(obj, LV_PCT(100));
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(obj, lv_font_get_line_height(font));
    return obj;
}

static void build_alert_card(lv_obj_t *parent, alert_card_t *c, int index)
{
    c->card = filled(parent, COLOR_TILE, TILE_RADIUS);
    lv_obj_set_size(c->card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c->card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c->card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c->card, 12, 0);
    c->number = filled(c->card, COLOR_YELLOW, LV_RADIUS_CIRCLE);
    lv_obj_set_size(c->number, ALERT_NUMBER, ALERT_NUMBER);
    lv_obj_t *digit = label(c->number, &outfit_18, COLOR_INK);
    lv_label_set_text_fmt(digit, "%d", index + 1);
    lv_obj_center(digit);
    lv_obj_t *text = column(c->card, 0);
    lv_obj_set_flex_grow(text, 1);
    c->big = full_line(text, &outfit_26, COLOR_WHITE);
    c->small = full_line(text, &nunito7_15, COLOR_LABEL);
    c->right = pill(c->card, COLOR_LIME, COLOR_INK, "", &c->right_text);
}

static void build_alert(void)
{
    lv_obj_t *root = ui.views[VIEW_ALERT] = view(COLOR_BG); /* confetti: built when an alert needs it */
    ui.al_style = -1;
    ui.al_question_key = -1;
    ui.al_confetti_cards = -1;

    /* Termi with tag and title, then the cards and Claude's question: one column, so a long title pushes the rest */
    lv_obj_t *content = ui.al_content = column(root, 10);
    lv_obj_set_pos(content, PAD, PAD + BAR_H + 10);
    lv_obj_set_width(content, SCREEN_SIZE - 2 * PAD);
    ui.al_hero = filled(content, COLOR_BG, ALERT_HERO_RADIUS);
    lv_obj_set_size(ui.al_hero, LV_PCT(100), LV_SIZE_CONTENT);
    ui.al_face = view_face(ui.al_hero, ALERT_LAYOUT[FRAME_LAYOUT_HERO].termi);
    ui.al_head = column(ui.al_hero, 2);
    ui.al_tag = label(ui.al_head, &nunito_15, COLOR_INK);
    lv_obj_set_style_text_letter_space(ui.al_tag, 1, 0);
    ui.al_title = label(ui.al_head, &outfit_32, COLOR_INK);

    ui.al_chips = row(content, 8);
    ui.al_chip_big = pill(ui.al_chips, COLOR_RED, COLOR_INK, "", &ui.al_chip_big_text);
    lv_obj_set_style_text_font(ui.al_chip_big_text, &outfit_18, 0);
    at_most(ui.al_chip_big_text, ALERT_CHIPS_TEXT);
    ui.al_chip_small = pill(ui.al_chips, COLOR_TILE, COLOR_WHITE, "", &ui.al_chip_small_text);
    at_most(ui.al_chip_small_text, ALERT_CHIPS_TEXT);
    lv_obj_set_style_pad_hor(ui.al_chip_big, 14, 0);
    lv_obj_set_style_pad_hor(ui.al_chip_small, 14, 0);
    lv_obj_set_style_pad_ver(ui.al_chip_big, 7, 0);
    lv_obj_set_style_pad_ver(ui.al_chip_small, 9, 0); /* as high as the big one: its font is smaller */

    for (int i = 0; i < FRAME_CARDS; i++) {
        build_alert_card(content, &ui.al_cards[i], i);
    }
    ui.al_question = filled(content, COLOR_TILE, TILE_RADIUS);
    lv_obj_set_size(ui.al_question, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(ui.al_question, 16, 0);
    lv_obj_set_style_pad_ver(ui.al_question, ALERT_QUESTION_PAD, 0);
    ui.al_question_text = label(ui.al_question, &nunito7_15, COLOR_WHITE);
    lv_obj_set_width(ui.al_question_text, LV_PCT(100));

    ui.al_foot_left = label(root, &nunito_15, COLOR_LABEL);
    ui.al_foot_right = label(root, &nunito_15, COLOR_LABEL);
    lv_obj_align(ui.al_foot_right, LV_ALIGN_BOTTOM_RIGHT, -PAD, -PAD);
    ui.al_button = button(root, COLOR_YELLOW, SCREEN_SIZE - 2 * PAD, BUTTON_H, "", &ui.al_button_text);
    lv_obj_align(ui.al_button, LV_ALIGN_BOTTOM_MID, 0, -ALERT_BUTTON_Y);
    int half = (SCREEN_SIZE - 2 * PAD - BUTTON_GAP) / 2;
    ui.al_deny = button(root, COLOR_RED, half, BUTTON_H, "« Afwijzen", NULL);
    lv_obj_align(ui.al_deny, LV_ALIGN_BOTTOM_LEFT, PAD, -ALERT_BUTTON_Y);
    ui.al_allow = button(root, COLOR_LIME, half, BUTTON_H, "Toestaan »", NULL);
    lv_obj_align(ui.al_allow, LV_ALIGN_BOTTOM_RIGHT, -PAD, -ALERT_BUTTON_Y);
}

static void style_alert_card(const alert_card_t *c, bool full, bool numbered, bool compact)
{
    lv_obj_set_style_bg_color(c->card, lv_color_hex(full ? COLOR_INK : COLOR_TILE), 0);
    lv_obj_set_style_radius(c->card, full ? ALERT_FULL_RADIUS : TILE_RADIUS, 0);
    lv_obj_set_style_pad_hor(c->card, full ? 18 : numbered ? 14 : 16, 0);
    lv_obj_set_style_pad_ver(c->card, compact ? 6 : numbered ? 10 : 12, 0); /* three cards: lower, to fit */
    /* On the right: a time in the alert's colour, or on a full-colour alert a pill (the approvals) */
    lv_obj_set_style_bg_opa(c->right, full ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(c->right, full ? 12 : 0, 0);
    lv_obj_set_style_pad_ver(c->right, full ? 6 : 0, 0);
    lv_obj_set_style_text_font(c->right_text, full ? &outfit_18 : &nunito_15, 0);
}

/* Restyles the view for a layout; nothing to do while it stays (switching between alerts is rare). */
static void style_alert(int layout, bool numbered, bool compact)
{
    int style = layout * 4 + numbered * 2 + compact;
    if (style == ui.al_style) {
        return;
    }
    bool centre = layout == FRAME_LAYOUT_CENTER;
    bool hero = layout == FRAME_LAYOUT_HERO;
    bool full = layout == FRAME_LAYOUT_FULL;
    if (ui.al_style / 4 != layout) { /* -1 / 4: the view is built with the hero's Termi */
        ui.al_face = swap_face(ui.al_face, ALERT_LAYOUT[layout].termi);
    }
    ui.al_style = style;
    ui.al_question_key = -1;

    lv_obj_set_flex_align(ui.al_content, LV_FLEX_ALIGN_START, centre ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(ui.al_content, centre ? 12 : 10, 0);
    /* Termi and the head: under each other in the middle, or side by side (in a coloured card on a hero) */
    lv_obj_t *h = ui.al_hero;
    lv_obj_set_flex_flow(h, centre ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(h, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(h, centre ? 12 : hero ? 14 : 16, 0);
    lv_obj_set_style_bg_opa(h, hero ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(h, hero ? 14 : 0, 0);
    lv_obj_set_style_pad_right(h, hero ? 16 : 0, 0);
    lv_obj_set_style_pad_top(h, hero ? 14 : centre ? 4 : 6, 0);
    lv_obj_set_flex_align(ui.al_head, LV_FLEX_ALIGN_START, centre ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(ui.al_head, full ? 4 : 2, 0);
    lv_obj_set_style_text_line_space(ui.al_title, ALERT_LAYOUT[layout].title_space, 0);
    lv_obj_set_style_text_align(ui.al_title, centre ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    set_color(ui.al_title, centre ? COLOR_WHITE : COLOR_INK);

    set_hidden(ui.al_chips, !centre);
    for (int i = 0; i < FRAME_CARDS; i++) {
        style_alert_card(&ui.al_cards[i], full, numbered, compact);
    }
    lv_obj_set_style_bg_color(ui.al_question, lv_color_hex(full ? COLOR_INK : COLOR_TILE), 0);
    lv_obj_align(ui.al_foot_left, centre ? LV_ALIGN_BOTTOM_MID : LV_ALIGN_BOTTOM_LEFT, centre ? 0 : PAD, -PAD);
    set_color(ui.al_foot_left, full ? COLOR_INK : COLOR_LABEL);
    set_color(ui.al_foot_right, full ? COLOR_INK : COLOR_LABEL);
    lv_obj_set_style_text_opa(ui.al_foot_right, full ? ALERT_FOOT_OPA : LV_OPA_COVER, 0);
}

/* Two pills side by side: the shorter text whole, the longer one cut off where the row ends */
static void fit_chips(void)
{
    lv_obj_set_style_max_width(ui.al_chip_big_text, ALERT_CHIPS_TEXT, 0);
    lv_obj_set_style_max_width(ui.al_chip_small_text, ALERT_CHIPS_TEXT, 0);
    lv_obj_update_layout(ui.al_chips);
    int big = lv_obj_is_hidden(ui.al_chip_big) ? 0 : lv_obj_get_width(ui.al_chip_big_text);
    int small = lv_obj_is_hidden(ui.al_chip_small) ? 0 : lv_obj_get_width(ui.al_chip_small_text);
    if (big + small <= ALERT_CHIPS_TEXT) {
        return;
    }
    int half = ALERT_CHIPS_TEXT / 2;
    int big_max = small < half ? ALERT_CHIPS_TEXT - small : big < half ? big : half;
    lv_obj_set_style_max_width(ui.al_chip_big_text, big_max, 0);
    lv_obj_set_style_max_width(ui.al_chip_small_text, ALERT_CHIPS_TEXT - big_max, 0);
}

/* The centre layout shows the first card as two pills: the big text in the alert's colour, the small one beside it. */
static void render_chips(uint32_t accent)
{
    if (ui.frame.alert.layout != FRAME_LAYOUT_CENTER) {
        return;
    }
    const frame_card_t *card = &ui.frame.alert.cards[0];
    bool any = ui.frame.alert.card_count > 0;
    set_hidden(ui.al_chip_big, !any || card->big[0] == '\0');
    set_hidden(ui.al_chip_small, !any || card->small[0] == '\0');
    bool changed = set_text(ui.al_chip_big_text, any ? card->big : "");
    changed |= set_text(ui.al_chip_small_text, any ? card->small : "");
    set_bg(ui.al_chip_big, accent);
    if (changed) {
        fit_chips();
    }
}

static void render_alert_cards(uint32_t accent)
{
    bool full = ui.frame.alert.layout == FRAME_LAYOUT_FULL;
    bool shown = ui.frame.alert.layout != FRAME_LAYOUT_CENTER;
    for (int i = 0; i < FRAME_CARDS; i++) {
        alert_card_t *c = &ui.al_cards[i];
        const frame_card_t *data = &ui.frame.alert.cards[i];
        set_hidden(c->card, !shown || i >= ui.frame.alert.card_count);
        if (!shown || i >= ui.frame.alert.card_count) {
            continue;
        }
        set_hidden(c->number, !ui.frame.alert.numbered);
        set_bg(c->number, accent);
        set_text(c->big, data->big);
        set_text(c->small, data->small);
        set_hidden(c->small, data->small[0] == '\0');
        set_hidden(c->right, data->right[0] == '\0');
        set_text(c->right_text, data->right);
        set_color(c->right_text, full ? COLOR_INK : accent);
        if (full) {
            set_bg(c->right, accent);
        }
    }
}

/* Lays the question out whole, then cuts it off at the lines that fit above the buttons or the footer; returns those. */
static int fit_question(bool buttons)
{
    lv_label_set_long_mode(ui.al_question_text, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(ui.al_question_text, LV_SIZE_CONTENT);
    lv_obj_update_layout(ui.views[VIEW_ALERT]);
    lv_area_t box;
    lv_obj_get_coords(ui.al_question, &box);
    int bottom = SCREEN_SIZE - (buttons ? ALERT_BUTTON_Y + BUTTON_H : PAD + ALERT_FOOT_H) - 10;
    int line_height = lv_font_get_line_height(&nunito7_15);
    int lines = (bottom - box.y1 - 2 * ALERT_QUESTION_PAD) / line_height;
    if (lines >= 1 && lv_obj_get_height(ui.al_question_text) > lines * line_height) {
        lv_obj_set_height(ui.al_question_text, lines * line_height);
        lv_label_set_long_mode(ui.al_question_text, LV_LABEL_LONG_MODE_DOTS);
    }
    return lines;
}

/* Claude's question under the cards, in as many lines as fit above the buttons or the footer; measured only when the
 * text or the room changes (it lays out the screen). */
static void render_question(void)
{
    const char *question = ui.frame.alert.question;
    if (question[0] == '\0') {
        set_hidden(ui.al_question, true);
        return;
    }
    bool buttons = !lv_obj_is_hidden(ui.al_allow) || !lv_obj_is_hidden(ui.al_button);
    int key = ui.frame.alert.card_count * 2 + buttons;
    bool changed = set_text(ui.al_question_text, question);
    if (changed || key != ui.al_question_key) {
        ui.al_question_key = key;
        set_hidden(ui.al_question, false); /* measured in place */
        ui.al_question_lines = fit_question(buttons);
    }
    set_hidden(ui.al_question, ui.al_question_lines < 1);
}

static void render_alert_buttons(uint32_t accent, bool full)
{
    bool asks = ui.frame.alert.permission[0] != '\0';
    set_hidden(ui.al_button, ui.frame.alert.button[0] == '\0' || asks);
    set_text(ui.al_button_text, ui.frame.alert.button);
    set_bg(ui.al_button, full ? COLOR_INK : accent);
    set_color(ui.al_button_text, full ? accent : COLOR_INK);
    set_hidden(ui.al_deny, !asks);
    set_hidden(ui.al_allow, !asks);
}

static void render_confetti(void)
{
    bool confetti = strcmp(ui.frame.alert.effect, "confetti") == 0;
    if (confetti && ui.al_confetti[0] == NULL) {
        build_confetti(ui.views[VIEW_ALERT]);
    }
    if (ui.al_confetti[0] == NULL) {
        return;
    }
    int cards = confetti ? ui.frame.alert.card_count : 0;
    if (cards == ui.al_confetti_cards) {
        return;
    }
    ui.al_confetti_cards = cards;
    lv_area_t first = {0};
    lv_area_t last = {0};
    if (cards > 0) {
        lv_obj_update_layout(ui.views[VIEW_ALERT]);
        lv_obj_get_coords(ui.al_cards[0].card, &first);
        lv_obj_get_coords(ui.al_cards[LV_MIN(cards, FRAME_CARDS) - 1].card, &last);
    }
    for (int i = 0; i < CONFETTI_COUNT; i++) {
        /* A dot behind the cards would only make them redraw while it floats */
        bool behind = cards > 0 && CONFETTI[i].y + CONFETTI[i].size >= first.y1 && CONFETTI[i].y <= last.y2;
        set_hidden(ui.al_confetti[i], !confetti || behind);
        lv_anim_delete(ui.al_confetti[i], bob_cb);
        lv_obj_set_style_translate_y(ui.al_confetti[i], 0, 0);
        if (confetti && !behind) {
            loop_anim(ui.al_confetti[i], bob_cb, -CONFETTI_BOB, CONFETTI_BOB, 1700 + i * 230, true);
        }
    }
}

static void slide_y_cb(void *obj, int32_t value);

/* Stops an entrance and puts every part of the alert back in its place */
static void alert_settle(void)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui.al_content); i++) {
        lv_obj_t *part = lv_obj_get_child(ui.al_content, (int32_t)i);
        lv_anim_delete(part, slide_y_cb);
        lv_obj_set_style_translate_y(part, 0, 0);
    }
}

/* A new alert's entrance: the hero drops in from above with a bounce, then the cards rise from below one by one */
static void alert_enter(void)
{
    int32_t delay = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui.al_content); i++) {
        lv_obj_t *part = lv_obj_get_child(ui.al_content, (int32_t)i);
        if (lv_obj_is_hidden(part)) {
            continue;
        }
        bool hero = i == 0;
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, part);
        lv_anim_set_exec_cb(&anim, slide_y_cb);
        lv_anim_set_values(&anim, hero ? -SCREEN_SIZE / 2 : SCREEN_SIZE, 0);
        lv_anim_set_duration(&anim, ALERT_IN_MS);
        lv_anim_set_delay(&anim, (uint32_t)delay);
        lv_anim_set_path_cb(&anim, hero ? lv_anim_path_overshoot : lv_anim_path_ease_out);
        lv_anim_start(&anim);
        delay += ALERT_IN_STAGGER;
    }
}

static void render_alert(void)
{
    /* The ack names the alert; an alert without one by its title */
    const char *key = ui.frame.ack[0] != '\0' ? ui.frame.ack : ui.frame.alert.title;
    bool fresh = strcmp(key, ui.al_shown) != 0;
    if (fresh) {
        strlcpy(ui.al_shown, key, sizeof(ui.al_shown));
        alert_settle(); /* first: the confetti measures where the cards are */
    }
    uint32_t accent = ui.frame.alert.bg;
    int layout = ui.frame.alert.layout;
    bool full = layout == FRAME_LAYOUT_FULL;
    style_alert(layout, ui.frame.alert.numbered, ui.frame.alert.card_count > 2);
    char clock[8];
    char head[24];
    format_clock(clock, sizeof(clock));
    snprintf(head, sizeof(head), "MELDING · %s", clock);
    set_bg(ui.views[VIEW_ALERT], full ? accent : COLOR_BG); /* first: the bar's band takes it over */
    style_bar(PAD, full ? COLOR_INK : COLOR_LABEL, full ? COLOR_INK : accent, head);
    if (layout == FRAME_LAYOUT_HERO) {
        set_bg(ui.al_hero, accent);
    }
    termi_set(ui.al_face, termi_mood_from_name(ui.frame.alert.mood));
    set_text(ui.al_tag, ui.frame.alert.tag);
    set_color(ui.al_tag, layout == FRAME_LAYOUT_CENTER ? accent : COLOR_INK);
    /* A one-line title on a full-colour alert ("Klaar!") a size up */
    bool one_line_full = full && strchr(ui.frame.alert.title, '\n') == NULL;
    const lv_font_t *font = one_line_full ? &outfit_40 : ALERT_LAYOUT[layout].title;
    if (lv_obj_get_style_text_font(ui.al_title, 0) != font) {
        lv_obj_set_style_text_font(ui.al_title, font, 0);
    }
    set_text(ui.al_title, ui.frame.alert.title);
    render_chips(accent);
    render_alert_cards(accent);
    render_alert_buttons(accent, full);
    render_question();
    set_text(ui.al_foot_left, ui.frame.alert.foot_left);
    set_text(ui.al_foot_right, ui.frame.alert.foot_right);
    set_hidden(ui.al_foot_right, layout == FRAME_LAYOUT_CENTER);
    render_confetti();
    if (fresh) {
        alert_enter();
    }
}

/* --- rest, bored, night ---------------------------------------------------------------- */


static void build_rest(void)
{
    lv_obj_t *root = ui.views[VIEW_REST] = view(COLOR_BG);
    ui.rs_clock = label(root, &outfit_108, COLOR_WHITE);
    lv_obj_set_style_text_letter_space(ui.rs_clock, -2, 0);
    lv_obj_set_pos(ui.rs_clock, PAD_WIDE, REST_CLOCK_Y);
    ui.rs_date = label(root, &nunito7_20, COLOR_LABEL);
    lv_obj_set_pos(ui.rs_date, PAD_WIDE, REST_CLOCK_Y + 110);
    lv_obj_t *wx = row(root, 8);
    lv_obj_set_pos(wx, PAD_WIDE, REST_CLOCK_Y + 151);
    ui.rs_wx_icon = label(wx, &wi_21, COLOR_LIME);
    ui.rs_wx_temp = label(wx, &outfit_22, COLOR_WHITE);
    ui.rs_wx_text = label(wx, &nunito7_17, COLOR_LABEL);
    at_most(ui.rs_wx_text, SCREEN_SIZE - 2 * PAD_WIDE - 90);

    lv_obj_t *quiet = column(root, 4);
    lv_obj_align(quiet, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -(PAD_WIDE + 12));
    ui.rs_since = label(quiet, &nunito_15, COLOR_DIM);
    lv_obj_set_style_text_letter_space(ui.rs_since, 1, 0);
    lv_label_set_text(label(quiet, &nunito7_15, COLOR_DIM), "geen actieve sessies of meldingen");
    ui.rs_act = label(quiet, &nunito7_15, COLOR_LABEL);
    ui.rs_face = view_face(root, TERMI_SIZE_REST);
    lv_obj_align(termi_obj(ui.rs_face), LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
}

static void build_bored(void)
{
    lv_obj_t *root = ui.views[VIEW_BORED] = view(COLOR_BG);
    ui.bd_clock = label(root, &outfit_130, COLOR_BORED_CLOCK);
    lv_obj_set_style_text_letter_space(ui.bd_clock, -2, 0);
    lv_obj_align(ui.bd_clock, LV_ALIGN_TOP_MID, 0, BORED_CLOCK_Y);
    ui.bd_face = view_face(root, TERMI_SIZE_BORED);
    lv_obj_align(termi_obj(ui.bd_face), LV_ALIGN_CENTER, 0, 0);
    ui.bd_act = label(root, &nunito7_15, COLOR_LABEL);
    lv_obj_align(ui.bd_act, LV_ALIGN_BOTTOM_LEFT, PAD_WIDE, -PAD_WIDE);
    lv_obj_t *hint = label(root, &nunito7_15, COLOR_DIM);
    lv_label_set_text(hint, "tik om wakker te maken");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, -PAD_WIDE, -PAD_WIDE);
}

/* The webcam is on: a blinking REC light until the camera goes off. */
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
    lv_obj_set_style_pad_hor(ui.cm_agenda, 18, 0);
    lv_obj_set_style_pad_ver(ui.cm_agenda, 12, 0);
    lv_obj_set_flex_flow(ui.cm_agenda, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(ui.cm_agenda, 2, 0);
    caps(ui.cm_agenda, "VOLGENDE AFSPRAAK");
    ui.cm_ag_title = label(ui.cm_agenda, &outfit_20, COLOR_WHITE);
    one_line(ui.cm_ag_title, SCREEN_SIZE - 2 * PAD - 36);
    ui.cm_ag_line = label(ui.cm_agenda, &nunito7_15, COLOR_LABEL);
    lv_obj_set_hidden(ui.cm_agenda, true);
}

static void build_camera(void)
{
    lv_obj_t *root = ui.views[VIEW_CAMERA] = view(COLOR_BG);
    ui.cm_face = view_face(root, TERMI_SIZE_FAILED); /* clear of the REC line and the appointment under him */
    lv_obj_align(termi_obj(ui.cm_face), LV_ALIGN_TOP_MID, 0, PAD + BAR_H + 24);
    ui.cm_rec = dot(root, 12);
    set_bg(ui.cm_rec, COLOR_RED);
    loop_anim(ui.cm_rec, rec_cb, 0, 100, 1000, false);
    ui.cm_since = label(root, &nunito7_15, COLOR_LABEL);
    ui.cm_hint = label(root, &nunito7_15, COLOR_DIM);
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
    set_text(ui.cm_ag_title, ui.frame.agenda.title);
    set_text(ui.cm_ag_line, line);
}

static void render_camera(void)
{
    char since[40];
    style_bar(PAD_WIDE, COLOR_RED, COLOR_DIM, "CAMERA · LIVE"); /* a red battery would read as an empty one */
    snprintf(since, sizeof(since), "Camera aan sinds %s", ui.frame.camera_since);
    set_text(ui.cm_since, since);
    render_camera_agenda();
    termi_set(ui.cm_face, TERMI_IDLE);
}

/* --- snake (hidden: five taps on the overview) ------------------------------------------ */

static void render(void);
static void send(const char *json);

#define SNAKE_TAPS 5
#define SNAKE_TAP_GAP_MS 600 /* taps further apart start counting again */
#define SNAKE_CELL 19
#define SNAKE_GAP 2         /* between the cells: each one stays a block of its own */
#define SNAKE_INSET 5       /* board edge to the cells: the corner cells stay inside the rounded corners */
#define SNAKE_RADIUS 16     /* of the board */
#define SNAKE_BODY_RADIUS 5
#define SNAKE_BOARD_Y (PAD + BAR_H + 12)
#define SNAKE_OVER_MS 4000  /* game over, then back to the overview unless tapped */
#define SNAKE_TAIL_OPA 60   /* the tail fades to this */
#define SNAKE_HEAD_TINT 120 /* of 255: how much white lightens the head */
#define FOOD_PULSE_MS 700   /* the glow around the food swells and fades in this */
#define FOOD_GLOW_RINGS 3   /* soft rings around the food */
#define FOOD_RING_MIN 2     /* px between the rings at the smallest of the pulse */
#define FOOD_RING_GROW 3    /* px more at its largest */
#define FOOD_RING_OPA 70    /* of the innermost ring at the largest; outer rings are fainter */
#define BONUS_BLINK_MS 2000 /* a bonus blinks this long before it is gone */
#define BONUS_BLINK_EVERY 250

static lv_area_t cell_area(const lv_area_t *board, snake_cell_t cell)
{
    int x = board->x1 + SNAKE_INSET + cell.x * SNAKE_CELL + SNAKE_GAP / 2;
    int y = board->y1 + SNAKE_INSET + cell.y * SNAKE_CELL + SNAKE_GAP / 2;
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
        dsc.radius = LV_RADIUS_CIRCLE;
        dsc.bg_opa = (lv_opa_t)((LV_OPA_20 + (FOOD_RING_OPA - LV_OPA_20) * ui.food_glow / LV_OPA_COVER) / ring);
        lv_draw_rect(layer, &dsc, &area);
    }
    dsc.radius = LV_RADIUS_CIRCLE;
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
    draw_food(layer, &board, ui.snake.food, COLOR_VIOLET);
    if (bonus_visible()) {
        draw_food(layer, &board, ui.snake.bonus, COLOR_YELLOW);
    }
    dsc.radius = SNAKE_BODY_RADIUS;
    lv_color_t color = lv_color_hex(ui.snake.alive ? COLOR_LIME : COLOR_RED);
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
    lv_obj_t *root = ui.views[VIEW_SNAKE] = view(COLOR_BG);
    int size = SNAKE_COLS * SNAKE_CELL + 2 * SNAKE_INSET;
    ui.sn_board = filled(root, COLOR_TILE, SNAKE_RADIUS);
    lv_obj_set_size(ui.sn_board, size, size);
    lv_obj_set_pos(ui.sn_board, (SCREEN_SIZE - size) / 2, SNAKE_BOARD_Y);
    lv_obj_add_event_cb(ui.sn_board, snake_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    loop_anim(ui.sn_board, food_glow_cb, 0, LV_OPA_COVER, FOOD_PULSE_MS, true);

    /* Game over: a card over the board with the score and how to play again */
    ui.sn_over = filled(root, COLOR_BG, ALERT_FULL_RADIUS);
    lv_obj_set_size(ui.sn_over, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(ui.sn_over, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui.sn_over, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(ui.sn_over, 4, 0);
    lv_obj_set_style_pad_hor(ui.sn_over, 28, 0);
    lv_obj_set_style_pad_ver(ui.sn_over, 18, 0);
    lv_obj_align(ui.sn_over, LV_ALIGN_CENTER, 0, SNAKE_BOARD_Y / 2);
    lv_label_set_text(label(ui.sn_over, &outfit_36, COLOR_WHITE), "Game over");
    ui.sn_result = label(ui.sn_over, &nunito7_15, COLOR_LABEL);
    lv_obj_t *again = pill(ui.sn_over, COLOR_LIME, COLOR_INK, "Tik voor nog een potje", NULL);
    lv_obj_set_style_margin_top(again, 10, 0);
}

static void render_snake(void)
{
    char text[40];
    snprintf(text, sizeof(text), "SNAKE · %d · RECORD %d", ui.snake.score, ui.snake_high);
    style_bar(PAD, COLOR_LABEL, COLOR_LIME, text);
    set_hidden(ui.sn_over, ui.snake.alive);
    if (!ui.snake.alive) {
        snprintf(text, sizeof(text), "%d punten · record %d", ui.snake.score, ui.snake_high);
        set_text(ui.sn_result, text);
    }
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
    lv_obj_t *root = ui.views[VIEW_NIGHT] = view(COLOR_BLACK); /* pitch black at night: AMOLED pixels off */
    ui.nt_face = view_face(root, TERMI_SIZE_REST);
    lv_obj_center(termi_obj(ui.nt_face));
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
        termi_set(ui.rs_face, TERMI_IDLE);
    }
}

static void render_bored(void)
{
    char clock[8];
    format_clock(clock, sizeof(clock));
    style_bar(PAD_WIDE, COLOR_DIM, COLOR_DIM, "VERVEELD");
    set_text(ui.bd_clock, clock);
    set_text(ui.bd_act, ui.act >= 0 ? ACTS[ui.act].name : "");
    if (ui.act < 0) {
        termi_set(ui.bd_face, TERMI_IDLE);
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

#define CONNECT_MORPH_MS 800 /* Bluetooth sign to Termi, and back */
#define CONNECT_HOLD_MS 1400
#define MORPH_STEPS 1000
#define MORPH_RUNE_END 600   /* of MORPH_STEPS: the sign is gone */
#define MORPH_FACE_START 400 /* Termi starts to grow while the sign still spins away */
#define MORPH_SPIN 180       /* degrees the sign turns as it goes */
#define MORPH_BUMP 32        /* overshoot as Termi pops up, of 256 */
#define MORPH_PEAK 750       /* of the face's stage: largest here, then it settles */
#define RUNE_BOX 98          /* room for the sign to turn in */
#define RUNE_CX 27           /* centre of BT_BIG */
#define RUNE_CY 39
#define CELEBRATE_MS 2500
#define LINK_SOUND_GAP_MS 60000 /* each link sound at most once a minute: a flapping link stays bearable */

#define CONNECT_TILE 170 /* the tile the Bluetooth sign and Termi take turns in */
#define CONNECT_TILE_Y 96 /* room above it for the rings, under the status bar */
#define CONNECT_TILE_RADIUS 36
#define CONNECT_BADGE 48
#define CONNECT_PULSE_GROW 76 /* px a ring grows past the tile as it fades: it stays clear of bar and title */
#define CONNECT_PULSE_MS 2000
#define CONNECT_PULSE_STEPS 1000

/* A ring swells out of the tile and fades, like a radar ping */
static void pulse_cb(void *obj, int32_t value)
{
    int32_t size = CONNECT_TILE + value * CONNECT_PULSE_GROW / CONNECT_PULSE_STEPS;
    lv_obj_set_size(obj, size, size);
    lv_obj_set_pos(obj, (SCREEN_SIZE - size) / 2, CONNECT_TILE_Y + (CONNECT_TILE - size) / 2);
    lv_obj_set_style_radius(obj, CONNECT_TILE_RADIUS + (size - CONNECT_TILE) / 2, 0);
    lv_obj_set_style_border_opa(obj, (lv_opa_t)(200 * (CONNECT_PULSE_STEPS - value) / CONNECT_PULSE_STEPS), 0);
}

/* --- firmware update ------------------------------------------------------------------- */

#define UPDATE_FAILED_MS 5000
#define UPDATE_HAPPY_PCT 90
#define UPDATE_BAR_Y 300
#define UPDATE_BAR_H 18
#define UPDATE_BAR_W (SCREEN_SIZE - 2 * PAD)

/* Termi big in the middle, a progress bar under him and the percentage under that; the state in a pill */
static void build_update(void)
{
    lv_obj_t *root = ui.views[VIEW_UPDATE] = view(COLOR_BG);
    lv_obj_t *head = label(root, &nunito_15, COLOR_LABEL);
    lv_obj_set_style_text_letter_space(head, 1, 0);
    lv_label_set_text(head, "FIRMWARE-UPDATE");
    lv_obj_set_pos(head, PAD, PAD + 4);
    ui.up_state = pill(root, COLOR_VIOLET, COLOR_INK, "", &ui.up_state_text);
    lv_obj_align(ui.up_state, LV_ALIGN_TOP_RIGHT, -PAD, PAD - 6);
    ui.up_face = view_face(root, TERMI_SIZE_FAILED);
    lv_obj_align(termi_obj(ui.up_face), LV_ALIGN_TOP_MID, 0, 64);
    lv_obj_t *track = filled(root, COLOR_TRACK, LV_RADIUS_CIRCLE);
    lv_obj_set_size(track, UPDATE_BAR_W, UPDATE_BAR_H);
    lv_obj_set_pos(track, PAD, UPDATE_BAR_Y);
    ui.up_fill = filled(track, COLOR_VIOLET, LV_RADIUS_CIRCLE);
    lv_obj_set_height(ui.up_fill, UPDATE_BAR_H);
    ui.up_pct = label(root, &outfit_46, COLOR_WHITE);
    lv_obj_align(ui.up_pct, LV_ALIGN_TOP_MID, 0, UPDATE_BAR_Y + 34);
    ui.up_note = label(root, &nunito7_17, COLOR_LABEL);
    lv_obj_align(ui.up_note, LV_ALIGN_TOP_MID, 0, UPDATE_BAR_Y + 100);
}

static void render_update(void)
{
    static const struct {
        uint32_t color;
        const char *title;
        const char *note;
    } STATES[] = {
        [UI_UPDATE_RUNNING] = {COLOR_VIOLET, "Bijwerken", "Laat de computer aan en dichtbij"},
        [UI_UPDATE_DONE] = {COLOR_LIME, "Klaar", "Bliep start opnieuw"},
        [UI_UPDATE_FAILED] = {COLOR_RED, "Mislukt", "De huidige versie blijft draaien"},
    };
    int value = ui.update_pct < 0 ? 0 : ui.update_pct > 100 ? 100 : ui.update_pct;
    termi_mood_t mood = value >= UPDATE_HAPPY_PCT ? TERMI_HAPPY : TERMI_WORKING;
    if (ui.update_state == UI_UPDATE_DONE) {
        mood = TERMI_PARTY;
    }
    if (ui.update_state == UI_UPDATE_FAILED) {
        mood = TERMI_FAILED;
    }
    uint32_t color = STATES[ui.update_state].color;
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", value);
    set_bg(ui.up_state, color);
    set_text(ui.up_state_text, STATES[ui.update_state].title);
    set_text(ui.up_pct, pct);
    set_text(ui.up_note, STATES[ui.update_state].note);
    termi_set(ui.up_face, mood);
    set_bg(ui.up_fill, color);
    set_hidden(ui.up_fill, value == 0);
    lv_obj_set_width(ui.up_fill, LV_MAX(UPDATE_BAR_W * value / 100, UPDATE_BAR_H)); /* never narrower than round */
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

/* The Bluetooth sign and Termi taking turns in a tile, a title and a line under it, the board's name at the bottom */
static void build_connect(void)
{
    lv_obj_t *root = ui.views[VIEW_CONNECT] = view(COLOR_BG);
    for (int i = 0; i < 2; i++) { /* behind the tile */
        ui.cn_pulse[i] = box(root);
        lv_obj_set_style_border_width(ui.cn_pulse[i], 3, 0);
        lv_obj_set_style_border_color(ui.cn_pulse[i], lv_color_hex(COLOR_CYAN), 0);
        pulse_cb(ui.cn_pulse[i], CONNECT_PULSE_STEPS);
    }
    lv_obj_t *disc = ui.cn_disc = filled(root, COLOR_CYAN, CONNECT_TILE_RADIUS);
    lv_obj_set_size(disc, CONNECT_TILE, CONNECT_TILE);
    lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, CONNECT_TILE_Y);
    ui.cn_rune_box = box(disc);
    lv_obj_set_size(ui.cn_rune_box, RUNE_BOX, RUNE_BOX);
    lv_obj_center(ui.cn_rune_box);
    ui.cn_rune = line(ui.cn_rune_box, ui.cn_rune_pts, 6, 9, COLOR_INK);
    ui.cn_crack = line(ui.cn_rune_box, ui.cn_crack_pts, 5, 9, COLOR_RED); /* in the tile's colour: the sign broken */
    /* The face gets its own box: the face animates its own opacity, the morph fades this box. */
    ui.cn_face_box = box(disc);
    lv_obj_set_size(ui.cn_face_box, TERMI_SIZE_DONE, TERMI_SIZE_DONE);
    lv_obj_center(ui.cn_face_box);
    ui.cn_face = view_face(ui.cn_face_box, TERMI_SIZE_DONE);
    /* The pop-up overshoots its size: let it past the boxes. */
    lv_obj_set_overflow_visible(ui.cn_face_box, true);
    /* A Bluetooth badge on the tile's corner once connected */
    ui.cn_badge = filled(root, COLOR_LIME, LV_RADIUS_CIRCLE);
    lv_obj_set_size(ui.cn_badge, CONNECT_BADGE, CONNECT_BADGE);
    lv_obj_set_style_border_width(ui.cn_badge, 4, 0);
    lv_obj_set_style_border_color(ui.cn_badge, lv_color_hex(COLOR_INK), 0);
    lv_obj_align_to(ui.cn_badge, disc, LV_ALIGN_BOTTOM_RIGHT, 10, 10);
    lv_obj_t *badge_rune = box(ui.cn_badge);
    lv_obj_set_size(badge_rune, 18, 26);
    lv_obj_center(badge_rune);
    line(badge_rune, BT_MID, 6, 3, COLOR_INK);
    ui.cn_mode = -1;

    ui.cn_title = label(root, &outfit_34, COLOR_WHITE);
    lv_obj_align(ui.cn_title, LV_ALIGN_TOP_MID, 0, CONNECT_TILE_Y + CONNECT_TILE + 48);
    ui.cn_body = label(root, &nunito7_17, COLOR_LABEL);
    lv_obj_set_width(ui.cn_body, SCREEN_SIZE - 2 * 40);
    lv_obj_set_style_text_align(ui.cn_body, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui.cn_body, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(ui.cn_body, LV_ALIGN_TOP_MID, 0, CONNECT_TILE_Y + CONNECT_TILE + 96);
    ui.cn_chip = pill(root, COLOR_TILE, COLOR_LABEL, "", &ui.cn_chip_text);
    lv_obj_align(ui.cn_chip, LV_ALIGN_BOTTOM_MID, 0, -PAD);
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
    lv_line_set_points_mutable(ui.cn_rune, ui.cn_rune_pts, 6);
    lv_line_set_points_mutable(ui.cn_crack, ui.cn_crack_pts, 5);
    lv_obj_set_style_opa(ui.cn_rune_box, (lv_opa_t)(LV_OPA_COVER - LV_OPA_COVER * gone / MORPH_STEPS), 0);
}

/* Grows past its size up to MORPH_PEAK, then settles: Termi pops up. */
static void morph_face(int32_t grown)
{
    int32_t top = 256 + MORPH_BUMP;
    int32_t zoom = top * grown / MORPH_PEAK;
    if (grown > MORPH_PEAK) {
        zoom = 256 + MORPH_BUMP * (MORPH_STEPS - grown) / (MORPH_STEPS - MORPH_PEAK);
    }
    termi_zoom(ui.cn_face, zoom);
    int32_t shown = grown * 3 > MORPH_STEPS ? MORPH_STEPS : grown * 3; /* fully there within its first third */
    lv_obj_set_style_opa(ui.cn_face_box, (lv_opa_t)(LV_OPA_COVER * shown / MORPH_STEPS), 0);
}

/* Bluetooth sign and Termi take turns in the tile: the sign spins and shrinks away while Termi pops up from the
 * middle, overshooting a little. Played backwards Termi shrinks and the sign spins back. */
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

/* Look of each state: colour, Termi's mood, broken sign, texts. Set once per change of state. */
static void style_connect(connect_mode_t mode)
{
    static const struct {
        uint32_t color;
        termi_mood_t mood;
        const char *title;
        const char *body;
    } MODES[] = {
        [CONNECT_SEARCH] = {COLOR_CYAN, TERMI_WAITING, "Verbinden…", "Zoekt via Bluetooth naar je laptop"},
        [CONNECT_UNPAIRED] = {COLOR_CYAN, TERMI_WAITING, "Nog niet gekoppeld", "Houd het scherm 3 seconden vast om te koppelen"},
        [CONNECT_PAIR] = {COLOR_YELLOW, TERMI_WAITING, "Koppelen", "Kies Koppelen in de Bliep-app op je laptop"},
        [CONNECT_LOST] = {COLOR_RED, TERMI_WORRIED, "Verbinding kwijt", "Probeert opnieuw te verbinden met je laptop"},
        [CONNECT_OK] = {COLOR_LIME, TERMI_HAPPY, "Verbonden!", "Even wachten op de eerste gegevens"},
    };
    ui.cn_mode = mode;
    uint32_t color = MODES[mode].color;
    bool ok = mode == CONNECT_OK; /* connected: the whole screen in lime, like good news */
    termi_set(ui.cn_face, MODES[mode].mood);
    set_bg(ui.views[VIEW_CONNECT], ok ? COLOR_LIME : COLOR_BG);
    set_bg(ui.cn_disc, ok ? COLOR_INK : color);
    set_text(ui.cn_title, MODES[mode].title);
    set_color(ui.cn_title, ok ? COLOR_INK : COLOR_WHITE);
    set_text(ui.cn_body, MODES[mode].body);
    set_color(ui.cn_body, ok ? COLOR_INK : COLOR_LABEL);
    set_bg(ui.cn_chip, ok ? COLOR_INK : COLOR_TILE);
    set_color(ui.cn_chip_text, ok ? COLOR_LIME : COLOR_LABEL);
    set_hidden(ui.cn_crack, mode != CONNECT_LOST);
    set_hidden(ui.cn_badge, !ok);
    for (int i = 0; i < 2; i++) {
        lv_anim_delete(ui.cn_pulse[i], pulse_cb);
        set_hidden(ui.cn_pulse[i], ok);
        set_border_color(ui.cn_pulse[i], color);
        if (!ok) { /* two rings, half a beat apart */
            lv_anim_t anim;
            lv_anim_init(&anim);
            lv_anim_set_var(&anim, ui.cn_pulse[i]);
            lv_anim_set_exec_cb(&anim, pulse_cb);
            lv_anim_set_values(&anim, 0, CONNECT_PULSE_STEPS);
            lv_anim_set_duration(&anim, CONNECT_PULSE_MS);
            lv_anim_set_delay(&anim, (uint32_t)(i * CONNECT_PULSE_MS / 2));
            lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
            lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&anim);
        }
    }
    lv_anim_delete(ui.cn_rune_box, morph_cb);
    if (ok) { /* only the happy face, with the badge */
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
        snprintf(chip, sizeof(chip), "%s · nog %d:%02d", ui.link.name, ui.link.pairing_seconds_left / 60,
                 ui.link.pairing_seconds_left % 60);
    }
    bool ok = mode == CONNECT_OK;
    style_bar(PAD, ok ? COLOR_INK : COLOR_LABEL, ok ? COLOR_INK : COLOR_LIME, "BLUETOOTH");
    set_text(ui.cn_chip_text, chip);
    set_hidden(ui.cn_chip, chip[0] == '\0');
}

/* --- overlays -------------------------------------------------------------------------- */

static void build_toast(void)
{
    /* As the overview's status card, over it: a session or agent that starts, in Claude's working colour */
    status_card_t c = status_card(lv_layer_top(), COLOR_VIOLET, "+");
    lv_obj_set_hidden(c.check, true);
    set_color(c.title, COLOR_WHITE);
    set_color(c.sub, COLOR_WHITE);
    ui.toast = c.card;
    ui.toast_title = c.title;
    ui.toast_text = c.sub;
    lv_obj_set_hidden(ui.toast, true);
}

static void render_toast(void)
{
    const char *id = ui.frame.toast.id;
    bool fresh = id[0] != '\0' && strcmp(id, ui.toast_id) != 0;
    if (fresh) {
        strlcpy(ui.toast_id, id, sizeof(ui.toast_id));
        lv_anim_delete(ui.toast, NULL); /* one that was still flying off */
        lv_obj_set_style_translate_x(ui.toast, 0, 0);
        set_text(ui.toast_title, ui.frame.toast.title);
        set_text(ui.toast_text, ui.frame.toast.text);
        set_hidden(ui.toast, false);
        ui.toast_until = now_ms() + TOAST_MS;
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, ui.toast);
        lv_anim_set_exec_cb(&anim, slide_y_cb);
        lv_anim_set_values(&anim, -(OV_CARD_Y + OV_CARD_H), 0); /* slides in from above the screen */
        lv_anim_set_duration(&anim, 350);
        lv_anim_set_path_cb(&anim, lv_anim_path_overshoot);
        lv_anim_start(&anim);
        return;
    }
    if (!lv_obj_is_hidden(ui.toast) && passed(ui.toast_until)) {
        set_hidden(ui.toast, true);
    }
}

/* Dimmed full-screen layer with a centred card in a warning colour, dark text on it, closed by a tap. */
static lv_obj_t *overlay_card(lv_obj_t **scrim, uint32_t color)
{
    *scrim = filled(lv_layer_top(), 0x000000, 0);
    lv_obj_set_style_bg_opa(*scrim, 204, 0);
    lv_obj_set_size(*scrim, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_t *card = filled(*scrim, color, OVERLAY_RADIUS);
    lv_obj_set_size(card, OVERLAY_W, OVERLAY_H);
    lv_obj_center(card);
    lv_obj_t *hint = label(card, &nunito7_15, COLOR_INK);
    lv_obj_set_style_text_opa(hint, ALERT_FOOT_OPA, 0);
    lv_label_set_text(hint, "Tik om te sluiten");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_hidden(*scrim, true);
    return card;
}

/* Title and line in the middle of an overlay card */
static lv_obj_t *overlay_text(lv_obj_t *card, lv_obj_t **title)
{
    *title = label(card, &outfit_26, COLOR_INK);
    lv_obj_align(*title, LV_ALIGN_TOP_MID, 0, 80);
    lv_obj_t *text = label(card, &nunito7_15, COLOR_INK);
    lv_obj_align(text, LV_ALIGN_TOP_MID, 0, 122);
    return text;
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
    lv_obj_t *track = filled(ui.limit_card, COLOR_INK, 7);
    lv_obj_set_style_bg_opa(track, LV_OPA_30, 0);
    lv_obj_set_size(track, LIMIT_TRACK_W, 14);
    lv_obj_align(track, LV_ALIGN_TOP_MID, 0, 36);
    ui.limit_fill = filled(track, COLOR_INK, 7);
    lv_obj_set_height(ui.limit_fill, 14);
    ui.limit_text = overlay_text(ui.limit_card, &ui.limit_title);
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
    set_bg(ui.limit_card, color);
    int width = pct * LIMIT_TRACK_W / 100;
    lv_obj_set_width(ui.limit_fill, width < 14 ? 14 : width);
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
    lv_obj_set_style_border_color(body, lv_color_hex(COLOR_INK), 0);
    lv_obj_set_style_radius(body, 7, 0);
    lv_obj_t *nub = filled(icon, COLOR_INK, 2);
    lv_obj_set_size(nub, 5, 12);
    lv_obj_set_pos(nub, 71, 11);
    ui.battery_fill = filled(icon, COLOR_INK, 3);
    lv_obj_set_pos(ui.battery_fill, 7, 7);
    lv_obj_set_size(ui.battery_fill, 10, 20); /* up to BATTERY_FILL_W wide inside the 70 px body */
    lv_obj_t *title;
    ui.battery_text = overlay_text(card, &title);
    lv_label_set_text(title, "Batterij bijna leeg");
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
    set_text(ui.battery_text, text);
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

/* After a volume button, at the bottom: a white card on a black edge, with the level as a solid green bar. */
static void build_volume_overlay(void)
{
    ui.volume = filled(lv_layer_top(), 0xFFFFFF, TILE_RADIUS);
    lv_obj_set_size(ui.volume, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_border_side(ui.volume, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(ui.volume, VOLUME_EDGE, 0);
    lv_obj_set_style_border_color(ui.volume, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(ui.volume, 20, 0);
    lv_obj_set_style_pad_top(ui.volume, 14, 0);
    lv_obj_set_style_pad_bottom(ui.volume, 14 + VOLUME_EDGE, 0);
    lv_obj_set_flex_flow(ui.volume, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui.volume, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ui.volume, 14, 0);
    ui.volume_title = label(ui.volume, &nunito_16, COLOR_INK);
    lv_obj_t *track = filled(ui.volume, VOLUME_TRACK, LV_RADIUS_CIRCLE);
    lv_obj_set_size(track, VOLUME_BAR_W, VOLUME_BAR_H);
    ui.volume_fill = filled(track, COLOR_LIME, LV_RADIUS_CIRCLE);
    lv_obj_set_height(ui.volume_fill, VOLUME_BAR_H);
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
    const char *title = "Volume";
    if (ui.frame.valid && !ui.frame.sound) {
        title = "Uit in de app";
    } else if (ui.frame.idle == IDLE_NIGHT || ui.view == VIEW_NIGHT) {
        title = "Nacht: stil";
    } else if (level == 0) {
        title = "Stil";
    }
    set_text(ui.volume_title, title);
    set_hidden(ui.volume_fill, level <= 0);
    lv_obj_set_width(ui.volume_fill, VOLUME_BAR_W * level / UI_VOLUME_STEPS);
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
        termi_move(ui.act_face, 0, 0, 0, 256);
        termi_set(ui.act_face, TERMI_IDLE);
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
    termi_set(ui.act_face, step->mood);
    termi_move(ui.act_face, step->dx, step->dy, step->rotation * 10, 256 + step->grow * 256 / 100);
}

static void start_act(termi_t *face)
{
    ui.act = rand() % ACT_COUNT;
    ui.act_step = 0;
    ui.act_face = face;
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

/* 0 .. 1000 eased in and out over 0 .. span: a smooth start and end (smoothstep). */
static int ease(uint32_t t, uint32_t span)
{
    int64_t x = t >= span ? span : t;
    int64_t s = span;
    return (int)(1000 * x * x * (3 * s - 2 * x) / (s * s * s));
}

static void light(int level)
{
    if (level != ui.lit) {
        ui.lit = level;
        board_set_brightness((uint8_t)level);
    }
}

static void fade_step(lv_timer_t *timer)
{
    uint32_t t = now_ms() - ui.fade_start;
    light(ui.fade_from + (ui.fade_to - ui.fade_from) * ease(t, FADE_MS) / 1000);
    if (t >= FADE_MS) {
        lv_timer_delete(timer);
        ui.fade_timer = NULL;
    }
}

static void stop_fade(void)
{
    if (ui.fade_timer != NULL) {
        lv_timer_delete(ui.fade_timer);
        ui.fade_timer = NULL;
    }
}

/* From the level the panel shows now to the new one, gradually; right away when the level now is unknown. */
static void fade_to(int level)
{
    stop_fade();
    if (ui.lit < 0) {
        light(level);
        return;
    }
    ui.fade_from = ui.lit;
    ui.fade_to = level;
    ui.fade_start = now_ms();
    ui.fade_timer = lv_timer_create(fade_step, BRIGHTNESS_STEP_MS, NULL);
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
        fade_to(level);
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
    ui.sn_result = NULL;
    ui.cn_face = NULL;
    ui.up_face = NULL;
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
            termi_destroy(ui.faces[i]);
        }
        lv_obj_delete(ui.views[ui.view]);
        ui.views[ui.view] = NULL;
    }
    forget_view();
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
        termi_set(ui.nt_face, TERMI_SLEEP);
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

static termi_t *active_face(void)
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
    termi_t *face = active_face();
    if (face != NULL && due(ui.next_blink_at)) {
        termi_blink(face);
        ui.next_blink_at = now + BLINK_MS + (uint32_t)(rand() % BLINK_MS);
    }
    bool resting = ui.view == VIEW_REST || ui.view == VIEW_BORED;
    if (resting && ui.act < 0 && due(ui.next_act_at)) {
        bool bored = ui.view == VIEW_BORED;
        start_act(bored ? ui.bd_face : ui.rs_face);
    }
    if (due(ui.next_shift_at)) {
        shift_stage();
        bool still = resting || ui.view == VIEW_CAMERA; /* hours of the same picture during a call: burn-in */
        ui.next_shift_at = now + (still ? SHIFT_IDLE_S : SHIFT_EVERY_S) * 1000;
    }
}

/* --- brightness pulses ------------------------------------------------------------------- */

/* base -> 100 -> base ... ending on 100: one smooth breath per PULSE_MS, more for more urgent alerts. */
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
    light(base + (ATTENTION_BRIGHTNESS - base) * ease((uint32_t)up, PULSE_MS / 2) / 1000);
}

/* A snoozed alert gone from the frames: when it comes back it is new again (entrance, pulse and sound). */
static void forget_snoozed(const frame_t *frame)
{
    if (ui.snoozed[0] == '\0' || strcmp(frame->ack, ui.snoozed) == 0) {
        return;
    }
    char *seen[] = {ui.alert_ack, ui.al_shown, ui.alert_sounded, ui.rest_ack};
    for (size_t i = 0; i < sizeof(seen) / sizeof(seen[0]); i++) {
        if (strcmp(seen[i], ui.snoozed) == 0) {
            seen[i][0] = '\0';
        }
    }
    ui.snoozed[0] = '\0';
}

/* Pulses once per new alert; a repeated frame with the same ack id stays quiet. */
static void maybe_pulse(const frame_t *frame)
{
    bool fresh = frame->ack[0] != '\0' && strcmp(frame->ack, ui.alert_ack) != 0;
    if (ui.updating || !fresh || frame->pulses <= 0 || frame->idle == IDLE_NIGHT) {
        return; /* during an update (also the failed screen) the alert keeps its pulse for later */
    }
    strlcpy(ui.alert_ack, frame->ack, sizeof(ui.alert_ack));
    ui.pulse_start = now_ms();
    ui.pulse_length = (uint32_t)(frame->pulses * PULSE_MS - PULSE_MS / 2);
    stop_fade(); /* the pulse takes over */
    if (ui.pulse_timer == NULL) {
        ui.pulse_timer = lv_timer_create(pulse_step, BRIGHTNESS_STEP_MS, NULL);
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

/* Termi opens the screen behind what it says: a red pipeline, a denied MR, high usage, otherwise the sessions. */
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

/* The weather, Claude Code, MR and pipeline tiles, the status card and Termi on the overview open their screen. */
static view_t tile_at(const lv_point_t *point)
{
    static const view_t TARGETS[] = {VIEW_SESSIONS, VIEW_MRS, VIEW_PIPES};
    int x = point->x - lv_obj_get_x(ui.stage) - PAD;
    int y = point->y - lv_obj_get_y(ui.stage);
    bool weather = x >= WX_X - PAD && x < WX_X - PAD + WX_W && y >= WX_Y && y < WX_Y + WX_H;
    if (weather) {
        return VIEW_WEATHER;
    }
    bool card = x >= 0 && x < SCREEN_SIZE - 2 * PAD && y >= OV_CARD_Y && y < OV_CARD_Y + OV_CARD_H;
    bool termi = !lv_obj_is_hidden(termi_obj(ui.ov_face)) && y >= OV_CARD_Y + OV_CARD_H && y < TILE_Y;
    if (card || termi) {
        return bliep_target();
    }
    if (y < TILE_Y || y >= TILE_Y + TILE_H || x < 0) {
        return VIEW_COUNT;
    }
    int index = x / (TILE_W + TILE_GAP);
    bool inside = x % (TILE_W + TILE_GAP) < TILE_W && index < 3;
    return inside ? TARGETS[index] : VIEW_COUNT;
}

/* Whether a point on the screen lies on an object (by its coordinates on the screen) */
static bool point_on(lv_obj_t *obj, const lv_point_t *point)
{
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    return point->x >= a.x1 && point->x <= a.x2 && point->y >= a.y1 && point->y <= a.y2;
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
    bool on_meet = ui.frame.agenda.meet && point_on(ui.ov_ag_meet, point);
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

/* A permission prompt: a tap on a button answers like the swipe; a tap next to them does nothing, so a missed
 * button does not lose the prompt. */
static bool permission_tapped(const lv_point_t *point)
{
    bool asks = ui.view == VIEW_ALERT && ui.frame.alert.permission[0] != '\0';
    if (!asks) {
        return false;
    }
    if (point_on(ui.al_allow, point)) {
        return answer_permission(LV_DIR_RIGHT);
    }
    if (point_on(ui.al_deny, point)) {
        return answer_permission(LV_DIR_LEFT);
    }
    return true;
}

/* An alert with a button (e.g. "Open Meet"): only the button opens; a tap next to it does nothing, a swipe closes. */
static bool missed_alert_button(const lv_point_t *point)
{
    bool has_button = ui.view == VIEW_ALERT && ui.frame.ack[0] != '\0' && !lv_obj_is_hidden(ui.al_button);
    return has_button && !point_on(ui.al_button, point);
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
    if (permission_tapped(point) || missed_alert_button(point)) {
        return;
    }
    bool can_ack = ui.frame.ack[0] != '\0' && needs_attention(ui.view);
    if (can_ack) {
        send_ack(ui.frame.ack);
    }
    if (!can_ack) {
        send("{\"t\":\"touch\"}");
    }
    termi_t *face = active_face();
    if (face != NULL) {
        termi_blink(face);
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

static void toast_gone(lv_anim_t *anim)
{
    lv_obj_t *toast = anim->var;
    set_hidden(toast, true);
    lv_obj_set_style_translate_x(toast, 0, 0);
    lv_obj_set_style_translate_y(toast, 0, 0);
}

/* A swipe that starts on the toast swipes it away, off the screen in the swipe's direction; nothing else happens. */
static bool dismiss_toast(lv_dir_t dir)
{
    if (lv_obj_is_hidden(ui.toast)) {
        return false;
    }
    if (!point_on(ui.toast, &ui.press_point)) {
        return false;
    }
    lv_anim_delete(ui.toast, NULL);
    bool horizontal = dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT;
    bool back = dir == LV_DIR_LEFT || dir == LV_DIR_TOP;
    int32_t far = dir == LV_DIR_TOP ? OV_CARD_Y + OV_CARD_H : SCREEN_SIZE;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui.toast);
    lv_anim_set_exec_cb(&anim, horizontal ? slide_x_cb : slide_y_cb);
    lv_anim_set_values(&anim, horizontal ? lv_obj_get_style_translate_x(ui.toast, 0) : lv_obj_get_style_translate_y(ui.toast, 0),
                       back ? -far : far);
    lv_anim_set_duration(&anim, TOAST_OUT_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&anim, toast_gone);
    lv_anim_start(&anim);
    return true;
}

static void on_gesture(void)
{
    /* LVGL still reports a click on release after a quick swipe: a swipe must never count as a tap. */
    lv_indev_wait_release(lv_indev_active());
    if (ui.view == VIEW_SNAKE) {
        snake_swipe(lv_indev_get_gesture_dir(lv_indev_active()));
        return;
    }
    if (dismiss_toast(lv_indev_get_gesture_dir(lv_indev_active()))) {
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
    if (ui.view == VIEW_ALERT && dir == LV_DIR_BOTTOM && ui.frame.alert.snooze && ui.frame.ack[0] != '\0') {
        strlcpy(ui.snoozed, ui.frame.ack, sizeof(ui.snoozed));
        close_alert("snooze", ui.frame.ack, opposite(dir)); /* put off: it comes back later */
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
        lv_indev_get_point(lv_indev_active(), &ui.press_point);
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
    ui.lit = -1;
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
    forget_snoozed(frame);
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
    if (screen_changed) {
        ui.swipe_view = VIEW_COUNT;
    }
    render();
    maybe_pulse(frame);
    maybe_sound(frame);
    termi_t *face = active_face();
    if (woke && face != NULL) {
        termi_blink(face);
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
        ui.celebrate_until = now_ms() + CELEBRATE_MS; /* a happy Termi before the overview takes over */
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
