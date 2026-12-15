#pragma once

#include "oneway_service.h"
#include "esp_err.h"

typedef enum {
    IOHC_COMMAND_STATUS,
    IOHC_COMMAND_CHANNELS,
    IOHC_COMMAND_DIAGNOSTICS,
    IOHC_COMMAND_ONEWAY,
} iohc_command_type_t;

typedef struct {
    iohc_command_type_t type;
    union {
        unsigned status_channel;
        iohc_oneway_request_t oneway;
    };
} iohc_command_t;

typedef struct {
    esp_err_t error;
    bool has_identity;
    uint8_t source[IOHC_NODE_SIZE];
    uint16_t last_reserved_sequence;
} iohc_command_status_t;

enum { IOHC_COMMAND_CHANNEL_COUNT = IOHC_ONEWAY_LAST_CHANNEL - IOHC_ONEWAY_FIRST_CHANNEL + 1 };

typedef struct {
    esp_err_t error;
    iohc_command_status_t channels[IOHC_COMMAND_CHANNEL_COUNT];
} iohc_command_channels_t;

typedef struct {
    unsigned channel; /* Zero until the first one-way request is handled. */
    iohc_oneway_action_t action;
    int64_t queue_wait_us;
    int64_t radio_wake_us;
    int64_t rf_send_us;
} iohc_command_timing_t;

typedef struct {
    bool radio_available;
    cc1101_standby_t standby;
    uint8_t marcstate;
    uint32_t frequency_hz;
    bool rssi_available;
    int rssi_half_dbm;
    bool capture_ready;
    bool capture_active;
    bool capture_draining;
    uint32_t capture_dropped;
    iohc_command_timing_t last_command;
} iohc_command_diagnostics_t;

typedef union {
    iohc_command_status_t status;
    iohc_command_channels_t channels;
    iohc_command_diagnostics_t diagnostics;
    iohc_oneway_result_t oneway;
} iohc_command_result_t;

/* These functions run on the application task. The optional key is USB-only. */
iohc_command_status_t iohc_command_read_status(unsigned channel, uint8_t key[IOHC_KEY_SIZE]);
iohc_command_result_t iohc_command_execute(const iohc_oneway_service_t *service,
                                           const iohc_command_t *command);
iohc_command_timing_t iohc_command_last_timing(void);
void iohc_command_queue_init(void);
/* Returns true when a queued command was serviced. */
bool iohc_command_service_next(const iohc_oneway_service_t *service);

/* Runs on the application task. Copy the result before returning and keep this
 * callback nonblocking so it cannot stall USB or capture. */
typedef void (*iohc_command_complete_t)(void *context, const iohc_command_result_t *result);

/* Call after queue initialization. Copies the command and returns immediately.
 * A successful submission calls complete once. Keep context valid until then,
 * including if the requester disconnects. False means nothing was queued. */
bool iohc_command_submit(const iohc_command_t *command, iohc_command_complete_t complete,
                         void *context);
