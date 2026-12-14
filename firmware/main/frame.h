#pragma once
/* Display-ready frame (format v2) as sent by the bridge, see bridge/bliep/screen.py. */

#include <stdbool.h>
#include <stdint.h>

#define FRAME_CARDS 3
#define FRAME_ALERT_ACCS 2 /* = FACE_ACC_SLOTS */
#define FRAME_SESSIONS 3
#define FRAME_AGENTS 3
#define FRAME_LIST 5
#define FRAME_HOURS 6
#define FRAME_RAIN 8

typedef enum {
    SCREEN_OVERVIEW,
    SCREEN_SESSIONS,
    SCREEN_USAGE,
    SCREEN_ALERT,
    SCREEN_MRS,   /* demo only: normally opened by tapping the overview tile */
    SCREEN_PIPES, /* idem */
    SCREEN_WEATHER, /* idem, from the weather tile */
} screen_kind_t;

typedef enum {
    IDLE_NONE,
    IDLE_REST,
    IDLE_BORED,
    IDLE_NIGHT,
    IDLE_CAMERA, /* my webcam is on: Bliep's camera screen */
} idle_level_t;

#define FRAME_BRIGHTNESS 60 /* percent, until the bridge sends its own */

/* Screens the board draws itself; the bridge only asks for them in demo mode. */
typedef enum {
    DEMO_NONE,
    DEMO_CONNECT,
    DEMO_CONNECTED,
    DEMO_LOST,
    DEMO_BATTERY,
} demo_t;

typedef struct {
    char value[12];
    char text[32];
    uint32_t dot;
} frame_tile_t;

typedef struct {
    char name[12]; /* "sombrero", "moustache", ... as in ACC_NAMES */
    uint32_t color;
} frame_acc_t;

typedef struct {
    int pct; /* -1: no data */
    char reset[32];
    bool high;
} frame_bar_t;

typedef struct {
    char name[24];
    bool running;
    char model[16];
    uint32_t model_color;
    char tokens[10];
} frame_agent_t;

typedef struct {
    char client[24];
    char title[40];
    char badge[8];
    uint32_t badge_color;
    frame_agent_t agents[FRAME_AGENTS];
    int agent_count;
} frame_session_t;

typedef struct {
    char big[32];
    char small[56];
} frame_card_t;

/* Row of the MR or pipeline list: [big, tag, line, badge, badge colour] */
typedef struct {
    char big[32];
    char tag[16];
    char line[56];
    char badge[16];
    uint32_t badge_color;
} frame_row_t;

/* One column of the hourly weather strip: [time, icon, temp, rain chance] */
typedef struct {
    char time[8];
    char icon[24];
    char temp[8];
    char chance[8];
} frame_hour_t;

typedef struct {
    char head[40];
    char foot[40];
    frame_row_t rows[FRAME_LIST];
    int count;
} frame_list_t;

typedef struct {
    bool valid;
    char icon[24];
    char temp[8];
    char precip[8];
    char wind[12];
    char range[20];
    char text[48];
    char lunch[40];
    /* detail screen */
    frame_hour_t hours[FRAME_HOURS];
    int hour_count;
    uint8_t rain[FRAME_RAIN]; /* 0.1 mm per 15 minutes, from now on */
    int rain_count;
    char note[40];
    char sun[24];
} frame_weather_t;

typedef struct {
    bool valid;
    int64_t time;
    char tz[48];
    int brightness; /* 1..100 */
    bool sound;     /* the companion's switch: sounds on the board on or off */
    idle_level_t idle;
    screen_kind_t screen;
    demo_t demo;
    char head[32];
    char ack[96];
    int pulses; /* brightness pulses for a new alert: more for more urgent ones */
    char camera_since[8]; /* "HH:MM" the webcam went on, for the camera screen */
    struct {
        char calm[24];
        frame_tile_t claude;
        frame_tile_t mrs;
        frame_tile_t pipes;
        char mood[16];
        uint32_t color;
        char title[32];
        char sub[48];
        int level;       /* Bliep's level; 0 = not sent */
        int xp_pct;      /* progress to the next level, 0..100 */
        char acc[12];    /* accessory Bliep wears today ("cap", "crown", ...); empty = none */
        uint32_t acc_color;
    } overview;
    frame_weather_t weather;
    struct {
        frame_bar_t five;
        frame_bar_t week;
        char msg[64];
        char mood[16];
    } usage;
    struct {
        char head[40];
        char foot_left[32];
        char foot_right[32];
        frame_session_t items[FRAME_SESSIONS];
        int count;
    } sessions;
    frame_list_t mrs;
    frame_list_t pipes;
    struct {
        uint32_t bg;
        uint32_t ink;
        uint32_t face; /* Bliep's colour on this alert: the ink unless the bridge sends another */
        char mood[16];
        char tag[24];
        char title[32];
        char ago[24];
        frame_card_t cards[FRAME_CARDS];
        int card_count;
        char foot_left[32];
        char foot_right[32];
        int64_t at;
        int duration; /* 0: stays until tapped */
        char effect[12];
        char button[20]; /* e.g. "Open Meet"; empty = no button */
        char question[200]; /* what Claude asks (UTF-8, at most 160 characters); empty = none */
        char permission[48]; /* id to answer with a swipe: right allows, left denies; empty = no permission prompt */
        char sound[16];      /* sound with this alert ("site_down"); empty = a silent alert */
        frame_acc_t accs[FRAME_ALERT_ACCS]; /* what Bliep wears on this alert instead of today's accessory */
        int acc_count;
    } alert;
    struct {
        bool valid; /* a deploy of mine to production runs: it takes the middle row of the overview */
        char title[40];
        char ref[24];
        int pct;
        char stage[24];
        char job[40];
        char id[48];
    } deploy;
    struct {
        bool valid; /* an appointment within 30 minutes: it takes the middle row of the overview */
        char title[48];
        char when[24];
        char in[24];
        bool meet;
        char id[64];
    } agenda;
    struct {
        char since[8];
        char date[32];
        char weather[48];
    } rest;
    struct {
        char text[64];
        char id[32];
    } toast;
    struct {
        int pct; /* 0: no limit card */
        char title[32];
        char line[64];
    } limit;
} frame_t;

bool frame_parse(const char *json, frame_t *out);
