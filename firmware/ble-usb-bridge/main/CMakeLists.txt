idf_component_register(
    SRCS "main.c" "usb_side.c" "ble_side.c" "status.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bt nvs_flash esp_driver_gpio
)
