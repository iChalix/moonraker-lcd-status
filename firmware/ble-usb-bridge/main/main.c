/*
 * BLE-USB-Bruecke fuer ESP32-S3.
 *
 * Ein Dienst am Raspberry Pi (moonraker-lcd, blv-neopixel) verbindet sich per
 * Bluetooth Low Energy mit dem S3; der S3 reicht die Bytes an einen Arduino
 * mit CH340 weiter, der an seinem USB-Host haengt - direkt oder ueber einen Hub.
 * Damit haengt am Pi kein Kabel mehr zum Arduino.
 */
#include "bridge.h"

#include "esp_log.h"
#include "nvs_flash.h"

static const char *TAG = "bridge";

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_LOGI(TAG, "BLE-USB-Bruecke startet");
    status_start();
    usb_side_start();
    ble_side_start();
}
