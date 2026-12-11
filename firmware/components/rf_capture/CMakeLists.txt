if(IDF_TARGET STREQUAL "esp32")
    set(counter_driver esp_driver_pcnt)
endif()
idf_component_register(SRCS "rf_capture.c" INCLUDE_DIRS "include"
                       REQUIRES esp_driver_rmt esp_timer esp_driver_gpio ${counter_driver})
