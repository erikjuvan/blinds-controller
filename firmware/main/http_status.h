#pragma once

#include "esp_err.h"

/* Call after initializing the command queue and starting the Wi-Fi station. */
esp_err_t iohc_http_status_start(void);
