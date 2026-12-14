#pragma once
/* C API for the Waveshare ESP32-C6-Touch-AMOLED-2.16: power, display, touch and LVGL. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool present;
    bool charging;
    bool usb;
    int percent;
    int millivolt;
} board_battery_t;

void board_init(void);
bool board_lock(int timeout_ms);
void board_unlock(void);
void board_set_brightness(uint8_t percent);
void board_read_battery(board_battery_t *out);
/* Rotate the screen in quarter turns clockwise (0-3). Call with the lock held. */
void board_set_rotation(int quarter_turns);
/* Acceleration in milli-g. Returns false when the IMU is not available. */
bool board_read_accel(float *x, float *y, float *z);
/* The I2C master bus (i2c_master_bus_handle_t) shared by the PMIC, touch, IMU and the audio codec. */
void *board_i2c_bus(void);
/* The speaker amplifier: its enable line hangs on the PMIC's ALDO2 output. */
void board_set_speaker(bool on);

#ifdef __cplusplus
}
#endif
