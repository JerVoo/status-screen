/* Host tests of the Snake rules (firmware/main/snake.c): make -C tools/sim test */
#include <stdio.h>
#include <stdlib.h>

#include "snake.h"

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

static void test_runs_into_the_wall(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    int steps = 0;
    while (snake_step(&snake, 0)) {
        steps++;
        snake.food = (snake_cell_t){0, 0}; /* out of the way */
    }
    check(!snake.alive && steps == SNAKE_COLS - SNAKE_COLS / 2 - 1, "straight on into the right wall");
}

static void test_turning_back_is_ignored(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake_turn(&snake, -1, 0);
    check(snake_step(&snake, 0) && snake.dx == 1, "a swipe back onto itself does nothing");
}

static void test_eating_grows_and_speeds_up(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake_cell_t head = snake_at(&snake, 0);
    snake.food = (snake_cell_t){(uint8_t)(head.x + 1), head.y};
    int before = snake_interval_ms(&snake);
    check(snake_step(&snake, 0), "a bite is no crash");
    check(snake.length == SNAKE_START_LENGTH + 1 && snake.score == 1, "grows by one and scores");
    check(snake_interval_ms(&snake) < before, "faster after a bite");
    snake_cell_t food = snake.food;
    int free = 1;
    for (int i = 0; i < snake.length; i++) {
        snake_cell_t part = snake_at(&snake, i);
        free = free && !(part.x == food.x && part.y == food.y);
    }
    check(free, "new food on a free cell");
}

static void test_biting_itself(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    for (int i = 0; i < 4; i++) { /* grow to 8 so a tight turn bites */
        snake_cell_t head = snake_at(&snake, 0);
        snake.food = (snake_cell_t){(uint8_t)(head.x + snake.dx), (uint8_t)(head.y + snake.dy)};
        snake_step(&snake, 0);
    }
    snake.food = (snake_cell_t){0, 0};
    snake_turn(&snake, 0, 1);
    snake_step(&snake, 0);
    snake_turn(&snake, -1, 0);
    snake_step(&snake, 0);
    snake_turn(&snake, 0, -1);
    check(!snake_step(&snake, 0) && !snake.alive, "running into its own body ends the game");
}

static void test_following_its_tail_is_fine(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    static const int TURNS[][2] = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
    for (int i = 0; i < 4; i++) { /* a square of four: the head takes the cell the tail just left */
        snake_turn(&snake, TURNS[i][0], TURNS[i][1]);
        check(snake_step(&snake, 0), "chasing its own tail");
    }
}

static int steps_until_crash(snake_t *snake)
{
    int steps = 0;
    while (snake_step(snake, 0)) {
        steps++;
        snake->food = (snake_cell_t){0, 0};
    }
    return steps;
}

static void test_top_and_bottom_walls(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake_turn(&snake, 0, -1);
    check(steps_until_crash(&snake) == SNAKE_ROWS / 2, "up into the top wall");
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake_turn(&snake, 0, 1);
    check(steps_until_crash(&snake) == SNAKE_ROWS - SNAKE_ROWS / 2 - 1, "down into the bottom wall");
}

static void test_two_swipes_within_one_step(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake_turn(&snake, 0, -1);
    snake_turn(&snake, -1, 0); /* back the way it came: ignored, up stays */
    check(snake_step(&snake, 0) && snake.dy == -1 && snake.dx == 0, "a reversal swiped right after a turn is ignored");
}

static void test_ring_buffer_wraps(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    static const int TURNS[][2] = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
    int alive = 1;
    for (int i = 0; i < 3 * SNAKE_CELLS; i++) { /* round and round a square: past the end of the buffer */
        snake_turn(&snake, TURNS[i % 4][0], TURNS[i % 4][1]);
        alive = alive && snake_step(&snake, 0);
    }
    check(alive && snake.length == SNAKE_START_LENGTH, "keeps going after the ring buffer wrapped");
}

/* A snake along every row, all but the last cell: eating that one fills the board. */
static void test_full_board_ends_the_game(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    for (int i = 0; i < SNAKE_CELLS; i++) {
        int y = i / SNAKE_COLS;
        int x = y % 2 == 0 ? i % SNAKE_COLS : SNAKE_COLS - 1 - i % SNAKE_COLS;
        snake.body[i] = (snake_cell_t){(uint8_t)x, (uint8_t)y};
    }
    snake.food = snake.body[SNAKE_CELLS - 1];
    snake.head = SNAKE_CELLS - 2;
    snake.length = SNAKE_CELLS - 1;
    snake.dx = snake.next_dx = -1;
    snake.dy = snake.next_dy = 0;
    check(!snake_step(&snake, 0) && snake.length == SNAKE_CELLS && snake.score == 1, "a full board ends the game");
}

static snake_cell_t ahead(const snake_t *snake)
{
    snake_cell_t head = snake_at(snake, 0);
    return (snake_cell_t){(uint8_t)(head.x + snake->dx), (uint8_t)(head.y + snake->dy)};
}

static void test_bonus_scores_three_and_grows_three(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake.bonus = ahead(&snake);
    snake.bonus_on = true;
    snake.bonus_until = 1000;
    check(snake_step(&snake, 0) && snake.score == SNAKE_BONUS_POINTS && !snake.bonus_on, "a bonus scores three");
    snake_turn(&snake, 0, 1);
    snake_step(&snake, 0);
    snake_step(&snake, 0);
    check(snake.length == SNAKE_START_LENGTH + SNAKE_BONUS_POINTS, "and grows three over the next steps");
    snake_step(&snake, 0);
    check(snake.length == SNAKE_START_LENGTH + SNAKE_BONUS_POINTS, "then stops growing");
}

static void test_bonus_goes_after_its_time(void)
{
    snake_t snake;
    snake_reset(&snake, 1);
    snake.food = (snake_cell_t){0, 0};
    snake.bonus = (snake_cell_t){0, 1};
    snake.bonus_on = true;
    snake.bonus_until = 500;
    snake_step(&snake, 499);
    check(snake.bonus_on, "a bonus stays its time");
    snake_step(&snake, 500);
    check(!snake.bonus_on, "and is gone after it");
}

static void test_bonus_comes_now_and_then_never_on_the_food(void)
{
    snake_t snake;
    snake_reset(&snake, 7);
    int bonuses = 0;
    int overlaps = 0;
    for (int i = 0; i < 500; i++) {
        snake_reset(&snake, (uint32_t)(i + 1) * 2654435761u);
        snake.food = ahead(&snake);
        snake_step(&snake, 0);
        bonuses += snake.bonus_on;
        overlaps += snake.bonus_on && snake.bonus.x == snake.food.x && snake.bonus.y == snake.food.y;
    }
    check(bonuses > 500 / SNAKE_BONUS_CHANCE / 2 && bonuses < 500 * 2 / SNAKE_BONUS_CHANCE, "about one in five bites");
    check(overlaps == 0, "a bonus never on the food");
}

int main(void)
{
    test_bonus_scores_three_and_grows_three();
    test_bonus_goes_after_its_time();
    test_bonus_comes_now_and_then_never_on_the_food();
    test_top_and_bottom_walls();
    test_two_swipes_within_one_step();
    test_ring_buffer_wraps();
    test_full_board_ends_the_game();
    test_runs_into_the_wall();
    test_turning_back_is_ignored();
    test_eating_grows_and_speeds_up();
    test_biting_itself();
    test_following_its_tail_is_fine();
    printf(failures ? "%d failed\n" : "OK\n", failures);
    return failures ? 1 : 0;
}
