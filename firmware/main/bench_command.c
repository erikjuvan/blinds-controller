#include "bench_command.h"

#include <string.h>

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

bool bench_discover_parse(const char *command, uint8_t *pa_byte)
{
    static const char prefix[] = "bench discover 0x";
    const size_t offset = sizeof(prefix) - 1;
    if (strlen(command) != offset + 2 || memcmp(command, prefix, offset)) {
        return false;
    }
    const int high = hex_value(command[offset]);
    const int low = hex_value(command[offset + 1]);
    if (high < 0 || low < 0) {
        return false;
    }
    *pa_byte = (uint8_t)(high * 16 + low);
    return true;
}
