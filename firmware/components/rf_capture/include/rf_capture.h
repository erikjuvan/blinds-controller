#ifndef IOHC_RF_CAPTURE_H
#define IOHC_RF_CAPTURE_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "hal/rmt_types.h"

enum { RF_TICKS_HZ = 2000000, RF_BLOCK_SYMBOLS = 120 };

typedef struct {
    int64_t callback_us;
    uint32_t sequence, burst, dropped;
    unsigned count;
    bool final;
    rmt_symbol_word_t symbols[RF_BLOCK_SYMBOLS];
} rf_block_t;

typedef struct {
    uint32_t blocks, dropped, bursts, rearm_errors, stopped_arms, full_buffers;
} rf_statistics_t;

/* Init/start/stop/service/pop run from a single task. Callback owns capture production. */
esp_err_t rf_capture_init(int pin);
/* Release an inactive capture channel after its queue is drained. */
esp_err_t rf_capture_deinit(void);
esp_err_t rf_capture_start(void);
esp_err_t rf_capture_stop(void);
void rf_capture_service(void);
bool rf_capture_pop(rf_block_t *block);
bool rf_capture_pending(void);
bool rf_capture_active(void);
rf_statistics_t rf_capture_statistics(void);

#endif
