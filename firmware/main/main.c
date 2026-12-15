#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <driver/gpio.h>
#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_pm.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>

#include "audio.h"
#include "ble_link.h"
#include "board.h"
#include "frame.h"
#include "lvgl.h"
#include "ota.h"
#include "ui.h"

#define LOOP_MS 200 /* frames and update work wake the loop at once; this is for sensors and the link */
#define BATTERY_EVERY_MS 2000 /* quick enough to notice the charger being unplugged */
#define BATTERY_REPORT_EVERY_MS 300000
#define ORIENTATION_EVERY_MS 200
#define CPU_MAX_MHZ 160
#define CPU_IDLE_MHZ 80
#define ORIENTATION_STABLE_READS 4
#define ORIENTATION_MIN_MG 550
#define BUTTON_POLL_MS 20
#define BUTTON_STABLE_POLLS 2 /* low for this many polls in a row: a press, not a bounce */

/* Which screen rotation (quarter turns) belongs to gravity along each IMU axis. */
#define TURNS_Y_POSITIVE 0
#define TURNS_X_POSITIVE 1
#define TURNS_Y_NEGATIVE 2
#define TURNS_X_NEGATIVE 3

static const char *TAG = "bliep";

static SemaphoreHandle_t s_frame_lock;
static char s_pending[FRAME_MAX + 1];
static volatile bool s_has_pending;
static TaskHandle_t s_main;

/* Volume buttons: KEY (GPIO18) louder, BOOT (GPIO9, a strapping pin only at reset) softer. Low when pressed. */
typedef struct {
    gpio_num_t pin;
    int step;
    int low_polls;
    bool armed; /* seen released: a button that is low at start-up (held, or low while booting) is no press */
} button_t;

static button_t s_buttons[] = {{GPIO_NUM_18, +1, 0, false}, {GPIO_NUM_9, -1, 0, false}};
static int s_volume_steps; /* pressed since the main loop last looked; atomic between the timer and the loop */

/* Runs in the NimBLE host task: only copy and wake the main loop, parsing happens there. */
static void on_frame(const char *json, size_t len)
{
    if (len > FRAME_MAX) {
        return;
    }
    xSemaphoreTake(s_frame_lock, portMAX_DELAY);
    memcpy(s_pending, json, len + 1);
    s_has_pending = true;
    xSemaphoreGive(s_frame_lock);
    xTaskNotifyGive(s_main);
}

static void send(const char *json)
{
    if (!ble_link_send(json)) {
        ESP_LOGD(TAG, "not sent: %s", json);
    }
}

#define SNAKE_NAMESPACE "bliep"
#define SNAKE_KEY "snake_hi"

static int load_snake_high(void)
{
    nvs_handle_t nvs;
    int32_t high = 0;
    if (nvs_open(SNAKE_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return 0; /* never played: no namespace yet */
    }
    nvs_get_i32(nvs, SNAKE_KEY, &high);
    nvs_close(nvs);
    return (int)high;
}

static void save_snake_high(int score)
{
    nvs_handle_t nvs;
    if (nvs_open(SNAKE_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        ESP_LOGW(TAG, "snake high score not saved");
        return;
    }
    if (nvs_set_i32(nvs, SNAKE_KEY, score) == ESP_OK) {
        nvs_commit(nvs);
    }
    nvs_close(nvs);
}

/* An NVS erase also drops the Bluetooth bond; pairing again then needs the long press, as always. */
static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

/* Parsed under the lock, straight from s_pending: a few ms, and no second 4 KB copy of the JSON. */
static void apply_pending_frame(void)
{
    static frame_t frame;
    xSemaphoreTake(s_frame_lock, portMAX_DELAY);
    bool parsed = frame_parse(s_pending, &frame);
    s_has_pending = false;
    xSemaphoreGive(s_frame_lock);
    if (!parsed) {
        ESP_LOGW(TAG, "invalid frame");
        return;
    }
    if (board_lock(-1)) {
        ui_apply_frame(&frame);
        board_unlock();
    }
}

static void report_battery(const board_battery_t *battery)
{
    char json[96];
    snprintf(json, sizeof(json), "{\"t\":\"bat\",\"present\":%s,\"pct\":%d,\"chg\":%s,\"usb\":%s}",
             battery->present ? "true" : "false", battery->percent, battery->charging ? "true" : "false",
             battery->usb ? "true" : "false");
    send(json);
}

static bool battery_changed(const board_battery_t *a, const board_battery_t *b)
{
    return a->present != b->present || a->charging != b->charging || a->usb != b->usb || a->percent != b->percent;
}

/* Set on connect, sent with the first frame: a frame proves the bridge listens to notifications. */
static bool s_hello_due;

static void update_link(ui_link_t *link)
{
    bool connected = ble_link_connected();
    bool bonded = ble_link_bonded();
    int pairing = ble_link_pairing_seconds_left();
    if (connected == link->connected && bonded == link->bonded && pairing == link->pairing_seconds_left) {
        return;
    }
    s_hello_due = connected && (s_hello_due || !link->connected);
    if (connected && link->connected && (pairing > 0) != (link->pairing_seconds_left > 0)) {
        send(pairing > 0 ? "{\"t\":\"pairing\",\"open\":true}" : "{\"t\":\"pairing\",\"open\":false}");
    }
    link->connected = connected;
    link->bonded = bonded;
    link->ever_connected = link->ever_connected || connected;
    link->pairing_seconds_left = pairing;
    if (board_lock(-1)) {
        ui_set_link(link);
        board_unlock();
    }
}

/* The version is the image's own (git describe at build time), so the bridge can compare it with a .bin. */
static void send_hello(const board_battery_t *battery)
{
    char json[128];
    snprintf(json, sizeof(json), "{\"t\":\"hello\",\"fw\":\"%s\",\"part\":\"%s\",\"pairing\":%s}",
             esp_app_get_description()->version, ota_running_label(),
             ble_link_pairing_seconds_left() > 0 ? "true" : "false");
    send(json);
    report_battery(battery);
    s_hello_due = false;
    ota_confirm_running(); /* the bridge answered: a freshly installed image is good */
}

static void on_update_status(ota_phase_t phase, int pct)
{
    static const ui_update_t STATES[] = {
        [OTA_STARTED] = UI_UPDATE_RUNNING, [OTA_PROGRESS] = UI_UPDATE_RUNNING,
        [OTA_DONE] = UI_UPDATE_DONE,       [OTA_FAILED] = UI_UPDATE_FAILED,
    };
    ble_link_set_fast(phase == OTA_STARTED || phase == OTA_PROGRESS);
    if (board_lock(-1)) {
        ui_set_update(STATES[phase], pct);
        board_unlock();
    }
}

static void read_battery(board_battery_t *battery, bool *changed)
{
    board_battery_t fresh;
    board_read_battery(&fresh);
    *changed = battery_changed(&fresh, battery);
    *battery = fresh;
    if (*changed && board_lock(-1)) {
        ui_set_battery(battery);
        board_unlock();
    }
}

/* Returns the quarter turns for the current pose, or -1 when lying flat or unclear. */
static int read_orientation(void)
{
    float x = 0;
    float y = 0;
    float z = 0;
    if (!board_read_accel(&x, &y, &z)) {
        return -1;
    }
    float ax = x < 0 ? -x : x;
    float ay = y < 0 ? -y : y;
    if (ax < ORIENTATION_MIN_MG && ay < ORIENTATION_MIN_MG) {
        return -1;
    }
    if (ax > ay) {
        return x > 0 ? TURNS_X_POSITIVE : TURNS_X_NEGATIVE;
    }
    return y > 0 ? TURNS_Y_POSITIVE : TURNS_Y_NEGATIVE;
}

static void update_orientation(int *current, int *candidate, int *stable)
{
    int turns = read_orientation();
    if (turns < 0 || turns == *current) {
        *stable = 0;
        return;
    }
    *stable = (turns == *candidate) ? *stable + 1 : 1;
    *candidate = turns;
    if (*stable < ORIENTATION_STABLE_READS) {
        return;
    }
    *current = turns;
    *stable = 0;
    ESP_LOGI(TAG, "rotation: %d quarter turns", turns);
    if (board_lock(-1)) {
        board_set_rotation(turns);
        board_unlock();
    }
}

/* Runs in the esp_timer task: counts presses and wakes the main loop, which changes the volume. */
static void poll_buttons(void *arg)
{
    (void)arg;
    bool pressed = false;
    for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); i++) {
        button_t *button = &s_buttons[i];
        if (gpio_get_level(button->pin) != 0) {
            button->low_polls = 0;
            button->armed = true;
            continue;
        }
        if (button->armed && ++button->low_polls == BUTTON_STABLE_POLLS) { /* held longer: still one step */
            __atomic_fetch_add(&s_volume_steps, button->step, __ATOMIC_RELAXED);
            pressed = true;
        }
    }
    if (pressed) {
        xTaskNotifyGive(s_main);
    }
}

static void init_buttons(void)
{
    gpio_config_t io = {.mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); i++) {
        io.pin_bit_mask |= 1ULL << s_buttons[i].pin;
    }
    ESP_ERROR_CHECK(gpio_config(&io));
    const esp_timer_create_args_t timer = {.callback = poll_buttons, .name = "buttons"};
    esp_timer_handle_t handle;
    ESP_ERROR_CHECK(esp_timer_create(&timer, &handle));
    ESP_ERROR_CHECK(esp_timer_start_periodic(handle, BUTTON_POLL_MS * 1000));
}

static void handle_buttons(void)
{
    int steps = __atomic_exchange_n(&s_volume_steps, 0, __ATOMIC_RELAXED);
    if (steps == 0) {
        return;
    }
    int level = audio_step_volume(steps);
    if (board_lock(-1)) {
        ui_volume_changed(level);
        board_unlock();
    }
}

/* Full speed while a task runs, a lower clock while all wait: the drivers hold the clock up when they need it. */
static void init_power(void)
{
    esp_pm_config_t pm = {.max_freq_mhz = CPU_MAX_MHZ, .min_freq_mhz = CPU_IDLE_MHZ, .light_sleep_enable = false};
    esp_err_t err = esp_pm_configure(&pm);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "power management off: %s", esp_err_to_name(err));
    }
}

void app_main(void)
{
    srand(esp_random());
    s_main = xTaskGetCurrentTaskHandle();
    init_power();
    init_nvs();
    s_frame_lock = xSemaphoreCreateMutex();
    board_init();
    audio_init();
    init_buttons();

    ui_callbacks_t callbacks = {.send = send,
                                .start_pairing = ble_link_start_pairing,
                                .load_snake_high = load_snake_high,
                                .save_snake_high = save_snake_high,
                                .play_sound = audio_play};
    ui_link_t link = {0};
    board_battery_t battery = {0};
    if (board_lock(-1)) {
        ui_init(&callbacks);
        lv_mem_monitor_t mem;
        lv_mem_monitor(&mem);
        ESP_LOGI(TAG, "LVGL memory: %u of %u bytes used, largest free block %u", (unsigned)(mem.total_size - mem.free_size),
                 (unsigned)mem.total_size, (unsigned)mem.free_biggest_size);
        board_unlock();
    }
    ota_callbacks_t ota = {.notify = send, .status = on_update_status};
    ota_init(&ota);
    ble_link_callbacks_t ble = {.on_frame = on_frame, .on_update = ota_on_write, .on_disconnect = ota_on_disconnect};
    ble_link_init(&ble);
    strlcpy(link.name, ble_link_name(), sizeof(link.name));
    for (char *c = link.name; *c != '\0'; c++) {
        *c = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;
    }
    link.pairing_seconds_left = -1;
    ESP_LOGI(TAG, "Bliep %s as %s, free heap %u bytes", esp_app_get_description()->version, ble_link_name(),
             (unsigned)esp_get_free_heap_size());

    TickType_t last_battery = 0;
    TickType_t last_report = 0;
    TickType_t last_orientation = 0;
    int rotation = 0;
    int rotation_candidate = -1;
    int rotation_stable = 0;
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL)); /* a hanging main loop resets the board */
    for (;;) {
        esp_task_wdt_reset();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LOOP_MS));
        /* During a firmware update only the update runs: no sensors, battery reads or frames. */
        ota_run();
        ota_check_unconfirmed();
        if (ota_active()) {
            continue;
        }
        handle_buttons();
        TickType_t now = xTaskGetTickCount();
        if (now - last_orientation >= pdMS_TO_TICKS(ORIENTATION_EVERY_MS)) {
            update_orientation(&rotation, &rotation_candidate, &rotation_stable);
            last_orientation = now;
        }
        if (last_battery == 0 || now - last_battery >= pdMS_TO_TICKS(BATTERY_EVERY_MS)) {
            bool changed = false;
            read_battery(&battery, &changed);
            last_battery = now;
            if (changed || now - last_report >= pdMS_TO_TICKS(BATTERY_REPORT_EVERY_MS)) {
                report_battery(&battery);
                last_report = now;
            }
        }
        update_link(&link);
        if (s_has_pending) {
            apply_pending_frame();
            if (s_hello_due) {
                send_hello(&battery);
            }
        }
    }
}
