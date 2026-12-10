#include "snake.h"

#include <string.h>

#define START_INTERVAL_MS 190
#define FASTEST_INTERVAL_MS 80
#define SPEED_UP_MS 5 /* per bite */

/* Small xorshift: the same game for the same seed, so it can be tested. */
static uint32_t next_random(snake_t *snake)
{
    uint32_t x = snake->seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    snake->seed = x;
    return x;
}

snake_cell_t snake_at(const snake_t *snake, int index)
{
    return snake->body[(snake->head - index + SNAKE_CELLS) % SNAKE_CELLS];
}

static bool on_snake(const snake_t *snake, snake_cell_t cell, int skip_tail)
{
    for (int i = 0; i < snake->length - skip_tail; i++) {
        snake_cell_t part = snake_at(snake, i);
        if (part.x == cell.x && part.y == cell.y) {
            return true;
        }
    }
    return false;
}

/* Food on a random free cell: counted along the free cells, so it never takes long. */
static bool place_food(snake_t *snake)
{
    int free = SNAKE_CELLS - snake->length;
    if (free <= 0) {
        return false;
    }
    int pick = (int)(next_random(snake) % (uint32_t)free);
    for (int i = 0; i < SNAKE_CELLS; i++) {
        snake_cell_t cell = {(uint8_t)(i % SNAKE_COLS), (uint8_t)(i / SNAKE_COLS)};
        if (on_snake(snake, cell, 0)) {
            continue;
        }
        if (pick-- == 0) {
            snake->food = cell;
            return true;
        }
    }
    return false;
}

void snake_reset(snake_t *snake, uint32_t seed)
{
    memset(snake, 0, sizeof(*snake));
    snake->seed = seed != 0 ? seed : 0x9E3779B9u; /* xorshift never leaves 0 */
    snake->length = SNAKE_START_LENGTH;
    for (int i = 0; i < SNAKE_START_LENGTH; i++) { /* in the middle, heading right */
        snake->body[i] = (snake_cell_t){(uint8_t)(SNAKE_COLS / 2 - SNAKE_START_LENGTH + 1 + i), SNAKE_ROWS / 2};
    }
    snake->head = SNAKE_START_LENGTH - 1;
    snake->dx = snake->next_dx = 1;
    snake->alive = true;
    place_food(snake);
}

void snake_turn(snake_t *snake, int dx, int dy)
{
    if (dx == -snake->dx && dy == -snake->dy) {
        return;
    }
    snake->next_dx = dx;
    snake->next_dy = dy;
}

bool snake_step(snake_t *snake)
{
    if (!snake->alive) {
        return false;
    }
    snake->dx = snake->next_dx;
    snake->dy = snake->next_dy;
    snake_cell_t head = snake_at(snake, 0);
    int x = head.x + snake->dx;
    int y = head.y + snake->dy;
    bool wall = x < 0 || x >= SNAKE_COLS || y < 0 || y >= SNAKE_ROWS;
    snake_cell_t next = {(uint8_t)x, (uint8_t)y};
    bool eats = !wall && next.x == snake->food.x && next.y == snake->food.y;
    /* The tail moves away this step, unless it grows: then moving onto it is a bite. */
    if (wall || on_snake(snake, next, eats ? 0 : 1)) {
        snake->alive = false;
        return false;
    }
    snake->head = (snake->head + 1) % SNAKE_CELLS;
    snake->body[snake->head] = next;
    if (!eats) {
        return true;
    }
    snake->length++;
    snake->score++;
    snake->alive = place_food(snake); /* a full board: nothing left to eat, game won */
    return snake->alive;
}

int snake_interval_ms(const snake_t *snake)
{
    int interval = START_INTERVAL_MS - snake->score * SPEED_UP_MS;
    return interval < FASTEST_INTERVAL_MS ? FASTEST_INTERVAL_MS : interval;
}
