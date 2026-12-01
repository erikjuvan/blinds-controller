#include "cc1101.h"

/* TI SWRS061I, sections 13–15 and 21. Use integer Hz and rounded register values. */
static uint32_t rounded(uint64_t numerator, uint32_t denominator)
{
    return (uint32_t)((numerator + denominator / 2) / denominator);
}

static uint32_t difference(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

bool cc1101_tune(uint32_t crystal, const cc1101_settings_t *request, cc1101_tuning_t *out)
{
    if (crystal < 26000000 || crystal > 27000000 ||
        request->frequency_hz < 779000000 || request->frequency_hz > 928000000 ||
        request->bitrate < 600 || request->bitrate > 500000 ||
        request->deviation_hz < 1500 || request->deviation_hz > 400000 ||
        request->bandwidth_hz < 58000 || request->bandwidth_hz > 850000 ||
        (request->modulation != CC1101_2FSK && request->modulation != CC1101_GFSK &&
         request->modulation != CC1101_OOK)) {
        return false;
    }

    *out = (cc1101_tuning_t){0};
    uint32_t word = rounded((uint64_t)request->frequency_hz << 16, crystal);
    out->freq[0] = (uint8_t)(word >> 16);
    out->freq[1] = (uint8_t)(word >> 8);
    out->freq[2] = (uint8_t)word;
    out->actual.frequency_hz = rounded((uint64_t)word * crystal, 1U << 16);
    out->actual.modulation = request->modulation;
    out->mdmcfg2 = (uint8_t)(request->modulation << 4);

    uint32_t best = UINT32_MAX;
    for (unsigned exponent = 0; exponent < 16; ++exponent) {
        uint64_t scale = (uint64_t)crystal << exponent;
        unsigned mantissa = (unsigned)((((uint64_t)request->bitrate << 28) +
                                         scale / 2) / scale);
        if (mantissa < 256) {
            mantissa = 256;
        } else if (mantissa > 511) {
            mantissa = 511;
        }
        uint32_t rate = rounded(scale * mantissa, 1U << 28);
        uint32_t error = difference(rate, request->bitrate);
        if (error < best) {
            best = error;
            out->mdmcfg4 = (uint8_t)exponent;
            out->mdmcfg3 = (uint8_t)(mantissa - 256);
            out->actual.bitrate = rate;
        }
    }

    best = UINT32_MAX;
    for (unsigned field = 0; field < 16; ++field) {
        uint32_t bandwidth = rounded(crystal, 8U * (4U + (field & 3U)) << (field >> 2));
        uint32_t error = difference(bandwidth, request->bandwidth_hz);
        if (error < best) {
            best = error;
            out->mdmcfg4 = (uint8_t)((out->mdmcfg4 & 0x0f) | (field << 4));
            out->actual.bandwidth_hz = bandwidth;
        }
    }

    best = UINT32_MAX;
    for (unsigned field = 0; field < 64; ++field) {
        uint32_t deviation = rounded((uint64_t)crystal * (8U + (field & 7U)) <<
                                     (field >> 3), 1U << 17);
        uint32_t error = difference(deviation, request->deviation_hz);
        if (error < best) {
            best = error;
            out->deviatn = (uint8_t)(((field >> 3) << 4) | (field & 7U));
            out->actual.deviation_hz = deviation;
        }
    }
    return true;
}
