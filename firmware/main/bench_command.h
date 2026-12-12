#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The explicit PA byte has no software default. */
bool bench_trace_parse(const char *command, uint8_t *pa_byte);
bool bench_discover_parse(const char *command, uint8_t *pa_byte);
bool bench_pair_parse(const char *command, uint8_t *pa_byte, uint8_t target[3]);

typedef struct {
    uint8_t pa;
    unsigned preamble, count;
    uint32_t channels[3];
} bench_scan_t;

/* Explicit scan command. Attempts are controlled by the host, one probe per command. */
bool bench_scan_parse(const char *command, uint32_t request_hz, bench_scan_t *scan);
bool scan_channels(const char *mode, uint32_t request_hz, bench_scan_t *scan);
bool bench_dwell_done(int64_t elapsed_us, int64_t last_carrier_us);
