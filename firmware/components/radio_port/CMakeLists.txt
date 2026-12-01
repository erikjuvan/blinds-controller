idf_component_register(SRCS "radio_port.c" INCLUDE_DIRS "include"
                       REQUIRES cc1101 esp_driver_gpio esp_driver_spi esp_timer)
