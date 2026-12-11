/*
 * USB-Seite: der S3 als USB-Host fuer Arduinos mit CH340/CH341.
 *
 * Die Geraete werden gezielt ueber ihre USB-Adresse geoeffnet. Das einfache
 * ch34x_vcp_open() taugt fuer zwei gleiche CH340 am Hub nicht: Es wuerde den
 * schon geoeffneten Nano ein zweites Mal oeffnen statt den anderen. Die
 * CH34x-Steuerbefehle (Baudrate, Rahmen, DTR/RTS) setzen wir deshalb selbst
 * ueber Vendor-Requests; die Werte folgen dem Treiber usb_host_ch34x_vcp von
 * Espressif (Apache-2.0).
 *
 * Zuordnung zu den Slots (fest, damit jeder Dienst am Pi seinen Arduino behaelt):
 *   direkt am S3        -> Slot 1
 *   Hub-Port 1, 3, 5... -> Slot 1
 *   Hub-Port 2, 4, 6... -> Slot 2
 * Stecken zwei Arduinos auf demselben Slot (z. B. Port 1 und 3), bekommt der
 * erste den Slot, der zweite wird ignoriert (im Log zu sehen).
 */
#include "bridge.h"

#include <stdio.h>
#include <string.h>

#include "esp_intr_alloc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "usb/cdc_acm_host.h"
#include "usb/usb_host.h"

static const char *TAG = "usb";

#define CH34X_VID 0x1A86
#define CH34X_WRITE_REQ (USB_BM_REQUEST_TYPE_TYPE_VENDOR | USB_BM_REQUEST_TYPE_RECIP_DEVICE | USB_BM_REQUEST_TYPE_DIR_OUT)
#define CH34X_CMD_WRITE 0x9A
#define CH34X_CMD_MODEM_OUT 0xA4
#define CH34X_CONTROL_DTR 0x20
#define CH34X_CONTROL_RTS 0x40
/* 8N1, Empfang und Senden an */
#define CH34X_LCR_8N1 (0x80 | 0x40 | 0x03)

#define TO_USB_BUFFER 2048
#define TX_TIMEOUT_MS 200
#define RESET_PULSE_MS 100

typedef struct {
    SemaphoreHandle_t lock;
    cdc_acm_dev_hdl_t cdc;      /* NULL = kein Arduino */
    uint8_t dev_addr;
    uint8_t hub_port;           /* 0 = direkt am S3 */
    uint16_t pid;
    uint32_t baud;
    bool dtr, rts;
    volatile bool apply_baud, apply_lines, do_reset;
    StreamBufferHandle_t to_usb;
    TaskHandle_t writer;
} usb_slot_t;

typedef struct {
    uint8_t dev_addr;
    uint8_t hub_port;
    uint16_t pid;
} new_dev_t;

static usb_slot_t s_slots[BRIDGE_SLOTS];
static QueueHandle_t s_new_devs;

/* ------------------------------------------------------ CH34x-Steuerung */

static int ch34x_baud_divisor(unsigned int baud, uint8_t *factor, uint8_t *divisor)
{
    unsigned char a, b;
    unsigned long c;
    switch (baud) {
    case 921600:
        a = 0xf3;
        b = 7;
        break;
    case 307200:
        a = 0xd9;
        b = 7;
        break;
    default:
        if (baud > 6000000 / 255) {
            b = 3;
            c = 6000000;
        } else if (baud > 750000 / 255) {
            b = 2;
            c = 750000;
        } else if (baud > 93750 / 255) {
            b = 1;
            c = 93750;
        } else {
            b = 0;
            c = 11719;
        }
        a = (unsigned char)(c / baud);
        if (a == 0 || a == 0xFF) {
            return -1;
        }
        const int delta_0 = c / a - baud;
        const int delta_1 = baud - c / (a + 1);
        if (delta_0 > delta_1) {
            a++;
        }
        a = 256 - a;
        break;
    }
    *factor = a;
    *divisor = b;
    return 0;
}

static esp_err_t ch34x_set_baud(cdc_acm_dev_hdl_t cdc, uint32_t baud)
{
    uint8_t factor, divisor;
    if (ch34x_baud_divisor(baud, &factor, &divisor) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    uint16_t value = (uint16_t)((factor << 8) | divisor | 0x80);
    esp_err_t err = cdc_acm_host_send_custom_request(cdc, CH34X_WRITE_REQ, CH34X_CMD_WRITE, 0x1312, value, 0, NULL);
    if (err != ESP_OK) {
        return err;
    }
    return cdc_acm_host_send_custom_request(cdc, CH34X_WRITE_REQ, CH34X_CMD_WRITE, 0x2518, CH34X_LCR_8N1, 0, NULL);
}

static esp_err_t ch34x_set_lines(cdc_acm_dev_hdl_t cdc, bool dtr, bool rts)
{
    /* CH34x erwartet die Leitungen invertiert */
    uint16_t value = CH34X_CONTROL_DTR | CH34X_CONTROL_RTS;
    if (dtr) {
        value &= ~CH34X_CONTROL_DTR;
    }
    if (rts) {
        value &= ~CH34X_CONTROL_RTS;
    }
    return cdc_acm_host_send_custom_request(cdc, CH34X_WRITE_REQ, CH34X_CMD_MODEM_OUT, value, 0, 0, NULL);
}

/* ------------------------------------------------------ Schnittstelle */

static bool valid(int slot)
{
    return slot >= 0 && slot < BRIDGE_SLOTS;
}

bool usb_slot_present(int slot)
{
    return valid(slot) && s_slots[slot].cdc != NULL;
}

void usb_slot_write(int slot, const uint8_t *data, size_t len)
{
    if (!usb_slot_present(slot)) {
        return;
    }
    size_t sent = xStreamBufferSend(s_slots[slot].to_usb, data, len, 0);
    if (sent < len) {
        ESP_LOGW(TAG, "Slot %d: Puffer voll, %u Byte verworfen", slot + 1, (unsigned)(len - sent));
    }
}

esp_err_t usb_slot_set_baud(int slot, uint32_t baud)
{
    if (!valid(slot)) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t f, d;
    if (ch34x_baud_divisor(baud, &f, &d) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    s_slots[slot].baud = baud;
    s_slots[slot].apply_baud = true;
    xTaskNotifyGive(s_slots[slot].writer);
    return ESP_OK;
}

esp_err_t usb_slot_set_lines(int slot, bool dtr, bool rts)
{
    if (!valid(slot)) {
        return ESP_ERR_INVALID_ARG;
    }
    s_slots[slot].dtr = dtr;
    s_slots[slot].rts = rts;
    s_slots[slot].apply_lines = true;
    xTaskNotifyGive(s_slots[slot].writer);
    return ESP_OK;
}

void usb_slot_reset(int slot)
{
    if (!valid(slot)) {
        return;
    }
    s_slots[slot].do_reset = true;
    xTaskNotifyGive(s_slots[slot].writer);
}

void usb_slot_describe(int slot, char *buf, size_t len)
{
    if (!valid(slot)) {
        snprintf(buf, len, "usb=0");
        return;
    }
    usb_slot_t *s = &s_slots[slot];
    if (s->cdc) {
        snprintf(buf, len, "usb=1 baud=%lu vid=%04x pid=%04x port=%u",
                 (unsigned long)s->baud, CH34X_VID, s->pid, s->hub_port);
    } else {
        snprintf(buf, len, "usb=0 baud=%lu", (unsigned long)s->baud);
    }
}

/* ------------------------------------------------------ Datenwege */

static bool on_data(const uint8_t *data, size_t len, void *arg)
{
    ble_side_from_usb((int)(intptr_t)arg, data, len);
    return true;
}

static void on_event(const cdc_acm_host_dev_event_data_t *event, void *arg)
{
    int slot = (int)(intptr_t)arg;
    usb_slot_t *s = &s_slots[slot];
    switch (event->type) {
    case CDC_ACM_HOST_DEVICE_DISCONNECTED:
        ESP_LOGI(TAG, "Slot %d: Arduino abgezogen", slot + 1);
        xSemaphoreTake(s->lock, portMAX_DELAY);
        if (s->cdc == event->data.cdc_hdl) {
            s->cdc = NULL;
        }
        xSemaphoreGive(s->lock);
        cdc_acm_host_close(event->data.cdc_hdl);
        xStreamBufferReset(s->to_usb);
        ble_side_usb_changed(slot);
        break;
    case CDC_ACM_HOST_ERROR:
        ESP_LOGW(TAG, "Slot %d: USB-Fehler %d", slot + 1, event->data.error);
        break;
    default:
        break;
    }
}

/* Schreibt gepufferte Daten zum Arduino und fuehrt Steuerbefehle aus. */
static void writer_task(void *arg)
{
    int slot = (int)(intptr_t)arg;
    usb_slot_t *s = &s_slots[slot];
    uint8_t buf[256];
    for (;;) {
        size_t n = xStreamBufferReceive(s->to_usb, buf, sizeof buf, pdMS_TO_TICKS(50));
        ulTaskNotifyTake(pdTRUE, 0);

        xSemaphoreTake(s->lock, portMAX_DELAY);
        cdc_acm_dev_hdl_t cdc = s->cdc;
        if (cdc) {
            if (s->apply_baud) {
                s->apply_baud = false;
                esp_err_t err = ch34x_set_baud(cdc, s->baud);
                ESP_LOGI(TAG, "Slot %d: %lu Baud (%s)", slot + 1, (unsigned long)s->baud, esp_err_to_name(err));
            }
            if (s->apply_lines) {
                s->apply_lines = false;
                ch34x_set_lines(cdc, s->dtr, s->rts);
            }
            if (s->do_reset) {
                s->do_reset = false;
                ESP_LOGI(TAG, "Slot %d: Reset", slot + 1);
                ch34x_set_lines(cdc, true, s->rts);
                vTaskDelay(pdMS_TO_TICKS(RESET_PULSE_MS));
                ch34x_set_lines(cdc, s->dtr, s->rts);
            }
            if (n > 0) {
                esp_err_t err = cdc_acm_host_data_tx_blocking(cdc, buf, n, TX_TIMEOUT_MS);
                if (err != ESP_OK) {
                    ESP_LOGW(TAG, "Slot %d: Senden fehlgeschlagen (%s)", slot + 1, esp_err_to_name(err));
                }
            }
        } else {
            s->apply_baud = s->apply_lines = s->do_reset = false;
        }
        xSemaphoreGive(s->lock);
    }
}

/* ------------------------------------------------------ Geraeteverwaltung */

static int slot_for_port(uint8_t hub_port)
{
    if (hub_port == 0) {
        return 0;
    }
    return (hub_port - 1) % BRIDGE_SLOTS;
}

/*
 * Der CH340 hat neben Bulk-In und Bulk-Out einen Interrupt-Endpunkt fuer die
 * Modemleitungen, den die Bruecke nicht braucht. Jeder geoeffnete Endpunkt
 * belegt aber einen der 8 Host-Kanaele des S3, der Steuerkanal jedes Geraets
 * ebenfalls: Hub (2) + zwei Nanos mit je 4 waeren 10, mit je 3 genau 8.
 * Darum den Interrupt-Endpunkt in der Kopie des Konfigurations-Deskriptors,
 * die der Host-Stack haelt, ans Ende tauschen und bNumEndpoints verringern -
 * ESP-IDF und der CDC-Treiber zaehlen die Endpunkte nur ueber bNumEndpoints.
 */
static void hide_interrupt_ep(usb_device_handle_t usb_dev)
{
    const usb_config_desc_t *cfg;
    if (usb_host_get_active_config_descriptor(usb_dev, &cfg) != ESP_OK) {
        return;
    }
    int intf_offset = 0;
    const usb_intf_desc_t *intf = usb_parse_interface_descriptor(cfg, 0, 0, &intf_offset);
    if (intf == NULL || intf->bNumEndpoints < 2 || intf->bNumEndpoints > 4) {
        return;
    }
    usb_ep_desc_t *eps[4];
    int count = intf->bNumEndpoints;
    int irq = -1;
    for (int i = 0; i < count; i++) {
        int offset = intf_offset;
        const usb_ep_desc_t *ep = usb_parse_endpoint_descriptor_by_index(intf, i, cfg->wTotalLength, &offset);
        if (ep == NULL) {
            return;
        }
        eps[i] = (usb_ep_desc_t *)ep;
        if (USB_EP_DESC_GET_XFERTYPE(ep) == USB_TRANSFER_TYPE_INTR) {
            irq = i;
        }
    }
    if (irq < 0) {
        return;
    }
    uint8_t addr = eps[irq]->bEndpointAddress;
    if (irq != count - 1) {
        usb_ep_desc_t tmp = *eps[irq];
        *eps[irq] = *eps[count - 1];
        *eps[count - 1] = tmp;
    }
    ((usb_intf_desc_t *)intf)->bNumEndpoints = count - 1;
    ESP_LOGI(TAG, "Interrupt-Endpunkt 0x%02x ausgeblendet (spart einen Host-Kanal)", addr);
}

/* Laeuft im Task des CDC-Treibers: nur pruefen und weiterreichen. */
static void on_new_device(usb_device_handle_t usb_dev)
{
    const usb_device_desc_t *desc;
    if (usb_host_get_device_descriptor(usb_dev, &desc) != ESP_OK) {
        return;
    }
    usb_device_info_t info;
    if (usb_host_device_info(usb_dev, &info) != ESP_OK) {
        return;
    }
    uint8_t port = info.parent.dev_hdl ? info.parent.port_num : 0;
    ESP_LOGI(TAG, "neues Geraet %04x:%04x, Adresse %u, %s %u", desc->idVendor, desc->idProduct,
             info.dev_addr, port ? "Hub-Port" : "direkt", port);
    if (desc->idVendor != CH34X_VID) {
        return;
    }
    hide_interrupt_ep(usb_dev);
    new_dev_t msg = {.dev_addr = info.dev_addr, .hub_port = port, .pid = desc->idProduct};
    xQueueSend(s_new_devs, &msg, 0);
}

static void open_device(const new_dev_t *dev)
{
    int slot = slot_for_port(dev->hub_port);
    usb_slot_t *s = &s_slots[slot];
    if (s->cdc) {
        ESP_LOGW(TAG, "Slot %d ist schon belegt (Hub-Port %u), Geraet an Hub-Port %u ignoriert",
                 slot + 1, s->hub_port, dev->hub_port);
        return;
    }
    cdc_acm_host_open_config_t cfg = {
        .vid = CH34X_VID,
        .pid = dev->pid,
        .interface_idx = 0,
        .dev_addr = dev->dev_addr,
        .connection_timeout_ms = 1000,
        .out_buffer_size = 512,
        .in_buffer_size = 512,
        .event_cb = on_event,
        .data_cb = on_data,
        .user_arg = (void *)(intptr_t)slot,
    };
    cdc_acm_dev_hdl_t cdc = NULL;
    esp_err_t err = cdc_acm_host_open(&cfg, &cdc);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Slot %d: Oeffnen fehlgeschlagen (%s)", slot + 1, esp_err_to_name(err));
        return;
    }
    /* Baudrate setzen, DTR und RTS inaktiv lassen: so startet der Nano nicht neu */
    ch34x_set_baud(cdc, s->baud);
    ch34x_set_lines(cdc, s->dtr, s->rts);

    xSemaphoreTake(s->lock, portMAX_DELAY);
    s->cdc = cdc;
    s->dev_addr = dev->dev_addr;
    s->hub_port = dev->hub_port;
    s->pid = dev->pid;
    xStreamBufferReset(s->to_usb);
    xSemaphoreGive(s->lock);
    ESP_LOGI(TAG, "Slot %d: Arduino bereit (%04x:%04x, %lu Baud)", slot + 1, CH34X_VID, dev->pid,
             (unsigned long)s->baud);
    ble_side_usb_changed(slot);
}

static void usb_lib_task(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t flags;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
        if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            usb_host_device_free_all();
        }
    }
}

static void usb_main_task(void *arg)
{
    (void)arg;
    const cdc_acm_host_driver_config_t driver = {
        .driver_task_stack_size = 4096,
        .driver_task_priority = 10,
        .xCoreID = 0,
        .new_dev_cb = on_new_device,
    };
    ESP_ERROR_CHECK(cdc_acm_host_install(&driver));
    ESP_LOGI(TAG, "USB-Host bereit, warte auf Arduino");
    for (;;) {
        new_dev_t dev;
        if (xQueueReceive(s_new_devs, &dev, portMAX_DELAY) == pdTRUE) {
            open_device(&dev);
        }
    }
}

void usb_side_start(void)
{
    s_new_devs = xQueueCreate(8, sizeof(new_dev_t));
    for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
        usb_slot_t *s = &s_slots[slot];
        s->lock = xSemaphoreCreateMutex();
        s->baud = CONFIG_BRIDGE_DEFAULT_BAUD;
        s->to_usb = xStreamBufferCreate(TO_USB_BUFFER, 1);
        char name[16];
        snprintf(name, sizeof name, "usb_tx%d", slot + 1);
        xTaskCreate(writer_task, name, 4096, (void *)(intptr_t)slot, 6, &s->writer);
    }

    const usb_host_config_t host = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    ESP_ERROR_CHECK(usb_host_install(&host));
    xTaskCreate(usb_lib_task, "usb_lib", 4096, NULL, 11, NULL);
    xTaskCreate(usb_main_task, "usb_main", 4096, NULL, 9, NULL);
}
