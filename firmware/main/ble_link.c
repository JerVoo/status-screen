#include "ble_link.h"

#include <stdio.h>
#include <string.h>

#include <esp_log.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define CHUNK_HEADER 3
#define PAIRING_WINDOW_US (120LL * 1000 * 1000)
#define ADV_INTERVAL_MIN 320 /* 200 ms in 0.625 ms units */
#define ADV_INTERVAL_MAX 480 /* 300 ms */
/* Connection intervals in 1.25 ms units: slower while idle, fast for updates. Linux refuses a peripheral's
 * request above its own maximum (70 ms by default), so idle stays at or below that. */
#define CONN_SLOW_MIN 40  /* 50 ms */
#define CONN_SLOW_MAX 56  /* 70 ms */
#define CONN_FAST_MIN 12  /* 15 ms */
#define CONN_FAST_MAX 24  /* 30 ms */
#define CONN_TIMEOUT 400  /* 4 s supervision timeout, in 10 ms units */

void ble_store_config_init(void);

static const char *TAG = "ble";

/* 6b1e0001-4c1a-4b8e-9f2a-6c3d2a1b0e01 and siblings, little endian */
static const ble_uuid128_t SERVICE_UUID =
    BLE_UUID128_INIT(0x01, 0x0e, 0x1b, 0x2a, 0x3d, 0x6c, 0x2a, 0x9f, 0x8e, 0x4b, 0x1a, 0x4c, 0x01, 0x00, 0x1e, 0x6b);
static const ble_uuid128_t STATE_UUID =
    BLE_UUID128_INIT(0x01, 0x0e, 0x1b, 0x2a, 0x3d, 0x6c, 0x2a, 0x9f, 0x8e, 0x4b, 0x1a, 0x4c, 0x02, 0x00, 0x1e, 0x6b);
static const ble_uuid128_t EVENT_UUID =
    BLE_UUID128_INIT(0x01, 0x0e, 0x1b, 0x2a, 0x3d, 0x6c, 0x2a, 0x9f, 0x8e, 0x4b, 0x1a, 0x4c, 0x03, 0x00, 0x1e, 0x6b);
static const ble_uuid128_t UPDATE_UUID =
    BLE_UUID128_INIT(0x01, 0x0e, 0x1b, 0x2a, 0x3d, 0x6c, 0x2a, 0x9f, 0x8e, 0x4b, 0x1a, 0x4c, 0x04, 0x00, 0x1e, 0x6b);

static ble_link_callbacks_t s_cb;
static uint8_t s_buf[FRAME_MAX + 1];
static size_t s_len;
static uint8_t s_seq;
static uint8_t s_next;
static uint8_t s_count;
static bool s_broken; /* a chunk went missing: drop the rest of this frame */
static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_event_handle;
static volatile bool s_subscribed;
static uint8_t s_addr_type;
static char s_name[24];
static int64_t s_pairing_until; /* set from the LVGL task, read in the host task: only inside s_mux */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile int s_bonds;
static volatile bool s_fast;
static bool s_asked_fast; /* host task: the interval asked for last */
static bool s_peer_known;
static bool s_repaired; /* host task: a known laptop paired anew on this connection */
static volatile bool s_verified;
static bool s_rejected;
static ble_addr_t s_rejected_addr;

static int gap_event(struct ble_gap_event *event, void *arg);

static int bond_count(void)
{
    int count = 0;
    ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &count);
    return count;
}

static int64_t pairing_until(void)
{
    taskENTER_CRITICAL(&s_mux);
    int64_t until = s_pairing_until;
    taskEXIT_CRITICAL(&s_mux);
    return until;
}

static void close_pairing(void)
{
    taskENTER_CRITICAL(&s_mux);
    s_pairing_until = 0;
    taskEXIT_CRITICAL(&s_mux);
}

/* Also the very first computer needs the long press: an unpaired board must not pair with whoever is nearby. */
static bool pairing_open(void)
{
    return esp_timer_get_time() < pairing_until();
}

static void request_interval(uint16_t conn)
{
    s_asked_fast = s_fast;
    struct ble_gap_upd_params params = {
        .itvl_min = s_fast ? CONN_FAST_MIN : CONN_SLOW_MIN,
        .itvl_max = s_fast ? CONN_FAST_MAX : CONN_SLOW_MAX,
        .latency = 0,
        .supervision_timeout = CONN_TIMEOUT,
    };
    int rc = ble_gap_update_params(conn, &params);
    if (rc != 0) {
        ESP_LOGW(TAG, "connection interval not requested: %d", rc);
    }
}

static bool peer_bonded(uint16_t conn)
{
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(conn, &desc) != 0) {
        return false;
    }
    struct ble_store_key_sec key = {.peer_addr = desc.peer_id_addr};
    struct ble_store_value_sec value;
    return ble_store_read_peer_sec(&key, &value) == 0;
}

/* Never evict an existing bond (or its CCCD records) for a peer that is not allowed to pair. */
static int store_status(struct ble_store_status_event *event, void *arg)
{
    bool evicts = event->event_code == BLE_STORE_EVENT_FULL || event->event_code == BLE_STORE_EVENT_OVERFLOW;
    if (evicts && !pairing_open()) {
        return BLE_HS_ESTORE_CAP;
    }
    return ble_store_util_status_rr(event, arg);
}

static int state_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (!s_verified) {
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    static uint8_t chunk[BLE_ATT_ATTR_MAX_LEN];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, chunk, sizeof(chunk), &len) != 0 || len < CHUNK_HEADER) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    uint8_t seq = chunk[0];
    uint8_t index = chunk[1];
    uint8_t count = chunk[2];
    size_t body = len - CHUNK_HEADER;
    if (index == 0) {
        s_seq = seq;
        s_count = count;
        s_next = 0;
        s_len = 0;
        s_broken = false;
    }
    bool in_order = !s_broken && seq == s_seq && index == s_next && count == s_count;
    if (!in_order || s_len + body > FRAME_MAX) {
        s_broken = true;
        return 0;
    }
    memcpy(s_buf + s_len, chunk + CHUNK_HEADER, body);
    s_len += body;
    s_next++;
    if (s_next == s_count) {
        s_buf[s_len] = '\0';
        s_cb.on_frame((const char *)s_buf, s_len);
    }
    return 0;
}

/* Firmware update data, written without response for speed; the protocol is in ota.c. */
static int update_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (!s_verified) {
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    static uint8_t data[BLE_ATT_ATTR_MAX_LEN];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, data, sizeof(data), &len) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    s_cb.on_update(data, len);
    return 0;
}

static int event_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    return ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR ? 0 : BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def SERVICES[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &SERVICE_UUID.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                {
                    .uuid = &STATE_UUID.u,
                    .access_cb = state_access,
                    .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                },
                {
                    .uuid = &EVENT_UUID.u,
                    .access_cb = event_access,
                    .val_handle = &s_event_handle,
                    .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY |
                         BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC,
                },
                {
                    .uuid = &UPDATE_UUID.u,
                    .access_cb = update_access,
                    .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC,
                },
                {0},
            },
    },
    {0},
};

static void advertise(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &SERVICE_UUID;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "advertising data not set: %d", rc);
    }

    struct ble_hs_adv_fields response = {0};
    response.name = (uint8_t *)s_name;
    response.name_len = strlen(s_name);
    response.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&response);
    if (rc != 0) {
        ESP_LOGW(TAG, "scan response not set: %d", rc);
    }

    struct ble_gap_adv_params params = {0};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    params.itvl_min = ADV_INTERVAL_MIN;
    params.itvl_max = ADV_INTERVAL_MAX;
    rc = ble_gap_adv_start(s_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGW(TAG, "advertising failed: %d", rc);
    }
}

static void reject_new_bond(uint16_t conn)
{
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(conn, &desc) == 0) {
        ble_store_util_delete_peer(&desc.peer_id_addr);
        /* NimBLE may still persist records for this peer after our handler: delete again on disconnect. */
        s_rejected = true;
        s_rejected_addr = desc.peer_id_addr;
    }
    ESP_LOGW(TAG, "new pairing rejected: long-press the screen to open pairing mode");
    ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            advertise();
            return 0;
        }
        s_conn = event->connect.conn_handle;
        s_peer_known = peer_bonded(s_conn);
        s_repaired = false;
        s_verified = false;
        ESP_LOGI(TAG, "connected (bonds: %d, known peer: %d)", s_bonds, s_peer_known);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected (reason 0x%x)", event->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_subscribed = false;
        s_verified = false;
        s_cb.on_disconnect();
        if (s_rejected) {
            ble_store_util_delete_peer(&s_rejected_addr);
            s_rejected = false;
        }
        s_bonds = bond_count();
        advertise();
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        return 0;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_event_handle) {
            s_subscribed = event->subscribe.cur_notify;
        }
        return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "encryption changed: %d", event->enc_change.status);
        if (event->enc_change.status != 0) {
            return 0;
        }
        if (!s_peer_known && !pairing_open()) {
            reject_new_bond(event->enc_change.conn_handle);
            return 0;
        }
        s_verified = true;
        s_bonds = bond_count();
        if (!s_peer_known || s_repaired) {
            close_pairing(); /* paired: no reason to keep the window open (a known laptop coming back is no pairing) */
        }
        request_interval(event->enc_change.conn_handle);
        return 0;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        if (!pairing_open()) {
            ESP_LOGW(TAG, "repeat pairing ignored: long-press the screen to open pairing mode");
            return BLE_GAP_REPEAT_PAIRING_IGNORE;
        }
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        s_repaired = true;
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_CONN_UPDATE:
        /* The wish changed while an earlier request ran (NimBLE refuses a second one meanwhile): ask again. */
        if (s_verified && s_fast != s_asked_fast) {
            request_interval(event->conn_update.conn_handle);
        }
        return 0;
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "mtu %d", event->mtu.value);
        return 0;
    default:
        return 0;
    }
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) {
        rc = ble_hs_id_infer_auto(0, &s_addr_type);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "no Bluetooth address: %d", rc);
        return;
    }
    s_bonds = bond_count();
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "host reset: %d", reason);
}

static void host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_link_init(const ble_link_callbacks_t *callbacks)
{
    s_cb = *callbacks;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_BT);
    snprintf(s_name, sizeof(s_name), "Bliep-%02X%02X", mac[4], mac[5]);

    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = store_status;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(SERVICES));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(SERVICES));
    ble_svc_gap_device_name_set(s_name);
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}

bool ble_link_connected(void)
{
    return s_conn != BLE_HS_CONN_HANDLE_NONE && s_subscribed && s_verified;
}

bool ble_link_send(const char *json)
{
    if (!ble_link_connected()) {
        return false;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(json, strlen(json));
    return om != NULL && ble_gatts_notify_custom(s_conn, s_event_handle, om) == 0;
}

bool ble_link_bonded(void)
{
    return s_bonds > 0;
}

void ble_link_set_fast(bool fast)
{
    if (fast == s_fast) {
        return;
    }
    s_fast = fast;
    uint16_t conn = s_conn;
    if (conn != BLE_HS_CONN_HANDLE_NONE && s_verified) {
        request_interval(conn);
    }
}

void ble_link_start_pairing(void)
{
    taskENTER_CRITICAL(&s_mux);
    s_pairing_until = esp_timer_get_time() + PAIRING_WINDOW_US;
    taskEXIT_CRITICAL(&s_mux);
    ESP_LOGI(TAG, "pairing window open");
}

int ble_link_pairing_seconds_left(void)
{
    int64_t left = pairing_until() - esp_timer_get_time();
    return left > 0 ? (int)(left / 1000000) + 1 : 0;
}

const char *ble_link_name(void)
{
    return s_name;
}
