#pragma once

#include <stddef.h>
#include <stdint.h>

static inline void encode_hex(char *output, const uint8_t *bytes, size_t length)
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < length; ++i) {
        output[2 * i] = hex[bytes[i] >> 4];
        output[2 * i + 1] = hex[bytes[i] & 15];
    }
    output[2 * length] = '\0';
}
