#pragma once

#include "cc1101.h"
#include "iohc_controller.h"

enum {
    IOHC_RADIO_TICK_HZ = 1000000,
    IOHC_RADIO_MAX_SYMBOLS = IOHC_MAX_PREAMBLE_BYTES * 8 + (IOHC_MAX_FRAME + 2) * 10,
    IOHC_RADIO_MAX_WORDS = (IOHC_RADIO_MAX_SYMBOLS + 1) / 2,
};

typedef enum {
    IOHC_CAPTURE_READY, /* Final chunk of an arm. */
    IOHC_CAPTURE_MORE,  /* A chunk from an arm that is still receiving. */
    IOHC_CAPTURE_TIMEOUT,
    IOHC_CAPTURE_ERROR,
} iohc_capture_result_t;

typedef struct {
    void *context;
    uint64_t (*now_us)(void *context);
    bool (*waveform)(void *context, const uint32_t *words, size_t count, uint64_t deadline);
    bool (*arm_rx)(void *context);
    /* Read one chunk. Words remain valid until the next capture, arm or cancel.
     * Set discontinuity when preceding words in this arm were lost. */
    iohc_capture_result_t (*capture)(void *context, uint64_t deadline,
                                    const void **words, size_t *count, bool *discontinuity);
    bool (*cancel_rx)(void *context);
    /* Stop waveform generation and release the GDO0 drive before a reset. */
    void (*release_tx)(void *context);
} iohc_radio_io_t;

typedef struct {
    cc1101_t *chip;
    cc1101_tuning_t tuning;
    iohc_radio_io_t io;
    uint8_t packed[(IOHC_RADIO_MAX_SYMBOLS + 7) / 8];
    uint32_t waveform[IOHC_RADIO_MAX_WORDS];
    bool ready;
} iohc_cc1101_t;

typedef enum {
    IOHC_SEND_OK,
    IOHC_SEND_EXPIRED,
    IOHC_SEND_DENIED,
    IOHC_SEND_FAULT,
} iohc_send_result_t;

enum { IOHC_EXCHANGE_DIAG_STAGES = 8 };

typedef struct {
    uint8_t tx_command, accepted_command;
    iohc_phase_t phase;
    iohc_send_result_t tx_result;
    iohc_reply_t acceptance;
    bool rx_armed, confirm_timed_out;
    uint32_t tx_frequency_hz, rx_frequency_hz;
    uint64_t rx_after_tx_us, accepted_after_tx_us;
    uint32_t chunks, partial, empty, gaps;
    uint32_t valid_candidates, addressed_candidates, discovery_candidates;
} iohc_exchange_stage_t;

/* Optional metadata only. No raw frames or credential material is retained. */
typedef struct {
    size_t count;
    unsigned omitted;
    iohc_exchange_stage_t stages[IOHC_EXCHANGE_DIAG_STAGES];
} iohc_exchange_diagnostics_t;

typedef struct {
    /* NULL keeps the original channel. Follow-up requests use the reply channel. */
    const cc1101_tuning_t *reply_tuning;
    size_t initial_preamble_bytes;
    size_t continuation_preamble_bytes;
    uint64_t deadline_us;
    iohc_exchange_diagnostics_t *diagnostics;
    /* A nonzero wait allows key initiation after this much silence following 0x2C. */
    uint32_t discovery_confirm_wait_us;
} iohc_radio_exchange_t;

typedef enum {
    IOHC_RADIO_DISCOVERY_REPLY,
    IOHC_RADIO_ENROLLED,
    IOHC_RADIO_EXECUTE_REPLY,
    IOHC_RADIO_REFUSED,
    IOHC_RADIO_TIMEOUT,
    IOHC_RADIO_TX_DENIED,
    IOHC_RADIO_IO_ERROR,
    IOHC_RADIO_CRYPTO_ERROR,
    IOHC_RADIO_INVALID,
    IOHC_RADIO_PROBE_SENT,
} iohc_radio_result_t;

/* Decode a CRC-valid frame whose sync or data straddles the previous callback.
 * Initialize bits to zero for a fresh diagnostic. This function only reads RX data. */
bool iohc_cc1101_passive_split(iohc_cc1101_t *radio, const void *words, size_t count,
                               bool final, bool discontinuity, size_t *bits,
                               iohc_wire_frame_t *frame);

/* One broadcast for a separate diagnostic recorder. On success the radio is IDLE.
 * The owner must close the adapter and restore diagnostic RX on every outcome. */
iohc_radio_result_t iohc_cc1101_probe(iohc_cc1101_t *radio, const uint8_t own[3],
                                     size_t preamble, uint64_t deadline);

/* Send one prepared 1W frame and return the radio to RX for the next copy. */
iohc_send_result_t iohc_cc1101_send_oneway(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame,
                                           uint64_t deadline);

/* Prepare the CC1101 in RX with GDO0 high-impedance and GDO2 carrying data.
 * The MCU's GDO0 pin must be an input until this call succeeds. The caller
 * supplies the PA table setting for the particular module and frequency. */
bool iohc_cc1101_open(iohc_cc1101_t *radio, cc1101_t *chip, const cc1101_tuning_t *tuning,
                      uint8_t pa_setting);

/* Transmit one discovery request and return the first eligible reply for caller
 * review. This operation never sends a pairing follow-up. */
iohc_radio_result_t iohc_cc1101_discover(iohc_cc1101_t *radio, const uint8_t own[IOHC_NODE_SIZE],
                                         const iohc_radio_exchange_t *plan,
                                         iohc_wire_frame_t *reply);

/* Explicit transmission entry point. The caller owns hardware and serialized
 * access and must have authorized this operation. On a terminal protocol result,
 * reply contains the motor's frame. On other outcomes it is left unchanged. */
iohc_radio_result_t iohc_cc1101_exchange(iohc_cc1101_t *radio, iohc_controller_t *controller,
                                         const iohc_wire_frame_t *initial,
                                         const iohc_radio_exchange_t *plan,
                                         iohc_wire_frame_t *reply);
