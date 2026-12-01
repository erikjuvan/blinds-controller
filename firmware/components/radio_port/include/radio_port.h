#ifndef IOHC_RADIO_PORT_H
#define IOHC_RADIO_PORT_H
#include "cc1101.h"

/* Configure the one manual-CS SPI adapter and return its portable bus interface. */
cc1101_bus_t radio_port(int sclk, int miso, int mosi, int cs);

#endif
