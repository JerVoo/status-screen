#pragma once
/* BLE GATT peripheral: receives frames and firmware updates from the bridge, notifies taps and battery state. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    void (*on_frame)(const char *json, size_t len);   /* NimBLE host task */
    void (*on_update)(const uint8_t *data, size_t len); /* idem, see ota.c */
    void (*on_disconnect)(void);                      /* idem */
} ble_link_callbacks_t;

void ble_link_init(const ble_link_callbacks_t *callbacks);
bool ble_link_send(const char *json);
bool ble_link_connected(void);
void ble_link_start_pairing(void);
int ble_link_pairing_seconds_left(void);
const char *ble_link_name(void);
