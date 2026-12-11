/*
 * BLE-Seite: NimBLE als Peripherie, eine Verbindung zum Pi fuer alle Slots.
 *
 * Bluetooth LE erlaubt zwischen zwei Geraeten nur eine Verbindung. Darum
 * bekommt jeder Slot eigene Merkmale im selben Dienst; am Pi nutzen der
 * LCD- und der NeoPixel-Dienst dieselbe Verbindung, jeder seine Merkmale.
 * Muster wie beim Nordic UART Service (NUS), Slot 1 hat dessen UUIDs, damit
 * sich die Bruecke auch mit Handy-Apps (nRF Connect) pruefen laesst:
 *
 *   6E400001-B5A3-F393-E0A9-E50E24DCCA9E  Dienst
 *   6E400002-...  RX    Slot 1: Pi -> Arduino   (write, write without response)
 *   6E400003-...  TX    Slot 1: Arduino -> Pi   (notify)
 *   6E400010-...  CTRL  Slot 1: Steuerung       (read, write, notify; Text)
 *   6E400102-, 6E400103-, 6E400110-...  dasselbe fuer Slot 2
 *
 * CTRL lesen/Benachrichtigung: "usb=1 baud=57600 vid=1a86 pid=7523 port=3"
 * CTRL schreiben: "BAUD 57600", "DTR 0|1", "RTS 0|1", "RESET"
 *
 * Ein Slot gilt als verbunden, wenn die Verbindung verschluesselt ist und der
 * Pi die Benachrichtigungen von TX eingeschaltet hat - erst dann laufen die
 * Daten des Arduinos zum Pi.
 *
 * Schreiben verlangt eine verschluesselte (gekoppelte) Verbindung. Koppeln
 * darf sich ein Geraet nur, solange noch keines gekoppelt ist oder das
 * Kopplungsfenster (kurzer Druck auf BOOT) offen ist.
 */
#include "bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "store/config/ble_store_config.h"

static const char *TAG = "ble";

/* in NimBLE ohne Header, die ESP-IDF-Beispiele deklarieren sie genauso */
void ble_store_config_init(void);

/* 6E40hhll-B5A3-F393-E0A9-E50E24DCCA9E, Bytes in umgekehrter Reihenfolge */
#define NUS_UUID(hh, ll) \
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, \
                     0x93, 0xf3, 0xa3, 0xb5, (ll), (hh), 0x40, 0x6e)

static const ble_uuid128_t UUID_SVC = NUS_UUID(0x00, 0x01);
static const ble_uuid128_t UUID_RX[BRIDGE_SLOTS] = {NUS_UUID(0x00, 0x02), NUS_UUID(0x01, 0x02)};
static const ble_uuid128_t UUID_TX[BRIDGE_SLOTS] = {NUS_UUID(0x00, 0x03), NUS_UUID(0x01, 0x03)};
static const ble_uuid128_t UUID_CTRL[BRIDGE_SLOTS] = {NUS_UUID(0x00, 0x10), NUS_UUID(0x01, 0x10)};

#define NO_CONN BLE_HS_CONN_HANDLE_NONE
#define ADV_INSTANCE 0

/* Daten vom Arduino, die noch zum Pi muessen */
#define TX_BUFFER 4096

typedef struct {
    bool listening;         /* Pi hat TX-Benachrichtigungen eingeschaltet */
    uint16_t tx_handle;
    uint16_t ctrl_handle;
    StreamBufferHandle_t to_pi;
} slot_t;

static slot_t s_slots[BRIDGE_SLOTS];
static uint16_t s_conn = NO_CONN;
static bool s_encrypted;
static uint16_t s_mtu = 23;
static ble_addr_t s_addr;
static char s_name[24];
static TaskHandle_t s_tx_task;

static int gap_event(struct ble_gap_event *event, void *arg);
static void advertise(void);

bool ble_slot_connected(int slot)
{
    return slot >= 0 && slot < BRIDGE_SLOTS && s_conn != NO_CONN && s_encrypted
        && s_slots[slot].listening;
}

/* ---------------------------------------------------------------- Kopplung */

static int bonded_count(void)
{
    ble_addr_t peers[MYNEWT_VAL(BLE_STORE_MAX_BONDS)];
    int count = 0;
    if (ble_store_util_bonded_peers(peers, &count, MYNEWT_VAL(BLE_STORE_MAX_BONDS)) != 0) {
        return 0;
    }
    return count;
}

static bool is_bonded(const ble_addr_t *addr)
{
    struct ble_store_key_sec key = {.peer_addr = *addr};
    struct ble_store_value_sec value;
    return ble_store_read_peer_sec(&key, &value) == 0;
}

bool ble_side_pairing_allowed(void)
{
    return status_pairing_window() || bonded_count() == 0;
}

void ble_side_forget_bonds(void)
{
    if (s_conn != NO_CONN) {
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
    ble_store_clear();
}

/* ------------------------------------------------------------------- GATT */

static void notify_ctrl(int slot)
{
    if (!ble_slot_connected(slot)) {
        return;
    }
    char text[64];
    usb_slot_describe(slot, text, sizeof text);
    struct os_mbuf *om = ble_hs_mbuf_from_flat(text, strlen(text));
    if (om) {
        ble_gatts_notify_custom(s_conn, s_slots[slot].ctrl_handle, om);
    }
}

static void handle_ctrl(int slot, const char *cmd)
{
    ESP_LOGI(TAG, "Slot %d: Steuerbefehl \"%s\"", slot + 1, cmd);
    if (strncmp(cmd, "BAUD ", 5) == 0) {
        long baud = strtol(cmd + 5, NULL, 10);
        if (baud >= 300 && baud <= 2000000) {
            usb_slot_set_baud(slot, (uint32_t)baud);
        }
    } else if (strncmp(cmd, "DTR ", 4) == 0 || strncmp(cmd, "RTS ", 4) == 0) {
        /* DTR und RTS getrennt setzen: den jeweils anderen nicht anfassen */
        static bool dtr[BRIDGE_SLOTS], rts[BRIDGE_SLOTS];
        bool on = cmd[4] == '1';
        if (cmd[0] == 'D') {
            dtr[slot] = on;
        } else {
            rts[slot] = on;
        }
        usb_slot_set_lines(slot, dtr[slot], rts[slot]);
    } else if (strcmp(cmd, "RESET") == 0) {
        usb_slot_reset(slot);
    } else {
        ESP_LOGW(TAG, "unbekannter Steuerbefehl");
    }
    notify_ctrl(slot);
}

static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr;
    int slot = (int)(intptr_t)arg;
    if (conn != s_conn || slot < 0 || slot >= BRIDGE_SLOTS) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    const ble_uuid_t *uuid = ctxt->chr->uuid;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (ble_uuid_cmp(uuid, &UUID_CTRL[slot].u) == 0) {
            char text[64];
            usb_slot_describe(slot, text, sizeof text);
            return os_mbuf_append(ctxt->om, text, strlen(text)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        return BLE_ATT_ERR_READ_NOT_PERMITTED;
    }

    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        uint8_t buf[256];
        uint16_t len = 0;
        if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof buf - 1, &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (ble_uuid_cmp(uuid, &UUID_RX[slot].u) == 0) {
            usb_slot_write(slot, buf, len);
            return 0;
        }
        if (ble_uuid_cmp(uuid, &UUID_CTRL[slot].u) == 0) {
            while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
                len--;
            }
            buf[len] = 0;
            handle_ctrl(slot, (const char *)buf);
            return 0;
        }
    }
    return BLE_ATT_ERR_UNLIKELY;
}

#define SLOT_CHRS(n)                                                                            \
    {                                                                                           \
        .uuid = &UUID_RX[n].u,                                                                  \
        .access_cb = chr_access,                                                                \
        .arg = (void *)(intptr_t)(n),                                                           \
        .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC, \
    },                                                                                          \
    {                                                                                           \
        .uuid = &UUID_TX[n].u,                                                                  \
        .access_cb = chr_access,                                                                \
        .arg = (void *)(intptr_t)(n),                                                           \
        .flags = BLE_GATT_CHR_F_NOTIFY,                                                         \
        .val_handle = &s_slots[n].tx_handle,                                                    \
    },                                                                                          \
    {                                                                                           \
        .uuid = &UUID_CTRL[n].u,                                                                \
        .access_cb = chr_access,                                                                \
        .arg = (void *)(intptr_t)(n),                                                           \
        .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_WRITE           \
            | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_NOTIFY,                                 \
        .val_handle = &s_slots[n].ctrl_handle,                                                  \
    }

_Static_assert(BRIDGE_SLOTS == 2, "SLOT_CHRS-Liste an BRIDGE_SLOTS anpassen");

static const struct ble_gatt_svc_def s_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_SVC.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            SLOT_CHRS(0),
            SLOT_CHRS(1),
            {0},
        },
    },
    {0},
};

/* ------------------------------------------------- Arduino -> Pi (notify) */

void ble_side_from_usb(int slot, const uint8_t *data, size_t len)
{
    if (!ble_slot_connected(slot)) {
        return;  /* ohne Pi verwerfen, wie ein offener Port ohne Leser */
    }
    xStreamBufferSend(s_slots[slot].to_pi, data, len, 0);
    xTaskNotifyGive(s_tx_task);
}

static void tx_task(void *arg)
{
    (void)arg;
    size_t pending[BRIDGE_SLOTS] = {0};
    uint8_t held[BRIDGE_SLOTS][244];
    for (;;) {
        bool busy = false;
        for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
            slot_t *s = &s_slots[slot];
            if (!ble_slot_connected(slot)) {
                pending[slot] = 0;
                xStreamBufferReset(s->to_pi);
                continue;
            }
            if (pending[slot] == 0) {
                size_t room = s_mtu > 3 ? s_mtu - 3 : 20;
                if (room > sizeof held[slot]) {
                    room = sizeof held[slot];
                }
                pending[slot] = xStreamBufferReceive(s->to_pi, held[slot], room, 0);
            }
            if (pending[slot] == 0) {
                continue;
            }
            struct os_mbuf *om = ble_hs_mbuf_from_flat(held[slot], pending[slot]);
            int rc = om ? ble_gatts_notify_custom(s_conn, s->tx_handle, om) : BLE_HS_ENOMEM;
            if (rc == 0) {
                pending[slot] = 0;
                busy = true;
            } else if (rc != BLE_HS_ENOMEM) {
                ESP_LOGW(TAG, "Slot %d: notify rc=%d", slot + 1, rc);
                pending[slot] = 0;
            }
            /* ENOMEM: Puffer des Stacks voll, gleich noch einmal */
        }
        if (!busy) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
        }
    }
}

/* -------------------------------------------------------------------- GAP */

void ble_side_usb_changed(int slot)
{
    notify_ctrl(slot);
    status_changed();
}

static void log_addr(const char *what, const ble_addr_t *addr)
{
    const uint8_t *v = addr->val;
    ESP_LOGI(TAG, "%s %02X:%02X:%02X:%02X:%02X:%02X", what, v[5], v[4], v[3], v[2], v[1], v[0]);
}

static void reset_connection(void)
{
    s_conn = NO_CONN;
    s_encrypted = false;
    s_mtu = 23;
    for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
        s_slots[slot].listening = false;
    }
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    struct ble_gap_conn_desc desc;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            advertise();
            return 0;
        }
        if (ble_gap_conn_find(event->connect.conn_handle, &desc) != 0) {
            return 0;
        }
        log_addr("verbunden mit", &desc.peer_id_addr);
        if (!is_bonded(&desc.peer_id_addr) && !ble_side_pairing_allowed()) {
            ESP_LOGW(TAG, "nicht gekoppelt und Kopplungsfenster zu - getrennt");
            ble_gap_terminate(event->connect.conn_handle, BLE_ERR_AUTH_FAIL);
            return 0;
        }
        if (s_conn != NO_CONN) {
            /* ein Pi pro Bruecke; ein zweiter wuerde die Daten des ersten stoeren */
            ESP_LOGW(TAG, "schon verbunden - zweite Verbindung getrennt");
            ble_gap_terminate(event->connect.conn_handle, BLE_ERR_CONN_LIMIT);
            return 0;
        }
        reset_connection();
        s_conn = event->connect.conn_handle;
        /* gekoppelte Gegenstellen sofort verschluesseln lassen */
        ble_gap_security_initiate(s_conn);
        status_changed();
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "getrennt (Grund 0x%x)", event->disconnect.reason);
        if (s_conn == event->disconnect.conn.conn_handle) {
            reset_connection();
        }
        status_changed();
        advertise();
        return 0;

    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.conn_handle == s_conn
            && ble_gap_conn_find(event->enc_change.conn_handle, &desc) == 0) {
            s_encrypted = event->enc_change.status == 0 && desc.sec_state.encrypted;
            ESP_LOGI(TAG, "verschluesselt=%d gekoppelt=%d", desc.sec_state.encrypted,
                     desc.sec_state.bonded);
            for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
                notify_ctrl(slot);
            }
        }
        status_changed();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.conn_handle != s_conn) {
            return 0;
        }
        for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
            slot_t *s = &s_slots[slot];
            bool on = event->subscribe.cur_notify;
            if (event->subscribe.attr_handle == s->tx_handle && s->listening != on) {
                s->listening = on;
                ESP_LOGI(TAG, "Slot %d: Pi %s", slot + 1, on ? "hoert zu" : "hoert nicht mehr zu");
                status_changed();
            }
        }
        return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
        /* Pi hat seine Kopplung verloren: alte loeschen und neu koppeln,
         * aber nur, wenn Koppeln gerade erlaubt ist */
        if (!ble_side_pairing_allowed()) {
            return BLE_GAP_REPEAT_PAIRING_IGNORE;
        }
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;

    case BLE_GAP_EVENT_MTU:
        if (event->mtu.conn_handle == s_conn) {
            s_mtu = event->mtu.value;
            ESP_LOGI(TAG, "MTU %d", s_mtu);
        }
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        /* reason 0: Werbung endete, weil sich jemand verbunden hat - dann
         * erst nach dem Trennen weiterwerben (DISCONNECT), sonst sofort */
        if (event->adv_complete.reason != 0) {
            advertise();
        }
        return 0;

    default:
        return 0;
    }
}

static void advertise(void)
{
    if (ble_gap_ext_adv_active(ADV_INSTANCE)) {
        return;
    }
    int rc = ble_gap_ext_adv_start(ADV_INSTANCE, 0, 0);
    if (rc != 0) {
        ESP_LOGE(TAG, "Werbung startet nicht, rc=%d", rc);
    }
}

static void setup_advertising(void)
{
    struct ble_gap_ext_adv_params params = {0};
    params.connectable = 1;
    params.scannable = 1;
    params.legacy_pdu = 1;
    params.own_addr_type = BLE_OWN_ADDR_RANDOM;
    params.primary_phy = BLE_HCI_LE_PHY_1M;
    params.secondary_phy = BLE_HCI_LE_PHY_1M;
    params.tx_power = 127;
    params.sid = ADV_INSTANCE;
    params.itvl_min = BLE_GAP_ADV_ITVL_MS(100);
    params.itvl_max = BLE_GAP_ADV_ITVL_MS(150);
    ESP_ERROR_CHECK(ble_gap_ext_adv_configure(ADV_INSTANCE, &params, NULL, gap_event, NULL));
    ESP_ERROR_CHECK(ble_gap_ext_adv_set_addr(ADV_INSTANCE, &s_addr));

    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)s_name;
    fields.name_len = strlen(s_name);
    fields.name_is_complete = 1;
    struct os_mbuf *data = os_msys_get_pkthdr(BLE_HS_ADV_MAX_SZ, 0);
    ESP_ERROR_CHECK(ble_hs_adv_set_fields_mbuf(&fields, data));
    ESP_ERROR_CHECK(ble_gap_ext_adv_set_data(ADV_INSTANCE, data));

    struct ble_hs_adv_fields rsp_fields = {0};
    rsp_fields.uuids128 = &UUID_SVC;
    rsp_fields.num_uuids128 = 1;
    rsp_fields.uuids128_is_complete = 1;
    struct os_mbuf *rsp = os_msys_get_pkthdr(BLE_HS_ADV_MAX_SZ, 0);
    ESP_ERROR_CHECK(ble_hs_adv_set_fields_mbuf(&rsp_fields, rsp));
    ESP_ERROR_CHECK(ble_gap_ext_adv_rsp_set_data(ADV_INSTANCE, rsp));

    log_addr("Adresse", &s_addr);
    ESP_LOGI(TAG, "Name %s", s_name);
    advertise();
}

static void on_sync(void)
{
    setup_advertising();
    ESP_LOGI(TAG, "%d Kopplung(en) gespeichert", bonded_count());
}

static void on_reset(int reason)
{
    ESP_LOGE(TAG, "BLE-Stack zurueckgesetzt, Grund %d", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_side_start(void)
{
    /* Statische Zufallsadresse aus der BT-MAC ableiten: pro Board fest. Die
     * oberen zwei Bits muessen 1 sein. Das XOR mit 1 stammt aus der Zeit mit
     * einer Adresse pro Slot - so bleibt die Adresse von Slot 1 und damit die
     * Kopplung am Pi erhalten. */
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_BT));
    snprintf(s_name, sizeof s_name, "BLE-Bruecke-%02X%02X", mac[4], mac[5]);
    s_addr.type = BLE_ADDR_RANDOM;
    for (int i = 0; i < 6; i++) {
        s_addr.val[i] = mac[5 - i];
    }
    s_addr.val[0] ^= 1;
    s_addr.val[5] |= 0xC0;
    reset_connection();
    for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
        s_slots[slot].to_pi = xStreamBufferCreate(TX_BUFFER, 1);
    }

    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(s_services));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(s_services));
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set(s_name));
    ble_store_config_init();

    xTaskCreate(tx_task, "ble_tx", 4096, NULL, 5, &s_tx_task);
    nimble_port_freertos_init(host_task);
}
