#include <assert.h>
#include <string.h>
#include "cc1101.h"

typedef struct {
    uint8_t config[CC1101_CONFIG_COUNT];
    uint8_t status[CC1101_STATUS_COUNT];
    bool prepared, reset, fail, bad_readback, stuck_state, wrong_part;
    unsigned strobes;
} fake_t;

static bool prepare(void *context)
{
    fake_t *fake = context;
    fake->prepared = true;
    return !fake->fail;
}

static void delay(void *context, unsigned us)
{
    (void)context;
    assert(us > 0);
}

static bool transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t size)
{
    fake_t *fake = context;
    assert(fake->prepared);
    if (fake->fail) {
        return false;
    }
    const uint8_t address = tx[0] & 0x3f;
    if (size == 1) {
        ++fake->strobes;
        assert(rx == NULL);
        /* Any command beyond these RX-only strobes fails this test. */
        assert(tx[0] == 0x30 || tx[0] == 0x34 || tx[0] == 0x36 || tx[0] == 0x39);
        if (tx[0] == 0x30) {
            fake->reset = true;
            memset(fake->config, 0, sizeof(fake->config));
            fake->status[0] = fake->wrong_part ? 0x80 : 0;
            fake->status[1] = 0x14;
            fake->status[4] = 0xec;
            fake->status[5] = 1;
        } else if (!fake->stuck_state) {
            fake->status[5] = tx[0] == 0x34 ? 0x0d : tx[0] == 0x39 ? 0 : 1;
        }
        return true;
    }
    assert(fake->reset && size == 2);
    if (tx[0] & 0x80) {
        assert(rx != NULL);
        if (address < CC1101_CONFIG_COUNT) {
            assert((tx[0] & 0x40) == 0);
            rx[1] = fake->config[address];
            if (fake->bad_readback && address == 0x0d) {
                rx[1] ^= 0x01;
            }
        } else {
            assert((tx[0] & 0x40) != 0 && address >= 0x30 && address <= 0x3d);
            rx[1] = fake->status[address - 0x30];
        }
    } else {
        assert(rx == NULL && address < CC1101_CONFIG_COUNT);
        fake->config[address] = tx[1];
    }
    return true;
}

int main(void)
{
    cc1101_settings_t settings = {868950000, 38400, 19200, 270833, CC1101_2FSK};
    cc1101_tuning_t tuning;
    assert(cc1101_tune(26000000, &settings, &tuning));
    assert(tuning.freq[0] == 0x21 && tuning.freq[1] == 0x6b && tuning.freq[2] == 0xd1);
    assert(tuning.mdmcfg4 == 0x6a && tuning.mdmcfg3 == 0x83);
    assert(tuning.mdmcfg2 == 0 && tuning.deviatn == 0x34);
    assert(tuning.actual.frequency_hz == 868950104);
    assert(tuning.actual.bitrate == 38383 && tuning.actual.bandwidth_hz == 270833);
    assert(tuning.actual.deviation_hz == 19043);

    fake_t fake = {0};
    cc1101_t radio = {.bus = {&fake, transfer, prepare, delay}, .crystal_hz = 26000000};
    assert(cc1101_start(&radio, &tuning));
    assert(fake.strobes == 3 && fake.status[5] == 0x0d);
    assert(radio.partnum == 0 && radio.version == 0x14);
    uint8_t config[CC1101_CONFIG_COUNT], status[CC1101_STATUS_COUNT], state;
    assert(cc1101_dump(&radio, config, status));
    assert(config[0] == 0x0e && config[2] == 0x0d && config[8] == 0x30);
    assert(status[1] == radio.version);
    assert(cc1101_state(&radio, &state) && state == 0x0d);
    int rssi;
    assert(cc1101_rssi(&radio, &rssi) && rssi == -168); /* 0xec = -20, hence -84 dBm. */
    fake.status[4] = 40;
    assert(cc1101_rssi(&radio, &rssi) && rssi == -108);

    assert(cc1101_park(&radio, CC1101_STANDBY_IDLE));
    assert(radio.standby == CC1101_STANDBY_IDLE && fake.status[5] == 1);
    const unsigned idle_strobes = fake.strobes;
    assert(cc1101_park(&radio, CC1101_STANDBY_IDLE) && fake.strobes == idle_strobes);
    assert(cc1101_wake_rx(&radio));
    assert(radio.standby == CC1101_STANDBY_NONE && fake.status[5] == 0x0d);
    fake.config[3] = 7;
    assert(cc1101_park(&radio, CC1101_STANDBY_SLEEP));
    assert(radio.standby == CC1101_STANDBY_SLEEP && fake.status[5] == 0);
    assert(fake.config[3] == 0x47);
    fake.stuck_state = true;
    assert(!cc1101_wake_rx(&radio) && radio.standby == CC1101_STANDBY_SLEEP);
    fake.stuck_state = false;
    assert(cc1101_wake_rx(&radio) && radio.standby == CC1101_STANDBY_NONE);

    settings.frequency_hz = 869850000;
    settings.modulation = CC1101_GFSK;
    assert(cc1101_tune(27000000, &settings, &tuning));
    assert(tuning.mdmcfg2 == 0x10 && cc1101_apply(&radio, &tuning));
    assert(fake.config[0x12] == 0x10);
    fake.bad_readback = true;
    assert(!cc1101_apply(&radio, &tuning) && fake.status[5] == 1);
    fake.bad_readback = false;
    assert(cc1101_start(&radio, &tuning));
    fake.stuck_state = true;
    assert(!cc1101_apply(&radio, &tuning));
    fake.stuck_state = false;
    fake.wrong_part = true;
    assert(!cc1101_start(&radio, &tuning));
    fake.fail = true;
    assert(!cc1101_start(&radio, &tuning));
    settings.frequency_hz = 433420000;
    assert(!cc1101_tune(26000000, &settings, &tuning));
    settings.frequency_hz = 869850000;
    settings.modulation = (cc1101_modulation_t)7;
    assert(!cc1101_tune(26000000, &settings, &tuning));
    return 0;
}
