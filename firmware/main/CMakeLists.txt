idf_component_register(SRCS "main.c"
                       REQUIRES cc1101 radio_port rf_capture host_transport esp_app_format
                                esp_driver_gpio esp_timer)
