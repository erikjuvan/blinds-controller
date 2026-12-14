#pragma once

#include "iohc_cc1101.h"

/* Borrow the diagnostic radio state owned by the application task. */
typedef struct {
    cc1101_t *radio;
    const cc1101_settings_t *requested;
    const cc1101_tuning_t *tuning;
    uint32_t *config_id;
    bool *radio_ready;
    bool *capture_ready;
    const bool *capture_stopping;
    int data_pin;
    int carrier_pin;
} iohc_oneway_service_t;

typedef struct {
    iohc_oneway_action_t action;
    unsigned channel;
    uint8_t pa;
} iohc_oneway_request_t;

typedef enum {
    IOHC_ONEWAY_COMPLETE,
    IOHC_ONEWAY_RADIO_UNAVAILABLE,
    IOHC_ONEWAY_CAPTURE_UNAVAILABLE,
    IOHC_ONEWAY_REQUEST_UNAVAILABLE,
    IOHC_ONEWAY_RESTORE_FAILED,
} iohc_oneway_outcome_t;

typedef struct {
    iohc_oneway_outcome_t outcome;
    iohc_send_result_t send_result;
    uint8_t source[IOHC_NODE_SIZE];
    uint16_t last_reserved_sequence;
    unsigned copies_sent;
} iohc_oneway_result_t;

/* Call both operations from the task that owns the radio and capture state. */
bool iohc_restore_diagnostic_rx(const iohc_oneway_service_t *service, bool released);
iohc_oneway_result_t iohc_oneway_execute(const iohc_oneway_service_t *service,
                                         const iohc_oneway_request_t *request);
