#pragma once
/* All screens of the board. Every function must be called with the LVGL lock held. */

#include <stdbool.h>

#include "board.h"
#include "frame.h"

typedef struct {
    void (*send)(const char *json);   /* message to the bridge (BLE notify) */
    void (*start_pairing)(void);      /* long press: open the pairing window */
    int (*load_snake_high)(void);     /* Snake's high score, kept across restarts (may be NULL) */
    void (*save_snake_high)(int score);
} ui_callbacks_t;

typedef struct {
    bool connected;
    bool ever_connected;
    bool bonded;                       /* a computer is paired: otherwise the screen explains the long press */
    int pairing_seconds_left;          /* 0 when not in pairing mode */
    char name[24];
} ui_link_t;

void ui_init(const ui_callbacks_t *callbacks);
void ui_apply_frame(const frame_t *frame);
void ui_set_link(const ui_link_t *link);
void ui_set_battery(const board_battery_t *battery);

/* Firmware update: from the start everything else on the screen stops; pct 0..100. */
typedef enum {
    UI_UPDATE_RUNNING,
    UI_UPDATE_DONE,
    UI_UPDATE_FAILED,
} ui_update_t;

void ui_set_update(ui_update_t state, int pct);
