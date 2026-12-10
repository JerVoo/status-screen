#include "lvgl_port.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

static constexpr int STRIP_LINES = 40;
static constexpr int TASK_STACK = 12 * 1024;
static constexpr int TASK_PRIORITY = 5;
static constexpr uint32_t MIN_DELAY_MS = 2;
static constexpr uint32_t MAX_DELAY_MS = 30;

static const char *TAG = "lvgl_port";

static SemaphoreHandle_t s_mutex;
static lv_display_t *s_display;
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_touch;
static uint8_t *s_rotate_buf;

static uint32_t tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool flush_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *data, void *ctx)
{
    lv_display_flush_ready((lv_display_t *)ctx);
    return false;
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels)
{
    lv_display_rotation_t rotation = lv_display_get_rotation(disp);
    lv_area_t target = *area;
    uint8_t *out = pixels;
    if (rotation != LV_DISPLAY_ROTATION_0) {
        int32_t w = lv_area_get_width(area);
        int32_t h = lv_area_get_height(area);
        bool quarter = rotation == LV_DISPLAY_ROTATION_90 || rotation == LV_DISPLAY_ROTATION_270;
        lv_draw_rotate(pixels, s_rotate_buf, w, h, w * 2, (quarter ? h : w) * 2, rotation, LV_COLOR_FORMAT_RGB565);
        lv_display_rotate_area(disp, &target);
        out = s_rotate_buf;
    }
    lv_draw_rgb565_swap(out, lv_area_get_size(&target));
    if (esp_lcd_panel_draw_bitmap(s_panel, target.x1, target.y1, target.x2 + 1, target.y2 + 1, out) != ESP_OK) {
        lv_display_flush_ready(disp);
    }
}

/* The panel needs areas that start on an even pixel and have an even size. */
static void round_area(lv_event_t *event)
{
    lv_area_t *area = (lv_area_t *)lv_event_get_param(event);
    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    esp_lcd_touch_point_data_t point = {};
    uint8_t count = 0;
    esp_lcd_touch_read_data(s_touch);
    esp_lcd_touch_get_data(s_touch, &point, &count, 1);
    if (count == 0) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    data->point.x = point.x;
    data->point.y = point.y;
    data->state = LV_INDEV_STATE_PRESSED;
}

static void lvgl_task(void *arg)
{
    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr)); /* rendering that hangs resets the board */
    for (;;) {
        esp_task_wdt_reset();
        uint32_t wait = MAX_DELAY_MS;
        if (lvgl_port_lock(-1)) {
            wait = lv_timer_handler();
            lvgl_port_unlock();
        }
        wait = wait < MIN_DELAY_MS ? MIN_DELAY_MS : (wait > MAX_DELAY_MS ? MAX_DELAY_MS : wait);
        vTaskDelay(pdMS_TO_TICKS(wait));
    }
}

void lvgl_port_init(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io, esp_lcd_touch_handle_t touch,
                    int width, int height)
{
    s_panel = panel;
    s_touch = touch;
    s_mutex = xSemaphoreCreateRecursiveMutex();
    lv_init();
    lv_tick_set_cb(tick_ms);

    size_t strip_bytes = (size_t)width * STRIP_LINES * 2;
    uint8_t *buf1 = (uint8_t *)heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    uint8_t *buf2 = (uint8_t *)heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_rotate_buf = (uint8_t *)heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (buf1 == nullptr || buf2 == nullptr || s_rotate_buf == nullptr) {
        ESP_LOGE(TAG, "no memory for draw buffers");
        abort();
    }

    s_display = lv_display_create(width, height);
    lv_display_set_color_format(s_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(s_display, buf1, buf2, strip_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_display, flush);
    lv_display_add_event_cb(s_display, round_area, LV_EVENT_INVALIDATE_AREA, nullptr);

    esp_lcd_panel_io_callbacks_t callbacks = {};
    callbacks.on_color_trans_done = flush_done;
    esp_lcd_panel_io_register_event_callbacks(io, &callbacks, s_display);

    if (touch != nullptr) {
        lv_indev_t *indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, touch_read);
        lv_indev_set_display(indev, s_display);
    }
    xTaskCreate(lvgl_task, "lvgl", TASK_STACK, nullptr, TASK_PRIORITY, nullptr);
}

bool lvgl_port_lock(int timeout_ms)
{
    TickType_t ticks = timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_mutex, ticks) == pdTRUE;
}

void lvgl_port_unlock(void)
{
    xSemaphoreGiveRecursive(s_mutex);
}

void lvgl_port_set_rotation(lv_display_rotation_t rotation)
{
    if (lv_display_get_rotation(s_display) == rotation) {
        return;
    }
    lv_display_set_rotation(s_display, rotation);
    lv_obj_invalidate(lv_screen_active());
}
