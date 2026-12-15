#ifndef IOHC_CC1101_H
#define IOHC_CC1101_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CC1101_CONFIG_COUNT = 0x2f, CC1101_STATUS_COUNT = 14 };

typedef enum {
    CC1101_2FSK = 0,
    CC1101_GFSK = 1,
    CC1101_OOK = 3,
} cc1101_modulation_t;

typedef struct {
    uint32_t frequency_hz;
    uint32_t bitrate;
    uint32_t deviation_hz;
    uint32_t bandwidth_hz;
    cc1101_modulation_t modulation;
} cc1101_settings_t;

typedef struct {
    uint8_t freq[3];
    uint8_t mdmcfg4, mdmcfg3, mdmcfg2, deviatn;
    cc1101_settings_t actual;
} cc1101_tuning_t;

/* Quantizes RF settings for the oscillator frequency. No I/O. */
bool cc1101_tune(uint32_t crystal_hz, const cc1101_settings_t *requested,
                 cc1101_tuning_t *tuning);

/* Driver calls are serialized by the caller. transfer owns CSn and SO-ready handling. */
typedef struct {
    void *context;
    bool (*transfer)(void *context, const uint8_t *tx, uint8_t *rx, size_t length);
    bool (*prepare_reset)(void *context);
    void (*delay_us)(void *context, unsigned us);
} cc1101_bus_t;

typedef enum {
    CC1101_STANDBY_NONE,
    CC1101_STANDBY_IDLE,
    CC1101_STANDBY_SLEEP,
} cc1101_standby_t;

static inline const char *cc1101_standby_name(cc1101_standby_t mode)
{
    switch (mode) {
    case CC1101_STANDBY_IDLE: return "idle";
    case CC1101_STANDBY_SLEEP: return "sleep";
    default: return NULL;
    }
}


typedef struct {
    cc1101_bus_t bus;
    uint32_t crystal_hz;
    uint8_t partnum, version;
    cc1101_standby_t standby;
} cc1101_t;

/* Resets and identifies a CC1101, then applies the supplied continuous RX settings. */
bool cc1101_start(cc1101_t *radio, const cc1101_tuning_t *tuning);
bool cc1101_apply(cc1101_t *radio, const cc1101_tuning_t *tuning);
/* Enter standby from RX, or wake a parked radio and verify RX before use. */
bool cc1101_park(cc1101_t *radio, cc1101_standby_t mode);
bool cc1101_wake_rx(cc1101_t *radio);
bool cc1101_state(cc1101_t *radio, uint8_t *state);
bool cc1101_rssi(cc1101_t *radio, int *half_dbm);
bool cc1101_dump(cc1101_t *radio, uint8_t config[CC1101_CONFIG_COUNT],
                 uint8_t status[CC1101_STATUS_COUNT]);

#endif
