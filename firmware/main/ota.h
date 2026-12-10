#pragma once
/* Firmware update over Bluetooth LE. The bridge sends the image in 4 KB blocks on the update characteristic;
 * the main loop writes them to the inactive OTA partition and acknowledges each block. Protocol in ota.c. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    OTA_STARTED,
    OTA_PROGRESS,
    OTA_DONE,   /* image accepted, the board restarts */
    OTA_FAILED, /* the running firmware stays */
} ota_phase_t;

typedef struct {
    void (*notify)(const char *json);         /* message to the bridge */
    void (*status)(ota_phase_t phase, int pct); /* for the update screen */
} ota_callbacks_t;

void ota_init(const ota_callbacks_t *callbacks); /* from the task that calls ota_run() */

/* NimBLE host task: only copies and queues, flash work happens in ota_run(). */
void ota_on_write(const uint8_t *data, size_t len);
void ota_on_disconnect(void);

bool ota_active(void);

/* Main loop: handles the update work that is waiting; the main task is notified when there is some. */
void ota_run(void);

/* A new image confirms itself once the bridge talks to it; without that it is rolled back. */
void ota_confirm_running(void);
void ota_check_unconfirmed(void);

/* Label of the partition the board runs from, reported in hello: the bridge checks an update with it. */
const char *ota_running_label(void);
