#pragma once

#include "esp_err.h"

/* Call after initializing the command queue. The access key must outlive the server. */
esp_err_t iohc_http_status_start(const char *access_key);
