#pragma once

#include "esp_err.h"
#include "iohc_controller.h"

/* Set from the application task after the RF subsystem starts. */
void iohc_store_use_rf_entropy(void);

/* Seed the identity generator from the SAR ADC before starting Wi-Fi. */
esp_err_t iohc_store_seed_identity_rng(void);

/* Call after initializing NVS. A missing record returns ESP_ERR_NVS_NOT_FOUND. */
esp_err_t iohc_load_enrollment(iohc_controller_t *controller);

/* Store the controller identity, target, key and receiver power flag atomically
 * as one NVS blob. The caller decides when a completed pairing may be saved. */
esp_err_t iohc_save_enrollment(const iohc_controller_t *controller);

/* Prepare and persist a key before any RF. A retry of the same target reuses it.
 * A pending or confirmed record for a different identity or target is an error. */
esp_err_t iohc_prepare_enrollment(iohc_controller_t *controller, const uint8_t own[3],
                                  const uint8_t target[3]);

typedef struct {
    uint8_t own[IOHC_NODE_SIZE];
    uint8_t key[IOHC_KEY_SIZE];
    uint16_t sequence;
} iohc_oneway_identity_t;

/* Read the last reserved counter. An empty channel returns ESP_ERR_NOT_FOUND. */
esp_err_t iohc_load_oneway(unsigned channel, iohc_oneway_identity_t *identity);

/* Reserve one or two consecutive counters durably before any RF. */
esp_err_t iohc_reserve_oneway(unsigned channel, bool programming, iohc_oneway_identity_t *identity);
