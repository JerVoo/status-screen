#pragma once
/* Minimal LVGL 9 port: partial rendering into two strips, software rotation in the flush. */

#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_touch.h>

#include "lvgl.h"

void lvgl_port_init(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io, esp_lcd_touch_handle_t touch,
                    int width, int height);
bool lvgl_port_lock(int timeout_ms);
void lvgl_port_unlock(void);
void lvgl_port_set_rotation(lv_display_rotation_t rotation);
