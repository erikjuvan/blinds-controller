#pragma once

#include "esp_err.h"
#include "iohc_controller.h"

/* Call after initializing NVS. A missing record returns ESP_ERR_NVS_NOT_FOUND. */
esp_err_t iohc_load_enrollment(iohc_controller_t *controller);

/* Store the controller identity, target, key and receiver power flag atomically
 * as one NVS blob. The caller decides when a completed pairing may be saved. */
esp_err_t iohc_save_enrollment(const iohc_controller_t *controller);
