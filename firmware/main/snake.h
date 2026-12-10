#pragma once
/* Snake, hidden behind five taps on the overview: the game itself, without drawing (ui.c draws it). */

#include <stdbool.h>
#include <stdint.h>

#define SNAKE_COLS 20
#define SNAKE_ROWS 20
#define SNAKE_CELLS (SNAKE_COLS * SNAKE_ROWS)
#define SNAKE_START_LENGTH 4

typedef struct {
    uint8_t x;
    uint8_t y;
} snake_cell_t;

typedef struct {
    snake_cell_t body[SNAKE_CELLS]; /* ring buffer: body[tail] .. body[head] */
    int head;
    int length;
    int dx; /* direction of the last step */
    int dy;
    int next_dx; /* the direction swiped since: taken on the next step */
    int next_dy;
    snake_cell_t food;
    int score;
    bool alive;
    uint32_t seed;
} snake_t;

void snake_reset(snake_t *snake, uint32_t seed);
/* A swipe: turning back onto itself is ignored. */
void snake_turn(snake_t *snake, int dx, int dy);
/* One step; false once it hit a wall or itself (or filled the board). */
bool snake_step(snake_t *snake);
/* Faster as it grows. */
int snake_interval_ms(const snake_t *snake);
snake_cell_t snake_at(const snake_t *snake, int index); /* 0 = head */
