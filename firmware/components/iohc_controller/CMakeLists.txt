idf_component_register(SRCS "frame.c" "exchange.c" "aes_esp.c" "store_esp.c"
                            "radio.c" "radio_esp.c"
                       INCLUDE_DIRS "include"
                       REQUIRES cc1101
                       PRIV_REQUIRES bootloader_support esp_hw_support mbedtls nvs_flash esp_driver_rmt esp_driver_gpio esp_timer)
