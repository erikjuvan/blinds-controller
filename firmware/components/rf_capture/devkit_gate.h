#ifndef IOHC_DEVKIT_GATE_H
#define IOHC_DEVKIT_GATE_H

#include <stdbool.h>
#include <stdint.h>

// 512 RMT words hold about 26.7 ms of alternating 38.4 kbit/s data.
// Leave space for polling jitter and avoid cutting a normal 21 ms repeat.
enum { RF_HOLD_US = 2000, RF_WINDOW_US = 24000 };
typedef enum { RF_IDLE, RF_CARRIER_LOST, RF_WINDOW, RF_CAPACITY } rf_end_t;

typedef struct {
    int64_t start_us;
    int64_t low_since_us;
    rf_end_t end;
} rf_gate_t;

static inline rf_end_t rf_gate_poll(rf_gate_t *gate, int64_t now, bool high)
{
    if (gate->end != RF_IDLE) return gate->end;
    if (high) gate->low_since_us = 0;
    else if (!gate->low_since_us) gate->low_since_us = now;
    if (now - gate->start_us >= RF_WINDOW_US) gate->end = RF_WINDOW;
    else if (!high && now - gate->low_since_us >= RF_HOLD_US) gate->end = RF_CARRIER_LOST;
    return gate->end;
}
#endif
