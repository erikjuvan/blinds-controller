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
    return 0;
}
