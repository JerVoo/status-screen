#include "ota.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

/*
 * Protocol on the update characteristic (write without response, little endian):
 *   BEGIN [0x01, size u32]                      -> {"t":"ota","st":"ready","to":"ota_1"} or {"t":"ota","st":"error","why":"..."}
 *   DATA  [0x02, block u16, offset u16, bytes]  -> {"t":"ota","st":"ack","b":block} once a 4 KB block is written
 *   END   [0x03]                                -> {"t":"ota","st":"done"}, then the board restarts
 *   ABORT [0x04]
 * The bridge sends the next block only after its ack, so one block buffer is enough. A block that is not
 * acknowledged in time is sent again from offset 0.
 */

#define BLOCK_SIZE 4096
#define OP_BEGIN 0x01
#define OP_DATA 0x02
#define OP_END 0x03
#define OP_ABORT 0x04
#define BEGIN_LEN 5
#define DATA_HEADER 5
#define QUEUE_LENGTH 4
#define RESTART_DELAY_MS 1500
#define CONFIRM_WITHIN_US (5LL * 60 * 1000 * 1000)
#define IDLE_TIMEOUT_US (30LL * 1000 * 1000) /* an update that hears nothing this long is given up */

typedef enum {
    WORK_BEGIN,
    WORK_REACK, /* the previous block came again: its ack got lost */
    WORK_END,
    WORK_ABORT,
} work_t;

static const char *TAG = "ota";
static ota_callbacks_t s_cb;
static QueueHandle_t s_work;
static TaskHandle_t s_main; /* woken for every piece of work */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* Shared with the NimBLE host task: only touched inside s_mux. */
static uint8_t *s_block; /* allocated only while an update runs */
static bool s_block_busy; /* a full block waits for the main loop */
static uint16_t s_block_no;
static uint16_t s_block_len;
static uint16_t s_block_want;
static uint32_t s_begin_size;

/* Main loop only. */
static volatile bool s_active;
static uint32_t s_size;
static uint32_t s_written;
static esp_ota_handle_t s_handle;
static const esp_partition_t *s_target;
static bool s_confirm_pending;
static int64_t s_last_work;

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t block_length(uint16_t block)
{
    uint32_t start = (uint32_t)block * BLOCK_SIZE;
    if (start >= s_size) {
        return 0;
    }
    uint32_t left = s_size - start;
    return (uint16_t)(left < BLOCK_SIZE ? left : BLOCK_SIZE);
}

static void queue_work(work_t work)
{
    if (xQueueSend(s_work, &work, 0) != pdTRUE) {
        ESP_LOGW(TAG, "work queue full, dropped %d", work);
    }
    xTaskNotifyGive(s_main);
}

static void notify(const char *json)
{
    if (s_cb.notify != NULL) {
        s_cb.notify(json);
    }
}

static void status(ota_phase_t phase, int pct)
{
    if (s_cb.status != NULL) {
        s_cb.status(phase, pct);
    }
}

/* --- NimBLE host task ---------------------------------------------------------------- */

static void on_data(const uint8_t *data, size_t len)
{
    uint16_t block = le16(data + 1);
    uint16_t offset = le16(data + 3);
    size_t count = len - DATA_HEADER;
    bool full = false;
    taskENTER_CRITICAL(&s_mux);
    bool accepting = s_block != NULL && !s_block_busy;
    bool repeat = accepting && offset == 0 && s_block_no > 0 && block == s_block_no - 1;
    if (offset == 0 && accepting && block == s_block_no) {
        s_block_len = 0; /* (re)start of the block */
    }
    bool fits = accepting && block == s_block_no && offset == s_block_len && offset + count <= s_block_want;
    if (fits) {
        memcpy(s_block + offset, data + DATA_HEADER, count);
        s_block_len += count;
    }
    if (fits && s_block_len == s_block_want) {
        s_block_busy = true; /* flagged, not queued: a full block can never get lost in a full queue */
        full = true;
    }
    taskEXIT_CRITICAL(&s_mux);
    if (full) {
        xTaskNotifyGive(s_main);
    }
    if (repeat) {
        queue_work(WORK_REACK);
    }
}

void ota_on_write(const uint8_t *data, size_t len)
{
    if (len == 0) {
        return;
    }
    if (data[0] == OP_BEGIN && len >= BEGIN_LEN) {
        taskENTER_CRITICAL(&s_mux);
        s_begin_size = le32(data + 1);
        taskEXIT_CRITICAL(&s_mux);
        queue_work(WORK_BEGIN);
    }
    if (data[0] == OP_DATA && len > DATA_HEADER) {
        on_data(data, len);
    }
    if (data[0] == OP_END) {
        queue_work(WORK_END);
    }
    if (data[0] == OP_ABORT) {
        queue_work(WORK_ABORT);
    }
}

void ota_on_disconnect(void)
{
    queue_work(WORK_ABORT); /* also when a BEGIN is still queued; a no-op without an update */
}

/* --- main loop ----------------------------------------------------------------------- */

static void release(void)
{
    taskENTER_CRITICAL(&s_mux);
    uint8_t *block = s_block;
    s_block = NULL;
    s_block_busy = false;
    taskEXIT_CRITICAL(&s_mux);
    free(block);
    s_active = false;
}

static void reply_error(const char *why)
{
    char json[96];
    snprintf(json, sizeof(json), "{\"t\":\"ota\",\"st\":\"error\",\"why\":\"%s\"}", why);
    notify(json);
    ESP_LOGW(TAG, "update failed: %s", why);
}

static void fail(const char *why)
{
    if (s_handle != 0) {
        esp_ota_abort(s_handle);
        s_handle = 0;
    }
    release();
    reply_error(why);
    status(OTA_FAILED, 0);
}

/* An error before the update runs; the update screen only needs closing when an earlier attempt showed it. */
static void begin_failed(const char *why, bool was_active)
{
    reply_error(why);
    if (was_active) {
        status(OTA_FAILED, 0);
    }
}

static void begin(void)
{
    bool was_active = s_active;
    if (was_active) { /* the bridge starts over: drop the earlier attempt without an error */
        esp_ota_abort(s_handle);
        s_handle = 0;
        release();
    }
    taskENTER_CRITICAL(&s_mux);
    uint32_t size = s_begin_size;
    taskEXIT_CRITICAL(&s_mux);
    s_target = esp_ota_get_next_update_partition(NULL);
    if (s_target == NULL || size == 0 || size > s_target->size) {
        begin_failed(s_target == NULL ? "geen OTA-partitie" : "ongeldige grootte", was_active);
        return;
    }
    uint8_t *block = malloc(BLOCK_SIZE);
    if (block == NULL) {
        begin_failed("geen geheugen", was_active);
        return;
    }
    esp_err_t err = esp_ota_begin(s_target, OTA_WITH_SEQUENTIAL_WRITES, &s_handle);
    if (err != ESP_OK) {
        free(block);
        s_handle = 0;
        begin_failed(esp_err_to_name(err), was_active);
        return;
    }
    s_size = size;
    s_written = 0;
    taskENTER_CRITICAL(&s_mux);
    s_block_no = 0;
    s_block_len = 0;
    s_block_want = block_length(0);
    s_block_busy = false;
    s_block = block;
    taskEXIT_CRITICAL(&s_mux);
    s_active = true;
    status(OTA_STARTED, 0);
    char json[64];
    snprintf(json, sizeof(json), "{\"t\":\"ota\",\"st\":\"ready\",\"to\":\"%s\"}", s_target->label);
    notify(json);
    ESP_LOGI(TAG, "update started: %u bytes to %s", (unsigned)size, s_target->label);
}

static void ack(uint16_t block)
{
    char json[48];
    snprintf(json, sizeof(json), "{\"t\":\"ota\",\"st\":\"ack\",\"b\":%u}", block);
    notify(json);
}

static bool block_ready(void)
{
    taskENTER_CRITICAL(&s_mux);
    bool ready = s_block != NULL && s_block_busy;
    taskEXIT_CRITICAL(&s_mux);
    return ready;
}

/* The first block holds the app description: only a Bliep image is written, not any ESP32-C6 firmware. */
static bool is_bliep_image(void)
{
    size_t offset = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
    if (s_block_want < offset + sizeof(esp_app_desc_t)) {
        return false;
    }
    const esp_app_desc_t *desc = (const esp_app_desc_t *)(s_block + offset);
    return desc->magic_word == ESP_APP_DESC_MAGIC_WORD &&
           strncmp(desc->project_name, esp_app_get_description()->project_name, sizeof(desc->project_name)) == 0;
}

static void write_block(void)
{
    if (!s_active || !block_ready()) {
        return; /* also a stale signal from an update that was started over */
    }
    if (s_block_no == 0 && !is_bliep_image()) {
        fail("geen Bliep-firmware");
        return;
    }
    /* The host task leaves the buffer alone while s_block_busy is set. */
    esp_err_t err = esp_ota_write(s_handle, s_block, s_block_want);
    if (err != ESP_OK) {
        fail(esp_err_to_name(err));
        return;
    }
    s_written += s_block_want;
    taskENTER_CRITICAL(&s_mux);
    uint16_t done = s_block_no;
    s_block_no++;
    s_block_len = 0;
    s_block_want = block_length(s_block_no);
    s_block_busy = false;
    taskEXIT_CRITICAL(&s_mux);
    ack(done);
    status(OTA_PROGRESS, (int)((uint64_t)s_written * 100 / s_size));
}

static void finish(void)
{
    if (!s_active) {
        reply_error("geen update bezig");
        return;
    }
    if (s_written != s_size) {
        fail("onvolledig");
        return;
    }
    /* esp_ota_end checks the image (format, chip, SHA-256) and frees the handle, also on failure. */
    esp_err_t err = esp_ota_end(s_handle);
    s_handle = 0;
    if (err == ESP_OK) {
        err = esp_ota_set_boot_partition(s_target);
    }
    if (err != ESP_OK) {
        fail(err == ESP_ERR_OTA_VALIDATE_FAILED ? "ongeldige firmware" : esp_err_to_name(err));
        return;
    }
    release();
    notify("{\"t\":\"ota\",\"st\":\"done\"}");
    status(OTA_DONE, 100);
    ESP_LOGI(TAG, "update written to %s, restarting", s_target->label);
    vTaskDelay(pdMS_TO_TICKS(RESTART_DELAY_MS));
    esp_restart();
}

static void handle(work_t work)
{
    s_last_work = esp_timer_get_time();
    switch (work) {
    case WORK_BEGIN:
        begin();
        break;
    case WORK_REACK:
        ack(s_block_no - 1);
        break;
    case WORK_END:
        finish();
        break;
    case WORK_ABORT:
        if (s_active) {
            fail("afgebroken");
        }
        break;
    }
}

void ota_run(void)
{
    work_t work;
    while (xQueueReceive(s_work, &work, 0) == pdTRUE) {
        handle(work);
    }
    if (block_ready()) {
        s_last_work = esp_timer_get_time();
        write_block();
    }
    /* The bridge stopped or crashed without an ABORT: never stay stuck on the update screen. */
    if (s_active && esp_timer_get_time() - s_last_work > IDLE_TIMEOUT_US) {
        fail("time-out");
    }
}

bool ota_active(void)
{
    return s_active;
}

void ota_init(const ota_callbacks_t *callbacks)
{
    s_cb = *callbacks;
    s_main = xTaskGetCurrentTaskHandle();
    s_work = xQueueCreate(QUEUE_LENGTH, sizeof(work_t));
    esp_ota_img_states_t state;
    const esp_partition_t *running = esp_ota_get_running_partition();
    s_confirm_pending = esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
    ESP_LOGI(TAG, "running from %s%s", running->label, s_confirm_pending ? " (new, not confirmed yet)" : "");
}

const char *ota_running_label(void)
{
    return esp_ota_get_running_partition()->label;
}

void ota_confirm_running(void)
{
    if (!s_confirm_pending) {
        return;
    }
    s_confirm_pending = false;
    esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "new firmware confirmed");
}

void ota_check_unconfirmed(void)
{
    if (s_confirm_pending && esp_timer_get_time() > CONFIRM_WITHIN_US) {
        ESP_LOGW(TAG, "new firmware never reached the bridge: back to the previous one");
        s_confirm_pending = false; /* only one attempt: if it fails, this image just keeps running */
        esp_err_t err = esp_ota_mark_app_invalid_rollback_and_reboot();
        ESP_LOGE(TAG, "rollback not possible: %s", esp_err_to_name(err));
        /* Still unconfirmed, the image would refuse every next update: keep it and accept updates again. */
        esp_ota_mark_app_valid_cancel_rollback();
    }
}
