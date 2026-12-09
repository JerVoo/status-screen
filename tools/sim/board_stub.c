/* The board API without hardware, for the host simulator. */
#include "board.h"

void board_init(void) {}
bool board_lock(int timeout_ms) { (void)timeout_ms; return true; }
void board_unlock(void) {}
void board_set_brightness(uint8_t percent) { (void)percent; }
void board_read_battery(board_battery_t *out) { (void)out; }
void board_set_rotation(int quarter_turns) { (void)quarter_turns; }
bool board_read_accel(float *x, float *y, float *z) { (void)x; (void)y; (void)z; return false; }
