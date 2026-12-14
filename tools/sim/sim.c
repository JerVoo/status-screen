/*
 * Host preview of the board UI (firmware/main/ui.c with LVGL in software): renders frames to PPM images.
 *
 *   sim <link> <input> <output.ppm> <wait_ms> [<input> <output.ppm> <wait_ms> ...]
 *
 * link:  c = connected, n = searching, l = connection lost, p = pairing
 * input: a frame as JSON (bridge/bliep/demo.py), update:<state>:<pct> for the update screen
 *        (state 0 running, 1 done, 2 failed), taps:<x>:<y>:<count> to tap the touch screen, or
 *        battery:<pct>:<charging 0/1> for the battery, or volume:<level> for a volume button press
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frame.h"
#include "lvgl.h"
#include "ui.h"

#define SIZE 480

static uint32_t s_ms = 1000;
static uint32_t s_pixels[SIZE * SIZE];

static uint32_t tick(void)
{
    return s_ms;
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_display_flush_ready(display);
}

static void send(const char *json)
{
    (void)json;
}

static bool s_pressed;
static lv_point_t s_point;

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point = s_point;
    data->state = s_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void run(uint32_t ms);

static void taps(const char *spec)
{
    int x = 0, y = 0, count = 0;
    sscanf(spec, "taps:%d:%d:%d", &x, &y, &count);
    s_point = (lv_point_t){x, y};
    for (int i = 0; i < count; i++) {
        s_pressed = true;
        run(60);
        s_pressed = false;
        run(120);
    }
}

static void run(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 10) {
        s_ms += 10;
        lv_timer_handler();
    }
}

static void save(const char *path)
{
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        perror(path);
        exit(1);
    }
    fprintf(file, "P6\n%d %d\n255\n", SIZE, SIZE);
    for (int i = 0; i < SIZE * SIZE; i++) {
        uint32_t c = s_pixels[i];
        unsigned char rgb[3] = {(c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF};
        fwrite(rgb, 1, 3, file);
    }
    fclose(file);
}

static void show(const char *input)
{
    static char json[8192];
    static frame_t frame;
    if (strncmp(input, "battery:", 8) == 0) {
        int pct = 0, charging = 0;
        sscanf(input, "battery:%d:%d", &pct, &charging);
        board_battery_t battery = {.present = true, .percent = pct, .charging = charging != 0, .usb = charging != 0};
        ui_set_battery(&battery);
        return;
    }
    if (strncmp(input, "volume:", 7) == 0) {
        ui_volume_changed(atoi(input + 7));
        return;
    }
    if (strncmp(input, "taps:", 5) == 0) {
        taps(input);
        return;
    }
    if (strncmp(input, "update:", 7) == 0) {
        ui_set_update((ui_update_t)(input[7] - '0'), atoi(input + 9));
        return;
    }
    FILE *file = fopen(input, "rb");
    if (file == NULL) {
        perror(input);
        exit(1);
    }
    size_t len = fread(json, 1, sizeof(json) - 1, file);
    json[len] = '\0';
    fclose(file);
    if (frame_parse(json, &frame)) {
        ui_apply_frame(&frame);
    }
}

int main(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "usage: %s <c|n|l|p> <input> <output.ppm> <wait_ms> ...\n", argv[0]);
        return 2;
    }
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *display = lv_display_create(SIZE, SIZE);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display, s_pixels, NULL, sizeof(s_pixels), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, read_touch);
    ui_callbacks_t callbacks = {.send = send};
    ui_init(&callbacks);

    char mode = argv[1][0];
    ui_link_t link = {.connected = mode == 'c', .ever_connected = mode == 'c' || mode == 'l',
                      .pairing_seconds_left = mode == 'p' ? 95 : 0};
    strcpy(link.name, "BLIEP-4646");
    board_battery_t battery = {.present = true, .percent = 78};
    ui_set_battery(&battery);
    ui_set_link(&link);
    if (mode == 'l') { /* connected first, then lost long enough for the connection screen */
        link.connected = false;
        ui_set_link(&link);
        run(20000);
    }
    for (int i = 2; i + 2 < argc + 1 && i + 1 < argc; i += 3) {
        show(argv[i]);
        run(i + 2 < argc ? (uint32_t)atoi(argv[i + 2]) : 500);
        save(argv[i + 1]);
    }
    return 0;
}
