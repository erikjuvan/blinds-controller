#pragma once

#include "esp_err.h"
#include "iohc_cc1101.h"

/* Owns an ESP32-C3 RMT TX/RX pair and the supplied radio exclusively. GDO0
 * connects to tx_pin, GDO2 to rx_pin. Opening configures RX only. */
esp_err_t iohc_esp_radio_open(cc1101_t *chip, const cc1101_tuning_t *tuning, uint8_t pa_setting,
                              int tx_pin, int rx_pin, iohc_cc1101_t **radio);
esp_err_t iohc_esp_radio_close(void);
