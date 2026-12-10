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

static bool same(snake_cell_t a, snake_cell_t b)
{
    return a.x == b.x && a.y == b.y;
}

static bool on_snake(const snake_t *snake, snake_cell_t cell, int skip_tail)
{
    for (int i = 0; i < snake->length - skip_tail; i++) {
        if (same(snake_at(snake, i), cell)) {
            return true;
        }
    }
    return false;
}

static snake_cell_t nowhere(void)
{
    return (snake_cell_t){UINT8_MAX, UINT8_MAX};
}

bool snake_on_board(snake_cell_t cell)
{
    return cell.x < SNAKE_COLS && cell.y < SNAKE_ROWS;
}

static bool taken(const snake_t *snake, snake_cell_t cell, snake_cell_t also)
{
    return on_snake(snake, cell, 0) || same(cell, also);
}

/* A random free cell, not on the snake nor on `also`: counted along the free cells, so it never takes long. */
static bool pick_free(snake_t *snake, snake_cell_t also, snake_cell_t *out)
{
    bool also_free = snake_on_board(also) && !on_snake(snake, also, 0);
    int free = SNAKE_CELLS - snake->length - (also_free ? 1 : 0);
    if (free <= 0) {
        return false;
    }
    int pick = (int)(next_random(snake) % (uint32_t)free);
    for (int i = 0; i < SNAKE_CELLS; i++) {
        snake_cell_t cell = {(uint8_t)(i % SNAKE_COLS), (uint8_t)(i / SNAKE_COLS)};
        if (taken(snake, cell, also)) {
            continue;
        }
        if (pick-- == 0) {
            *out = cell;
            return true;
        }
    }
    return false;
}

static bool place_food(snake_t *snake)
{
    snake_cell_t cell;
    if (snake->length >= SNAKE_CELLS) {
        return false;
    }
    if (!pick_free(snake, snake->bonus_on ? snake->bonus : nowhere(), &cell)) {
        snake->food = nowhere(); /* the last free cell holds the bonus: nothing else to eat */
        return true;
    }
    snake->food = cell;
    return true;
}

/* Now and then a bite brings a bonus next to the food, for a while. */
static void maybe_bonus(snake_t *snake, uint32_t now)
{
    bool lucky = next_random(snake) % SNAKE_BONUS_CHANCE == 0;
    if (snake->bonus_on || !lucky) {
        return;
    }
    snake->bonus_on = pick_free(snake, snake->food, &snake->bonus);
    snake->bonus_until = now + SNAKE_BONUS_MS;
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
    snake->bonus = nowhere();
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

static bool passed(uint32_t now, uint32_t moment)
{
    return (int32_t)(now - moment) >= 0;
}

/* What the head lands on: points, and cells to grow over the next steps. */
static void eat(snake_t *snake, snake_cell_t next, uint32_t now)
{
    if (snake->bonus_on && same(next, snake->bonus)) {
        snake->bonus_on = false;
        snake->score += SNAKE_BONUS_POINTS;
        snake->grow += SNAKE_BONUS_POINTS;
        return;
    }
    if (!same(next, snake->food)) {
        return;
    }
    snake->score++;
    snake->grow++;
    maybe_bonus(snake, now);
}

bool snake_step(snake_t *snake, uint32_t now)
{
    if (!snake->alive) {
        return false;
    }
    if (snake->bonus_on && passed(now, snake->bonus_until)) {
        snake->bonus_on = false;
    }
    snake->dx = snake->next_dx;
    snake->dy = snake->next_dy;
    snake_cell_t head = snake_at(snake, 0);
    int x = head.x + snake->dx;
    int y = head.y + snake->dy;
    bool wall = x < 0 || x >= SNAKE_COLS || y < 0 || y >= SNAKE_ROWS;
    snake_cell_t next = {(uint8_t)x, (uint8_t)y};
    bool bites = !wall && (same(next, snake->food) || (snake->bonus_on && same(next, snake->bonus)));
    bool grows = snake->grow > 0 || bites;
    /* The tail moves away this step, unless it grows: then moving onto it is a bite. */
    if (wall || on_snake(snake, next, grows ? 0 : 1)) {
        snake->alive = false;
        return false;
    }
    snake->head = (snake->head + 1) % SNAKE_CELLS;
    snake->body[snake->head] = next;
    eat(snake, next, now);
    if (snake->grow > 0) {
        snake->grow--;
        snake->length++;
    }
    bool ate = same(next, snake->food);
    if (ate) {
        snake->alive = place_food(snake); /* a full board: nothing left to eat, game won */
    }
    snake->alive = snake->alive && snake->length < SNAKE_CELLS;
    return snake->alive;
}

int snake_interval_ms(const snake_t *snake)
{
    int interval = START_INTERVAL_MS - snake->score * SPEED_UP_MS;
    return interval < FASTEST_INTERVAL_MS ? FASTEST_INTERVAL_MS : interval;
}
