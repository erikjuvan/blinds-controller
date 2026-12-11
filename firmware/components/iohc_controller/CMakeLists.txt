idf_component_register(SRCS "frame.c" "exchange.c" "aes_esp.c" "store_esp.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES mbedtls nvs_flash)
