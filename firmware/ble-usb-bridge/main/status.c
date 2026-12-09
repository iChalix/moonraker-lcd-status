/*
 * Status-LED (eingebaute WS2812) und BOOT-Taste.
 *
 * LED:  rot      kein Arduino am USB
 *       gelb     Arduino da, aber kein Pi verbunden
 *       gruen    jeder vorhandene Arduino hat seinen Pi
 *       blau     blinkt: Kopplungsfenster offen
 *       weiss    blitzt 3x: alle Kopplungen geloescht
 *
 * BOOT: kurz druecken   Kopplungsfenster oeffnen (erneut: schliessen)
 *       5 s halten      alle Kopplungen loeschen
 */
#include "bridge.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

static const char *TAG = "status";

#define BRIGHTNESS 24
#define POLL_MS 50
#define FORGET_HOLD_MS 5000

static led_strip_handle_t s_led;
static volatile int64_t s_window_until_us;
static volatile bool s_dirty = true;

bool status_pairing_window(void)
{
    return esp_timer_get_time() < s_window_until_us;
}

void status_changed(void)
{
    s_dirty = true;
}

static void led_set(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_led) {
        return;
    }
    led_strip_set_pixel(s_led, 0, r, g, b);
    led_strip_refresh(s_led);
}

static void led_show_state(bool blink_phase)
{
    if (status_pairing_window()) {
        if (blink_phase) {
            led_set(0, 0, BRIGHTNESS);
        } else {
            led_set(0, 0, 0);
        }
        return;
    }
    bool any_usb = false;
    bool all_connected = true;
    for (int slot = 0; slot < BRIDGE_SLOTS; slot++) {
        if (usb_slot_present(slot)) {
            any_usb = true;
            if (!ble_slot_connected(slot)) {
                all_connected = false;
            }
        }
    }
    if (!any_usb) {
        led_set(BRIGHTNESS, 0, 0);
    } else if (!all_connected) {
        led_set(BRIGHTNESS, BRIGHTNESS / 2, 0);
    } else {
        led_set(0, BRIGHTNESS, 0);
    }
}

static void led_flash_white(int times)
{
    for (int i = 0; i < times; i++) {
        led_set(BRIGHTNESS, BRIGHTNESS, BRIGHTNESS);
        vTaskDelay(pdMS_TO_TICKS(150));
        led_set(0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}

static void status_task(void *arg)
{
    (void)arg;
    int held_ms = 0;
    bool forgot = false;
    int tick = 0;
    bool was_window = false;
    for (;;) {
        bool pressed = gpio_get_level(CONFIG_BRIDGE_BUTTON_GPIO) == 0;
        if (pressed) {
            held_ms += POLL_MS;
            if (held_ms >= FORGET_HOLD_MS && !forgot) {
                forgot = true;
                s_window_until_us = 0;
                ble_side_forget_bonds();
                ESP_LOGW(TAG, "alle Kopplungen geloescht");
                led_flash_white(3);
                s_dirty = true;
            }
        } else {
            if (held_ms > 0 && held_ms < 2000) {
                if (status_pairing_window()) {
                    s_window_until_us = 0;
                    ESP_LOGI(TAG, "Kopplungsfenster geschlossen");
                } else {
                    s_window_until_us = esp_timer_get_time()
                        + (int64_t)CONFIG_BRIDGE_PAIRING_WINDOW_S * 1000000;
                    ESP_LOGI(TAG, "Kopplungsfenster fuer %d s offen", CONFIG_BRIDGE_PAIRING_WINDOW_S);
                }
                s_dirty = true;
            }
            held_ms = 0;
            forgot = false;
        }

        bool window = status_pairing_window();
        if (window != was_window) {
            was_window = window;
            s_dirty = true;
            if (!window) {
                ESP_LOGI(TAG, "Kopplungsfenster zu");
            }
        }
        tick++;
        /* im Kopplungsfenster alle 500 ms umschalten, sonst nur bei Aenderung */
        if (window && tick % (500 / POLL_MS) == 0) {
            s_dirty = true;
        }
        if (s_dirty) {
            s_dirty = false;
            led_show_state((tick / (500 / POLL_MS)) % 2 == 0);
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

void status_start(void)
{
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << CONFIG_BRIDGE_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));

    if (CONFIG_BRIDGE_LED_GPIO >= 0) {
        led_strip_config_t strip = {
            .strip_gpio_num = CONFIG_BRIDGE_LED_GPIO,
            .max_leds = 1,
        };
        led_strip_rmt_config_t rmt = {
            .resolution_hz = 10 * 1000 * 1000,
        };
        if (led_strip_new_rmt_device(&strip, &rmt, &s_led) != ESP_OK) {
            ESP_LOGW(TAG, "keine Status-LED an GPIO %d", CONFIG_BRIDGE_LED_GPIO);
            s_led = NULL;
        }
    }
    xTaskCreate(status_task, "status", 3072, NULL, 3, NULL);
}
