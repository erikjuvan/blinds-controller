#include "bench_command.h"

#include <string.h>

static const uint32_t channels[] = {868250000, 868950000, 869850000};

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

static bool parse_pa(const char *command, const char *prefix, uint8_t *pa_byte)
{
    const size_t offset = strlen(prefix);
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

bool bench_discover_parse(const char *command, uint8_t *pa_byte)
{
    return parse_pa(command, "bench discover 0x", pa_byte);
}

bool bench_trace_parse(const char *command, uint8_t *pa_byte)
{
    return parse_pa(command, "bench trace 0x", pa_byte);
}

bool bench_pair_parse(const char *command, uint8_t *pa_byte, uint8_t target[3],
                      uint32_t *reply_hz, bool *confirm_discovery)
{
    static const char prefix[] = "bench pair 0x";
    const size_t offset = sizeof(prefix) - 1;
    if (strlen(command) < offset + 9 || memcmp(command, prefix, offset)) return false;
    const char *p = command + offset;
    if (p[2] != ' ') return false;
    const char *suffix = p + 9;
    uint32_t frequency = 0;
    if (suffix[0] == ' ' && suffix[1] >= '1' && suffix[1] <= '3') {
        frequency = channels[suffix[1] - '1'];
        suffix += 2;
    }
    const bool confirm = strcmp(suffix, " confirm") == 0;
    if (*suffix && !confirm) return false;
    const int high = hex_value(p[0]), low = hex_value(p[1]);
    if (high < 0 || low < 0) return false;
    uint8_t node[3];
    for (unsigned i = 0; i < 3; ++i) {
        const int hi = hex_value(p[3 + i * 2]), lo = hex_value(p[4 + i * 2]);
        if (hi < 0 || lo < 0) return false;
        node[i] = (uint8_t)(hi * 16 + lo);
    }
    if ((!node[0] && !node[1]) || (node[0] == 255 && node[1] == 255 && node[2] == 255)) {
        return false;
    }
    *pa_byte = (uint8_t)(high * 16 + low);
    memcpy(target, node, sizeof(node));
    *reply_hz = frequency;
    *confirm_discovery = confirm;
    return true;
}

bool bench_scan_parse(const char *command, uint32_t request_hz, bench_scan_t *scan)
{
    static const char prefix[] = "bench scan 0x";
    if (strncmp(command, prefix, sizeof(prefix) - 1)) return false;
    const char *p = command + sizeof(prefix) - 1;
    if (strlen(p) < 6 || p[2] != ' ') return false;
    int high = hex_value(p[0]), low = hex_value(p[1]);
    if (high < 0 || low < 0) return false;
    bench_scan_t plan = {.pa = (uint8_t)(high * 16 + low)};
    p += 3;
    while (*p >= '0' && *p <= '9') {
        plan.preamble = 10 * plan.preamble + (unsigned)(*p++ - '0');
        if (plan.preamble > 512) return false;
    }
    if (plan.preamble < 4 || *p++ != ' ') return false;
    if (!scan_channels(p, request_hz, &plan)) return false;
    *scan = plan;
    return true;
}

bool scan_channels(const char *p, uint32_t request_hz, bench_scan_t *scan)
{
    bench_scan_t plan = {0};
    unsigned tx = 0;
    while (tx < 3 && channels[tx] != request_hz) ++tx;
    if (tx == 3) return false;
    if (!strcmp(p, "same")) {
        plan.channels[plan.count++] = request_hz;
    } else if (!strcmp(p, "other") || !strcmp(p, "all")) {
        plan.count = !strcmp(p, "all") ? 3 : 2;
        for (unsigned i = 0; i < plan.count; ++i)
            plan.channels[i] = channels[(tx + 1 + i) % 3];
    } else if (*p >= '1' && *p <= '3' && !p[1]) {
        plan.channels[plan.count++] = channels[*p - '1'];
    } else {
        return false;
    }
    scan->count = plan.count;
    memcpy(scan->channels, plan.channels, sizeof(plan.channels));
    return true;
}

bool bench_dwell_done(int64_t elapsed_us, int64_t last_carrier_us)
{
    /* Allow the 48-word RMT buffer to publish the tail after carrier falls. */
    return elapsed_us >= 35000 || (elapsed_us >= 5000 &&
           (last_carrier_us < 0 || elapsed_us - last_carrier_us >= 8000));
}

bool bench_oneway_channel(const char *suffix, unsigned *channel)
{
    if (!*suffix) {
        *channel = IOHC_ONEWAY_LEGACY_CHANNEL;
        return true;
    }
    if (suffix[0] != ' ' || suffix[1] < '0' + IOHC_ONEWAY_FIRST_CHANNEL ||
        suffix[1] > '0' + IOHC_ONEWAY_LAST_CHANNEL || suffix[2]) return false;
    *channel = (unsigned)(suffix[1] - '0');
    return true;
}

bool bench_oneway_parse(const char *command, iohc_oneway_action_t *action,
                        uint8_t *pa_byte, unsigned *channel)
{
    static const struct {
        const char *name;
        iohc_oneway_action_t action;
    } actions[] = {
        {"up", IOHC_1W_UP}, {"down", IOHC_1W_DOWN}, {"stop", IOHC_1W_STOP},
        {"tilt-open", IOHC_1W_TILT_OPEN}, {"tilt-close", IOHC_1W_TILT_CLOSE},
        {"prog", IOHC_1W_PROGRAM}, {"open-window", IOHC_1W_OPEN_WINDOW},
    };
    const char *power = strchr(command, ' ');
    if (!power || strlen(power) < 5 || memcmp(power, " 0x", 3)) return false;
    const int high = hex_value(power[3]);
    const int low = hex_value(power[4]);
    unsigned selected;
    if (high < 0 || low < 0 || !bench_oneway_channel(power + 5, &selected)) return false;
    const size_t action_length = (size_t)(power - command);
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        if (strlen(actions[i].name) == action_length && !memcmp(command, actions[i].name, action_length)) {
            if (actions[i].action == IOHC_1W_OPEN_WINDOW && !power[5]) return false;
            *action = actions[i].action;
            *pa_byte = (uint8_t)(high * 16 + low);
            *channel = selected;
            return true;
        }
    }
    return false;
}
