if(IDF_TARGET STREQUAL "esp32")
    set(transport_driver esp_driver_uart)
elseif(IDF_TARGET STREQUAL "esp32c3")
    set(transport_driver esp_driver_usb_serial_jtag)
endif()
idf_component_register(SRCS "host_transport.c" INCLUDE_DIRS "include"
                       REQUIRES ${transport_driver})
