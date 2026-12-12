#pragma once

#include "esp_err.h"
#include "iohc_cc1101.h"

/* Owns an ESP32-C3 RMT TX/RX pair and the supplied radio exclusively. GDO0
 * connects to tx_pin, GDO2 to rx_pin. Opening configures RX only. */
esp_err_t iohc_esp_radio_open(cc1101_t *chip, const cc1101_tuning_t *tuning, uint8_t pa_setting,
                              int tx_pin, int rx_pin, iohc_cc1101_t **radio);
/* Diagnostic capture uses the exchange receiver without allocating a TX channel. */
esp_err_t iohc_esp_radio_open_passive(cc1101_t *chip, const cc1101_tuning_t *tuning,
                                      int gdo0_pin, int rx_pin, bool split, iohc_cc1101_t **radio);
esp_err_t iohc_esp_radio_close(void);

enum { IOHC_TRACE_ARMS = 32, IOHC_TRACE_WORDS = 4096 };

typedef struct {
    uint64_t armed_us, ready_us;
    size_t reported, saved, offset;
    uint32_t burst;
    bool final, gap;
} iohc_rx_trace_arm_t;

typedef struct {
    uint64_t tx_end_us, first_arm_us;
    unsigned completed, empty, partial, gaps;
    size_t used;
    iohc_rx_trace_arm_t arms[IOHC_TRACE_ARMS];
    uint32_t words[IOHC_TRACE_WORDS];
} iohc_rx_trace_t;

/* The caller supplies bounded storage and emits it after the exchange. NULL detaches it. */
void iohc_esp_rx_trace(iohc_rx_trace_t *trace);
