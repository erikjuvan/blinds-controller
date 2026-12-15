#include "cc1101.h"

/* TI SWRS061I register map. No TX strobe, FIFO write, or arbitrary write API. */
enum {
    IOCFG2 = 0x00, IOCFG1, IOCFG0,
    FIFOTHR = 0x03, PKTCTRL1 = 0x07, PKTCTRL0, CHANNR = 0x0a, FSCTRL1, FSCTRL0, FREQ2,
    MDMCFG4 = 0x10, DEVIATN = 0x15, MCSM2, MCSM1, MCSM0,
    FOCCFG, BSCFG, AGCCTRL2, AGCCTRL1, AGCCTRL0,
    FREND1 = 0x21, FSCAL3 = 0x23, FSCAL2, FSCAL1, FSCAL0,
    TEST2 = 0x2c, TEST1, TEST0,
    SRES = 0x30, SRX = 0x34, SIDLE = 0x36, SPWD = 0x39,
    PARTNUM = 0x30, VERSION, RSSI = 0x34, MARCSTATE,
    READ = 0x80, BURST = 0x40, ADC_RETENTION = 0x40,
};

static bool read_register(cc1101_t *radio, uint8_t address, uint8_t *value)
{
    uint8_t tx[] = {address | READ | (address >= PARTNUM ? BURST : 0), 0};
    uint8_t rx[sizeof(tx)];
    if (!radio->bus.transfer(radio->bus.context, tx, rx, sizeof(tx))) {
        return false;
    }
    *value = rx[1];
    return true;
}

static bool write_register(cc1101_t *radio, uint8_t address, uint8_t value)
{
    uint8_t tx[] = {address, value};
    return radio->bus.transfer(radio->bus.context, tx, NULL, sizeof(tx));
}

static bool strobe(cc1101_t *radio, uint8_t command)
{
    return radio->bus.transfer(radio->bus.context, &command, NULL, 1);
}

bool cc1101_state(cc1101_t *radio, uint8_t *state)
{
    if (!read_register(radio, MARCSTATE, state)) {
        return false;
    }
    *state &= 0x1f;
    return true;
}

static bool wait_state(cc1101_t *radio, uint8_t expected)
{
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        uint8_t state;
        if (!cc1101_state(radio, &state)) {
            return false;
        }
        if (state == expected) {
            return true;
        }
        radio->bus.delay_us(radio->bus.context, 50);
    }
    return false;
}

bool cc1101_park(cc1101_t *radio, cc1101_standby_t mode)
{
    if (mode != CC1101_STANDBY_IDLE && mode != CC1101_STANDBY_SLEEP) return false;
    if (radio->standby != CC1101_STANDBY_NONE) {
        return mode == radio->standby;
    }
    if (!strobe(radio, SIDLE) || !wait_state(radio, 0x01)) {
        return false;
    }
    if (mode == CC1101_STANDBY_SLEEP) {
        uint8_t threshold;
        /* Preserve the diagnostic analog TEST1/TEST2 settings across SLEEP. */
        if (!read_register(radio, FIFOTHR, &threshold) ||
            !write_register(radio, FIFOTHR, threshold | ADC_RETENTION) ||
            !strobe(radio, SPWD)) {
            return false;
        }
    }
    radio->standby = mode;
    return true;
}

bool cc1101_wake_rx(cc1101_t *radio)
{
    if (radio->standby != CC1101_STANDBY_NONE) {
        if (!strobe(radio, SRX) || !wait_state(radio, 0x0d)) {
            return false;
        }
        radio->standby = CC1101_STANDBY_NONE;
    }
    return true;
}

bool cc1101_apply(cc1101_t *radio, const cc1101_tuning_t *tuning)
{
    if (!strobe(radio, SIDLE) || !wait_state(radio, 0x01)) {
        return false;
    }

    const uint8_t registers[][2] = {
        {FREQ2, tuning->freq[0]}, {FREQ2 + 1, tuning->freq[1]}, {FREQ2 + 2, tuning->freq[2]},
        {MDMCFG4, tuning->mdmcfg4}, {MDMCFG4 + 1, tuning->mdmcfg3},
        {MDMCFG4 + 2, tuning->mdmcfg2}, {DEVIATN, tuning->deviatn},
    };
    for (size_t i = 0; i < sizeof(registers) / sizeof(*registers); ++i) {
        uint8_t value;
        if (!write_register(radio, registers[i][0], registers[i][1]) ||
            !read_register(radio, registers[i][0], &value) || value != registers[i][1]) {
            return false;
        }
    }
    if (!strobe(radio, SRX) || !wait_state(radio, 0x0d)) {
        return false;
    }
    radio->standby = CC1101_STANDBY_NONE;
    return true;
}

bool cc1101_start(cc1101_t *radio, const cc1101_tuning_t *tuning)
{
    if (!radio->bus.prepare_reset(radio->bus.context) || !strobe(radio, SRES)) {
        return false;
    }
    radio->bus.delay_us(radio->bus.context, 100);
    if (!read_register(radio, PARTNUM, &radio->partnum) ||
        !read_register(radio, VERSION, &radio->version) ||
        radio->partnum != 0 || radio->version == 0 || radio->version == 0xff) {
        return false;
    }

    /* Direct async RX, no packet sync or CRC, automatic calibration on entering RX. */
    const uint8_t setup[][2] = {
        {IOCFG2, 0x0e}, {IOCFG1, 0x2e}, {IOCFG0, 0x0d},
        {PKTCTRL1, 0x00}, {PKTCTRL0, 0x30}, {CHANNR, 0},
        {FSCTRL1, 0x06}, {FSCTRL0, 0},
        {MCSM2, 0x07}, {MCSM1, 0x00}, {MCSM0, 0x18},
        {FOCCFG, 0x16}, {BSCFG, 0x6c}, {AGCCTRL2, 0x43},
        {AGCCTRL1, 0x40}, {AGCCTRL0, 0x91}, {FREND1, 0x56},
        {FSCAL3, 0xe9}, {FSCAL2, 0x2a}, {FSCAL1, 0}, {FSCAL0, 0x1f},
        {TEST2, 0x81}, {TEST1, 0x35}, {TEST0, 0x09},
    };
    for (size_t i = 0; i < sizeof(setup) / sizeof(*setup); ++i) {
        uint8_t value;
        if (!write_register(radio, setup[i][0], setup[i][1]) ||
            !read_register(radio, setup[i][0], &value) || value != setup[i][1]) {
            return false;
        }
    }
    return cc1101_apply(radio, tuning);
}

bool cc1101_rssi(cc1101_t *radio, int *half_dbm)
{
    uint8_t raw;
    if (!read_register(radio, RSSI, &raw)) {
        return false;
    }
    int value = raw < 128 ? raw : (int)raw - 256;
    *half_dbm = value - 2 * 74;
    return true;
}

bool cc1101_dump(cc1101_t *radio, uint8_t config[CC1101_CONFIG_COUNT],
                 uint8_t status[CC1101_STATUS_COUNT])
{
    for (unsigned i = 0; i < CC1101_CONFIG_COUNT; ++i) {
        if (!read_register(radio, (uint8_t)i, &config[i])) {
            return false;
        }
    }
    for (unsigned i = 0; i < CC1101_STATUS_COUNT; ++i) {
        if (!read_register(radio, (uint8_t)(PARTNUM + i), &status[i])) {
            return false;
        }
    }
    return true;
}
