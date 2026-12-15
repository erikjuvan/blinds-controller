#pragma once

#include "esp_err.h"
#include "esp_netif_ip_addr.h"

/* Start once, from the application task. Blank credentials leave Wi-Fi disabled. */
esp_err_t iohc_wifi_station_start(const char *ssid, const char *password);

/* Zero until DHCP provides an address, and after the link drops. */
esp_ip4_addr_t iohc_wifi_station_ipv4(void);
const char *iohc_wifi_station_power_save(void);
