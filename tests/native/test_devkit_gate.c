#include <assert.h>
#include "devkit_gate.h"

int main(void)
{
    const int64_t start = INT64_C(9000000000);
    rf_gate_t g = {start, 0, RF_IDLE};
    assert(rf_gate_poll(&g, start + 5000, false) == RF_IDLE);
    assert(rf_gate_poll(&g, start + 6999, false) == RF_IDLE);
    assert(rf_gate_poll(&g, start + 7000, true) == RF_IDLE);
    assert(rf_gate_poll(&g, start + 9000, false) == RF_IDLE);
    assert(rf_gate_poll(&g, start + 11000, false) == RF_CARRIER_LOST);
    assert(rf_gate_poll(&g, start + 12000, true) == RF_CARRIER_LOST);
    rf_gate_t next = {start, 0, RF_IDLE};
    assert(rf_gate_poll(&next, start + 21307, true) == RF_IDLE);
    assert(rf_gate_poll(&next, start + 23999, false) == RF_IDLE);
    assert(rf_gate_poll(&next, start + 24000, true) == RF_WINDOW);
    return 0;
}
