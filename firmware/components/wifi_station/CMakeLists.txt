idf_component_register(SRCS "wifi_station.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_netif
                       PRIV_REQUIRES esp_event esp_timer esp_wifi nvs_flash)
