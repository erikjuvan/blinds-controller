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
    return 0;
}
