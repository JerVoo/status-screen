#include "board.h"

#include <esp_err.h>
#include <esp_log.h>

#include "display_bsp.h"
#include "i2c_bsp.h"
#include "lvgl_port.h"
#include "power_bsp.h"
#include "qmi8658.h"
#include "user_config.h"

static constexpr uint8_t PMIC_ADDRESS = 0x34;
static const char *TAG = "board";

static I2cMasterBus *i2c_bus = nullptr;
static DisplayPort *display = nullptr;
static qmi8658_dev_t imu = {};
static bool imu_ready = false;

static void init_imu(void)
{
    if (qmi8658_init(&imu, i2c_bus->Get_I2cBusHandle(), QMI8658_ADDRESS_HIGH) != ESP_OK) {
        ESP_LOGW(TAG, "IMU not found, screen rotation stays fixed");
        return;
    }
    qmi8658_set_accel_range(&imu, QMI8658_ACCEL_RANGE_2G);
    qmi8658_set_accel_unit_mps2(&imu, false);
    imu_ready = true;
}

extern "C" void board_init(void)
{
    i2c_bus = new I2cMasterBus(BSP_I2C_SCL, BSP_I2C_SDA, BSP_I2C_NUM);
    Custom_PmicPortInit(i2c_bus, PMIC_ADDRESS);
    display = new DisplayPort(*i2c_bus, BSP_LCD_H_RES, BSP_LCD_V_RES, BSP_LCD_PCLK, BSP_LCD_DATA0, BSP_LCD_DATA1,
                              BSP_LCD_DATA2, BSP_LCD_DATA3, BSP_LCD_CS, BSP_LCD_TOUCH_INT, BSP_LCD_TOUCH_RST);
    display->DisplayPort_TouchInit();
    lvgl_port_init(display->Get_PanelHandle(), display->Get_IoHandle(), display->Get_TouchHandle(), BSP_LCD_H_RES,
                   BSP_LCD_V_RES);
    init_imu();
}

extern "C" bool board_lock(int timeout_ms)
{
    return lvgl_port_lock(timeout_ms);
}

extern "C" void board_unlock(void)
{
    lvgl_port_unlock();
}

extern "C" void board_set_brightness(uint8_t percent)
{
    static int current = -1;
    if (display != nullptr && percent != current) { /* a pulse repeats levels: skip the panel command then */
        current = percent;
        display->Set_Backlight(percent);
    }
}

extern "C" void board_read_battery(board_battery_t *out)
{
    Axp2101_ReadBattery(&out->present, &out->charging, &out->usb, &out->percent, &out->millivolt);
}

extern "C" void board_set_rotation(int quarter_turns)
{
    static const lv_display_rotation_t ROTATIONS[] = {
        LV_DISPLAY_ROTATION_0, LV_DISPLAY_ROTATION_90, LV_DISPLAY_ROTATION_180, LV_DISPLAY_ROTATION_270,
    };
    lvgl_port_set_rotation(ROTATIONS[quarter_turns & 3]);
}

extern "C" void *board_i2c_bus(void)
{
    return i2c_bus->Get_I2cBusHandle();
}

extern "C" void board_set_speaker(bool on)
{
    Axp2101_SetAldo2(on);
}

extern "C" bool board_read_accel(float *x, float *y, float *z)
{
    if (!imu_ready) {
        return false;
    }
    return qmi8658_read_accel(&imu, x, y, z) == ESP_OK;
}
