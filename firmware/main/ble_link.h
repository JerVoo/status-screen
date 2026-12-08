#pragma once
/* BLE GATT peripheral: receives frames from the bridge, notifies taps and battery state. */

#include <stdbool.h>
#include <stddef.h>

typedef void (*ble_frame_cb_t)(const char *json, size_t len);

void ble_link_init(ble_frame_cb_t on_frame);
bool ble_link_send(const char *json);
bool ble_link_connected(void);
void ble_link_start_pairing(void);
int ble_link_pairing_seconds_left(void);
const char *ble_link_name(void);
