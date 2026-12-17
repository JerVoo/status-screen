#pragma once
/* Display-ready frame (format v2) as sent by the bridge, see bridge/bliep/screen.py. */

#include <stdbool.h>
#include <stdint.h>

#define FRAME_CARDS 3
#define FRAME_SESSIONS 3
#define FRAME_AGENTS 2
#define FRAME_LIST 4
#define FRAME_HOURS 5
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
    int pct; /* -1: no data */
    char reset[32];
    bool high;
    int elapsed;   /* part of the window passed, in %; -1: unknown */
    int projected; /* use at the reset at the pace so far, in %; -1: too early to tell */
    char pace[40]; /* "~102% bij reset" */
    uint32_t pace_color;
} frame_bar_t;

typedef struct {
    char name[48]; /* what a subagent does, as the terminal shows it */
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
    int task_total; /* Claude's task list: 0 = none (or all done) */
    int task_done;
    char task_step[56]; /* the task underway */
    char task_eta[16];  /* "nog ~12 min"; empty until two tasks are done */
    char model[16];     /* the main agent's model */
    uint32_t model_color;
    char meta[48];   /* "48,2k tokens · al 6 min bezig" */
    char detail[64]; /* what a waiting session asks */
} frame_session_t;

typedef struct {
    char big[32];
    char small[56];
    char right[16]; /* a time or the approvals; empty = none */
} frame_card_t;

/* Alert layouts: a coloured card on top of the dark screen, a big Termi in its middle, or the whole screen in colour */
typedef enum {
    FRAME_LAYOUT_HERO,
    FRAME_LAYOUT_CENTER,
    FRAME_LAYOUT_FULL,
} frame_layout_t;

/* Row of the MR or pipeline list: [big, tag, line, badge, badge colour] */
typedef struct {
    char big[32];
    char tag[16];
    char line[56];
    char badge[16];
    uint32_t badge_color;
    int pct; /* a running pipeline's progress for its bar; -1: no bar */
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
        frame_layout_t layout;
        char mood[16];
        char tag[24];
        char title[32];
        frame_card_t cards[FRAME_CARDS];
        bool numbered; /* number the cards (the waiting sessions) */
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
        bool snooze;         /* a swipe down puts it off for a while (only an alert that stays) */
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
        char title[24];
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
