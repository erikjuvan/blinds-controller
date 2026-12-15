#pragma once

#include <stddef.h>

#include "command_execution.h"

enum { IOHC_SYSTEM_JSON_SIZE = 512 };

/* Write an object shared by USB and HTTP diagnostics. */
bool iohc_system_diagnostics_json(char *buffer, size_t size, const iohc_command_timing_t *timing);
