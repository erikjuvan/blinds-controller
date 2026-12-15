#include "bench_command.h"

#include <assert.h>
#include <stddef.h>

int main(void)
{
    uint8_t pa = 0xff;
    assert(bench_discover_parse("bench discover 0x00", &pa) && pa == 0);
    assert(bench_discover_parse("bench discover 0xaB", &pa) && pa == 0xab);
    assert(bench_discover_parse("bench discover 0xFF", &pa) && pa == 0xff);
    const char *invalid[] = {
        "", "bench", "bench discover", "bench discover 0x6", "bench discover 0x600",
        "bench discover 0xG0", "bench discover 0x+1", "bench discover 0x00 ",
        "bench discover 0x00\nbench discover 0x01", "bench enrol 0x00",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        assert(!bench_discover_parse(invalid[i], &pa) && pa == 0xff);
    }
    assert(bench_trace_parse("bench trace 0x50", &pa) && pa == 0x50);
    assert(!bench_trace_parse("bench trace 0x50 123456", &pa));
    assert(!bench_discover_parse("bench trace 0x50", &pa));
    uint8_t node[3] = {0};
    uint32_t reply_hz = 1;
    bool confirm = true;
    assert(bench_pair_parse("bench pair 0x50 1234aB", &pa, node, &reply_hz, &confirm));
    assert(pa == 0x50 && node[0] == 0x12 && node[1] == 0x34 && node[2] == 0xab && !reply_hz);
    assert(!confirm);
    assert(bench_pair_parse("bench pair 0x50 1234aB 1", &pa, node, &reply_hz, &confirm));
    assert(reply_hz == 868250000 && !confirm);
    assert(bench_pair_parse("bench pair 0x50 1234aB 2", &pa, node, &reply_hz, &confirm));
    assert(reply_hz == 868950000 && !confirm);
    assert(bench_pair_parse("bench pair 0x50 1234aB 3", &pa, node, &reply_hz, &confirm));
    assert(reply_hz == 869850000 && !confirm);
    assert(bench_pair_parse("bench pair 0x50 1234aB confirm", &pa, node, &reply_hz, &confirm));
    assert(!reply_hz && confirm);
    assert(bench_pair_parse("bench pair 0x50 1234aB 3 confirm", &pa, node, &reply_hz, &confirm));
    assert(reply_hz == 869850000 && confirm);
    const char *bad_pair[] = {"", "bench pair", "bench pair 0x50",
        "bench pair 0x50 00003b", "bench pair 0x50 ffffff", "bench pair 0xgg 123456",
        "bench pair 0x50 12345", "bench pair 0x50 12345g", "bench pair 0x50 123456 ",
        "bench pair 0x50 123456\nbench pair 0x50 123456", "bench pair 0x50 123456 0",
        "bench pair 0x50 123456 4", "bench pair 0x50 123456\n3", "bench pair 0x50 123456 3 ",
        "bench pair 0x50 123456 3confirm", "bench pair 0x50 123456 confirm 3"};
    for (size_t i = 0; i < sizeof(bad_pair) / sizeof(*bad_pair); ++i) {
        assert(!bench_pair_parse(bad_pair[i], &pa, node, &reply_hz, &confirm));
        assert(pa == 0x50 && node[0] == 0x12 && node[1] == 0x34 && node[2] == 0xab);
        assert(reply_hz == 869850000 && confirm);
    }
    bench_scan_t scan = {0};
    assert(scan_channels("other", 868950000, &scan) && scan.count == 2);
    assert(scan.channels[0] == 869850000 && scan.channels[1] == 868250000);
    assert(!scan.pa && !scan.preamble);
    assert(!bench_scan_parse("capture scan", 868950000, &scan));
    assert(!bench_discover_parse("capture scan", &pa));
    const uint32_t tx = 868950000;
    assert(bench_scan_parse("bench scan 0x50 48 other", tx, &scan));
    assert(scan.pa == 0x50 && scan.preamble == 48 && scan.count == 2);
    assert(scan.channels[0] == 869850000 && scan.channels[1] == 868250000);
    assert(bench_scan_parse("bench scan 0xab 512 all", tx, &scan));
    assert(scan.count == 3 && scan.channels[2] == tx);
    assert(bench_scan_parse("bench scan 0x00 4 same", tx, &scan));
    assert(scan.count == 1 && scan.channels[0] == tx);
    assert(bench_scan_parse("bench scan 0xFF 32 1", tx, &scan));
    assert(scan.channels[0] == 868250000 && scan.count == 1);
    assert(!bench_scan_parse("bench scan 0x50 32 all", 868995000, &scan));
    const char *bad[] = {"bench scan 0x50 513 all", "bench scan 0x50 0 same",
        "bench scan 0x50 48 4", "bench scan 0x50 48 other extra", "bench scan 0x50 48",
        "bench scan 0xgg 48 all", "bench scan 0x50 48 all\nbench discover 0x50"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i)
        assert(!bench_scan_parse(bad[i], tx, &scan));
    assert(!bench_dwell_done(4999, -1) && bench_dwell_done(5000, -1));
    assert(!bench_dwell_done(6000, 5000) && bench_dwell_done(13000, 5000));
    assert(bench_dwell_done(35000, 35000));
    iohc_oneway_action_t action;
    unsigned channel;
    assert(bench_oneway_parse("up 0x50", &action, &pa, &channel));
    assert(action == IOHC_1W_UP && pa == 0x50 && channel == 5);
    assert(bench_oneway_parse("prog 0x50 1", &action, &pa, &channel));
    assert(action == IOHC_1W_PROGRAM && channel == 1);
    assert(bench_oneway_parse("tilt-close 0xAb 5", &action, &pa, &channel));
    assert(action == IOHC_1W_TILT_CLOSE && pa == 0xab && channel == 5);
    const char *invalid_oneway[] = {
        "", "up", "up0x50", "up 0x50 ", "up 0x50 0", "up 0x50 6",
        "up 0x50 01", "up 0x50 55", "up 0xgg 1", "up 0x50 1 5",
        "up 0x50 5 ", "up 0x50  5", "upward 0x50 1", "stop 0x5",
    };
    for (size_t i = 0; i < sizeof(invalid_oneway) / sizeof(*invalid_oneway); ++i) {
        assert(!bench_oneway_parse(invalid_oneway[i], &action, &pa, &channel));
        assert(action == IOHC_1W_TILT_CLOSE && pa == 0xab && channel == 5);
    }
    assert(!bench_oneway_parse("open-window 0x50", &action, &pa, &channel));
    assert(!bench_oneway_parse("open-window 0x50 6", &action, &pa, &channel));
    assert(bench_oneway_parse("open-window 0x50 1", &action, &pa, &channel));
    assert(action == IOHC_1W_OPEN_WINDOW && pa == 0x50 && channel == 1);
    assert(bench_oneway_channel("", &channel) && channel == 5);
    assert(bench_oneway_channel(" 1", &channel) && channel == 1);
    assert(!bench_oneway_channel(" ", &channel));
    assert(!bench_oneway_channel(" 6", &channel));
    return 0;
}
