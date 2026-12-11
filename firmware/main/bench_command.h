#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The explicit PA byte has no software default. */
bool bench_discover_parse(const char *command, uint8_t *pa_byte);
