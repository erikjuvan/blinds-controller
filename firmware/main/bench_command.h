#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "iohc_controller.h"

/* The explicit PA byte has no software default. */
bool bench_trace_parse(const char *command, uint8_t *pa_byte);
bool bench_discover_parse(const char *command, uint8_t *pa_byte);
/* A missing reply channel is reported as zero Hz. */
bool bench_pair_parse(const char *command, uint8_t *pa_byte, uint8_t target[3],
                      uint32_t *reply_hz, bool *confirm_discovery);

typedef struct {
    uint8_t pa;
    unsigned preamble, count;
    uint32_t channels[3];
} bench_scan_t;

/* Explicit scan command. Attempts are controlled by the host, one probe per command. */
bool bench_scan_parse(const char *command, uint32_t request_hz, bench_scan_t *scan);
bool scan_channels(const char *mode, uint32_t request_hz, bench_scan_t *scan);
bool bench_dwell_done(int64_t elapsed_us, int64_t last_carrier_us);

/* An omitted channel selects the original blind 5 controller. */
bool bench_oneway_channel(const char *suffix, unsigned *channel);
bool bench_oneway_parse(const char *command, iohc_oneway_action_t *action,
                        uint8_t *pa_byte, unsigned *channel);
