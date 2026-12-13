#include "iohc_cc1101.h"

#include <assert.h>
#include <string.h>

enum { RX = 0x0d, TX = 0x13, IDLE = 0x01 };
static const uint8_t own[] = {0x31, 0xba, 0xf7};
static const uint8_t target[] = {0x7f, 0x59, 0x58};
static const uint8_t other_motor[] = {0x84, 0x12, 0x13};
static const uint8_t key[16] = {0};
static const uint8_t challenge[] = {1, 2, 3, 4, 5, 6};

typedef struct {
    uint64_t now;
    uint8_t state, registers[64];
    uint8_t first_tx_freq[3], last_tx_freq[3];
    uint8_t tx_commands[5];
    size_t tx_preambles[5];
    unsigned strobes_tx, waveforms, arms, cancels, resets, releases;
    bool busy, waveform_fails, idle_fails, armed, oneway;
    size_t queued, consumed;
    size_t chunk_words, offset, total, noise_chunks;
    bool clean_first, gap_at_split, deny_followup, silent_confirm;
    iohc_wire_frame_t incoming[5];
    uint32_t samples[256];
} fake_t;

static bool fake_transfer(void *context, const uint8_t *out, uint8_t *in, size_t length)
{
    fake_t *f = context;
    const uint8_t address = out[0] & 0x3f;
    if (length == 1) {
        switch (address) {
        case 0x30:
            assert(f->resets == 0 || f->releases == 1);
            ++f->resets;
            f->state = IDLE;
            return true;
        case 0x34:
            assert(f->state == IDLE);
            f->state = RX;
            return true;
        case 0x35:
            assert(f->state == RX && f->registers[0x17] == 0x30 && !f->armed);
            if (!f->strobes_tx) {
                memcpy(f->first_tx_freq, f->registers + 0x0d, 3);
            }
            memcpy(f->last_tx_freq, f->registers + 0x0d, 3);
            ++f->strobes_tx;
            if (!f->busy && (!f->deny_followup || f->strobes_tx == 1)) {
                f->state = TX;
            }
            return true;
        case 0x36:
            if (f->idle_fails) {
                return false;
            }
            f->state = IDLE;
            return true;
        default: assert(false); return false;
        }
    }
    assert(length == 2);
    if (out[0] & 0x80) {
        in[0] = 0;
        if (out[0] == 0xf0) {
            in[1] = 0;
        } else if (out[0] == 0xf1) {
            in[1] = 0x14;
        } else if (out[0] == 0xf5) {
            in[1] = f->state;
        } else {
            in[1] = f->registers[address];
        }
    } else {
        assert(f->state == IDLE);
        f->registers[address] = out[1];
    }
    return true;
}

static bool fake_prepare_reset(void *context)
{
    fake_t *f = context;
    assert(!f->strobes_tx);
    return true;
}

static void fake_delay(void *context, unsigned delay)
{
    ((fake_t *)context)->now += delay;
}

static uint64_t fake_now(void *context)
{
    return ((fake_t *)context)->now;
}

static bool fake_waveform(void *context, const uint32_t *words, size_t size, uint64_t deadline)
{
    fake_t *f = context;
    assert(!f->armed && f->state == TX && size > 1 && deadline > f->now);
    assert((words[0] & 0x80008000u) == 0x80000000u);
    uint8_t packed[(IOHC_RADIO_MAX_SYMBOLS + 7) / 8] = {0};
    size_t bits = 0;
    for (size_t i = 0; i < size; ++i) {
        uint32_t word = words[i];
        for (unsigned half = 0; half < 2; ++half, word >>= 16) {
            unsigned run = ((word & 0x7fffu) * 38400u + 500000u) / 1000000u;
            while (run--) {
                assert(bits < sizeof(packed) * 8);
                if (word & 0x8000u) {
                    packed[bits / 8] |= (uint8_t)(0x80u >> (bits % 8));
                }
                ++bits;
            }
        }
    }
    iohc_wire_frame_t frame;
    if (f->oneway) {
        assert(iohc_find_passive_frame(packed, bits, 0, &frame) == bits);
        assert((frame.bytes[0] & 0x20) && !memcmp(frame.bytes + 2, "\0\0\x3f", 3));
    } else {
        assert(iohc_find_frame(packed, bits, 0, &frame) == bits);
        assert(frame.bytes[8] == 0x28 || !memcmp(frame.bytes + 2, target, 3));
    }
    assert(!memcmp(frame.bytes + 5, own, 3));
    assert(f->waveforms < sizeof(f->tx_commands));
    f->tx_preambles[f->waveforms] = (bits - (frame.size + 2) * 10) / 8;
    f->tx_commands[f->waveforms++] = frame.bytes[8];
    f->now += 5000;
    return !f->waveform_fails;
}

static bool fake_arm(void *context)
{
    fake_t *f = context;
    assert(!f->armed && f->state != TX);
    if (!f->arms) {
        assert(f->state == IDLE);
    }
    f->armed = true;
    ++f->arms;
    return true;
}

static iohc_capture_result_t fake_capture(void *context, uint64_t deadline, const void **words,
                                          size_t *count, bool *discontinuity)
{
    fake_t *f = context;
    assert(f->armed && f->state == RX);
    *discontinuity = false;
    if (f->consumed == f->queued ||
        (f->silent_confirm && f->waveforms && f->tx_commands[f->waveforms - 1] == 0x2c)) {
        f->now = deadline;
        return IOHC_CAPTURE_TIMEOUT;
    }

    f->now += 500;
    if (f->noise_chunks) {
        for (size_t i = 0; i < 240; ++i) {
            f->samples[i] = 0x801a001au;
        }
        --f->noise_chunks;
        *count = 240;
        *words = f->samples;
        return IOHC_CAPTURE_MORE;
    }

    if (!f->offset) {
        uint8_t packed[64];
        const size_t bits = iohc_pack_symbols(&f->incoming[f->consumed], 6, packed, sizeof(packed));
        assert(bits);
        if (!f->consumed && !f->clean_first) {
            packed[9] ^= 0x20; /* Corrupt a data symbol while preserving its on-air CRC. */
        }
        f->total = iohc_prepare_rmt(packed, bits, IOHC_RADIO_TICK_HZ, 38400, f->samples,
                                    sizeof(f->samples) / sizeof(*f->samples));
        assert(f->total);
        /* Merge a long idle high into the final stop symbol. */
        uint32_t *last = &f->samples[f->total - 1];
        if (*last >> 16) {
            assert(*last & 0x80000000u);
            *last = (*last & 0xffffu) | 0x81200000u;
        } else {
            assert(*last & 0x8000u);
            *last = 0x8120u;
        }
    }

    *words = f->samples + f->offset;
    *count = f->total - f->offset;
    *discontinuity = f->gap_at_split && f->offset == f->chunk_words;
    if (f->chunk_words && *count > f->chunk_words) {
        *count = f->chunk_words;
        f->offset += *count;
        return IOHC_CAPTURE_MORE;
    }
    f->offset = 0;
    f->armed = false;
    ++f->consumed;
    return IOHC_CAPTURE_READY;
}

static bool fake_cancel(void *context)
{
    fake_t *f = context;
    ++f->cancels;
    f->armed = false;
    return true;
}

static void fake_release(void *context)
{
    ++((fake_t *)context)->releases;
}

static bool fake_encrypt(const uint8_t secret[16], const uint8_t input[16], uint8_t output[16])
{
    (void)secret;
    assert(!memcmp(input + 10, challenge, sizeof(challenge)));
    memset(output, 0xa5, 16);
    return true;
}

static void init(fake_t *f, cc1101_t *chip, const cc1101_tuning_t *tuning, iohc_cc1101_t *radio)
{
    *f = (fake_t){0};
    *chip = (cc1101_t){.bus = {f, fake_transfer, fake_prepare_reset, fake_delay}};
    radio->io = (iohc_radio_io_t){
        f, fake_now, fake_waveform, fake_arm, fake_capture, fake_cancel, fake_release,
    };
    assert(iohc_cc1101_open(radio, chip, tuning, 0x60));
    assert(f->state == RX && f->registers[0] == 0x0d && f->registers[2] == 0x2e);
    assert(f->registers[0x3e] == 0x60 && f->strobes_tx == 0);
}

static void queue(fake_t *f, const uint8_t source[3], uint8_t command, const uint8_t *data,
                  size_t length)
{
    assert(f->queued < sizeof(f->incoming) / sizeof(*f->incoming));
    assert(iohc_frame_build(&f->incoming[f->queued++], 0x80, 0, own, source, command, data, length));
}

static void test_passive_split(iohc_cc1101_t *radio)
{
    /* CRC-valid Situo UP frame from HW-046. */
    const uint8_t expected[] = {
        0xf6, 0x00, 0x00, 0x00, 0x3f, 0xc4, 0x39, 0xc2, 0x00, 0x01,
        0x43, 0x00, 0x00, 0x00, 0x00, 0xa6, 0x2c, 0x4f, 0xbe, 0xdb,
        0x4c, 0x3b, 0xe4, 0x45, 0x75,
    };
    uint8_t packed[3 + (sizeof(expected) * 10 + 7) / 8] = {0x57, 0xfd, 0x99};
    size_t position = 24;
    for (size_t i = 0; i < sizeof(expected); ++i) {
        const unsigned cell = (unsigned)expected[i] << 1 | 0x200;
        for (unsigned bit = 0; bit < 10; ++bit, ++position) {
            if (cell & (1u << bit)) packed[position / 8] |= 0x80u >> (position % 8);
        }
    }

    iohc_wire_frame_t frame;
    assert(!iohc_find_frame(packed, position, 0, &frame));
    uint32_t words[IOHC_RADIO_MAX_WORDS];
    const size_t count = iohc_prepare_rmt(packed, position, IOHC_RADIO_TICK_HZ, 38400,
                                          words, IOHC_RADIO_MAX_WORDS);
    const size_t split = 24;
    assert(count > split);
    size_t bits = 0;
    assert(!iohc_cc1101_passive_split(radio, words, count, true, false, &bits, &frame));
    assert(!iohc_cc1101_passive_split(radio, words, split, false, false, &bits, &frame));
    assert(!iohc_cc1101_passive_split(radio, words + split, count - split, true, true, &bits, &frame));
    assert(!iohc_cc1101_passive_split(radio, words, split, false, false, &bits, &frame));
    assert(iohc_cc1101_passive_split(radio, words + split, count - split, true, false, &bits, &frame));
    assert(frame.size == sizeof(expected) && !memcmp(frame.bytes, expected, sizeof(expected)));
}

int main(void)
{
    cc1101_settings_t settings = {868950000, 38400, 19200, 270833, CC1101_2FSK};
    cc1101_tuning_t request_tune, reply_tune;
    assert(cc1101_tune(26000000, &settings, &request_tune));
    settings.frequency_hz = 869850000;
    assert(cc1101_tune(26000000, &settings, &reply_tune));
    iohc_radio_exchange_t plan = {&reply_tune, 16, 8, 200000, NULL, 0};
    fake_t fake;
    iohc_cc1101_t radio;
    cc1101_t chip;
    iohc_controller_t controller;
    iohc_wire_frame_t out, reply = {0};
    const uint8_t done[] = {0x04, 0x80, 0x0a};
    init(&fake, &chip, &request_tune, &radio);
    assert(iohc_controller_init(&controller, own, target, key, true, false, fake_encrypt));
    assert(iohc_execute_position(&controller, 5, &out));
    queue(&fake, target, 0x04, done, sizeof(done)); /* CRC corrupted during capture. */
    queue(&fake, other_motor, 0x04, done, sizeof(done));
    queue(&fake, target, 0x3c, challenge, sizeof(challenge));
    queue(&fake, target, 0x04, done, sizeof(done));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_EXECUTE_REPLY);
    assert(reply.bytes[8] == 0x04 && !memcmp(reply.bytes + 9, done, sizeof(done)));
    assert(fake.strobes_tx == 2 && fake.waveforms == 2 && fake.arms == 4 && fake.consumed == 4);
    assert(fake.tx_commands[0] == 0x00 && fake.tx_commands[1] == 0x3d);
    assert(fake.tx_preambles[0] == 16 && fake.tx_preambles[1] == 8);
    assert(!memcmp(fake.first_tx_freq, request_tune.freq, 3) && !memcmp(fake.last_tx_freq, reply_tune.freq, 3));
    assert(fake.state == RX && !fake.armed && controller.phase == IOHC_EXCHANGE_IDLE);

    init(&fake, &chip, &request_tune, &radio);
    plan.reply_tuning = NULL;
    const uint8_t discovered[] = {0x08, 0x80, 0x7f, 0x59, 0x58, 2, 0xdc, 0, 0x0e};
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    assert(iohc_cc1101_discover(&radio, own, &plan, &reply) == IOHC_RADIO_DISCOVERY_REPLY);
    assert(fake.strobes_tx == 1 && fake.waveforms == 1 && reply.bytes[8] == 0x29);
    assert(iohc_controller_init(&controller, own, target, key, false, false, fake_encrypt));
    assert(iohc_pair_discovered(&controller, false, reply.bytes, reply.size, &out) == IOHC_NEXT_FRAME);
    queue(&fake, target, 0x3c, challenge, sizeof(challenge));
    queue(&fake, target, 0x33, NULL, 0);
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_ENROLLED);
    assert(fake.strobes_tx == 3 && fake.waveforms == 3 && reply.bytes[8] == 0x33 && controller.enrolled);
    assert(fake.tx_commands[0] == 0x28 && fake.tx_commands[1] == 0x31 && fake.tx_commands[2] == 0x32);
    assert(fake.tx_preambles[0] == 16 && fake.tx_preambles[1] == 16 && fake.tx_preambles[2] == 8);

    init(&fake, &chip, &request_tune, &radio);
    assert(iohc_execute_stop(&controller, &out));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TIMEOUT);
    assert(fake.waveforms == 1 && fake.cancels == 1 && !fake.armed && radio.ready);
    assert(iohc_execute_stop(&controller, &out));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TIMEOUT);
    assert(fake.strobes_tx == 1);
    init(&fake, &chip, &request_tune, &radio);
    assert(iohc_cc1101_probe(&radio, own, 513, 200000) == IOHC_RADIO_INVALID);
    assert(iohc_cc1101_probe(&radio, own, 48, 1) == IOHC_RADIO_TIMEOUT);
    assert(fake.strobes_tx == 0);
    assert(iohc_cc1101_probe(&radio, own, 512, 200000) == IOHC_RADIO_PROBE_SENT);
    assert(fake.waveforms == 1 && fake.tx_commands[0] == 0x28 && fake.tx_preambles[0] == 512);
    assert(fake.state == IDLE && !fake.armed);
    init(&fake, &chip, &request_tune, &radio);
    fake.busy = true;
    assert(iohc_cc1101_probe(&radio, own, 48, 200000) == IOHC_RADIO_TX_DENIED);
    assert(fake.waveforms == 0 && fake.strobes_tx == 1);

    init(&fake, &chip, &request_tune, &radio);
    fake.oneway = true;
    const uint8_t test_data[9] = {0};
    assert(iohc_frame_build_oneway(&out, own, 0, 0x39, test_data, sizeof(test_data)));
    assert(iohc_cc1101_send_oneway(&radio, &out, 1) == IOHC_SEND_EXPIRED);
    assert(!fake.strobes_tx && fake.state == RX);
    for (unsigned copy = 0; copy < 4; ++copy) {
        assert(iohc_cc1101_send_oneway(&radio, &out, 200000) == IOHC_SEND_OK);
        assert(fake.state == RX && !fake.armed);
        assert(fake.tx_commands[copy] == 0x39 && fake.tx_preambles[copy] == 64);
    }
    assert(fake.waveforms == 4 && fake.strobes_tx == 4);
    fake.busy = true;
    assert(iohc_cc1101_send_oneway(&radio, &out, 200000) == IOHC_SEND_DENIED);
    assert(fake.waveforms == 4 && fake.state == RX && radio.ready);

    init(&fake, &chip, &request_tune, &radio);
    fake.busy = true;
    assert(iohc_execute_stop(&controller, &out));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TX_DENIED);
    assert(fake.strobes_tx == 1 && !fake.waveforms && fake.state == RX && radio.ready);

    init(&fake, &chip, &request_tune, &radio);
    fake.waveform_fails = true;
    fake.idle_fails = true;
    assert(iohc_execute_stop(&controller, &out));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_IO_ERROR);
    assert(fake.waveforms == 1 && fake.state == IDLE && fake.resets == 2 && fake.releases == 1);
    assert(!radio.ready && controller.phase == IOHC_EXCHANGE_IDLE);
    assert(iohc_execute_stop(&controller, &out));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_INVALID);
    assert(fake.strobes_tx == 1);
    /* Same starting exchange used by the bench pairing command. A corrupt
     * discovery, a different motor, or a stale key confirmation cannot advance it. */
    init(&fake, &chip, &request_tune, &radio);
    iohc_exchange_diagnostics_t diagnostics;
    plan = (iohc_radio_exchange_t){NULL, 32, 8, 8000000, &diagnostics, 0};
    assert(iohc_controller_init(&controller, own, target, key, false, false, fake_encrypt));
    assert(iohc_begin_pairing(&controller, false, &out));
    queue(&fake, target, 0x29, discovered, sizeof(discovered)); /* Corrupted by fake_capture. */
    queue(&fake, other_motor, 0x29, discovered, sizeof(discovered));
    queue(&fake, target, 0x33, NULL, 0);
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TIMEOUT);
    assert(!controller.enrolled && fake.waveforms == 1 && fake.tx_commands[0] == 0x28);
    assert(fake.state == RX && !fake.armed && controller.phase == IOHC_EXCHANGE_IDLE);
    assert(diagnostics.count == 1 && diagnostics.omitted == 0);
    const iohc_exchange_stage_t *stage = diagnostics.stages;
    assert(stage->tx_command == 0x28 && stage->tx_result == IOHC_SEND_OK && stage->rx_armed);
    assert(stage->tx_frequency_hz == request_tune.actual.frequency_hz &&
           stage->rx_frequency_hz == request_tune.actual.frequency_hz);
    assert(stage->phase == IOHC_WAIT_DISCOVERY && stage->acceptance == IOHC_IGNORED);
    assert(stage->chunks == 3 && stage->valid_candidates == 2 &&
           stage->addressed_candidates == 1 && stage->discovery_candidates == 1);

    init(&fake, &chip, &request_tune, &radio);
    fake.clean_first = true;
    fake.deny_followup = true;
    fake.chunk_words = 40;
    assert(iohc_begin_pairing(&controller, false, &out));
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TX_DENIED);
    assert(diagnostics.count == 2 && stage[0].partial > 0 && !stage[0].gaps);
    assert(stage[0].addressed_candidates == 1 && stage[0].accepted_command == 0x29 &&
           stage[0].acceptance == IOHC_NEXT_FRAME && stage[0].accepted_after_tx_us > 0);
    assert(stage[1].tx_command == 0x31 && stage[1].tx_result == IOHC_SEND_DENIED && !stage[1].rx_armed);

    init(&fake, &chip, &request_tune, &radio);
    assert(iohc_begin_pairing(&controller, false, &out));
    queue(&fake, target, 0x29, discovered, sizeof(discovered)); /* Corrupted. */
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    queue(&fake, target, 0x3c, challenge, sizeof(challenge));
    queue(&fake, other_motor, 0x33, NULL, 0);
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_TIMEOUT);
    assert(!controller.enrolled && fake.waveforms == 3 && fake.tx_commands[2] == 0x32);
    assert(fake.state == RX && !fake.armed && controller.phase == IOHC_EXCHANGE_IDLE);

    init(&fake, &chip, &request_tune, &radio);
    plan.reply_tuning = &reply_tune;
    assert(iohc_begin_pairing(&controller, false, &out));
    queue(&fake, other_motor, 0x29, discovered, sizeof(discovered));
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    queue(&fake, target, 0x3c, challenge, sizeof(challenge));
    queue(&fake, target, 0x33, NULL, 0);
    assert(iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply) == IOHC_RADIO_ENROLLED);
    assert(controller.enrolled && reply.bytes[8] == 0x33);
    assert(fake.waveforms == 3 && fake.tx_commands[0] == 0x28 &&
           fake.tx_commands[1] == 0x31 && fake.tx_commands[2] == 0x32);
    assert(fake.tx_preambles[0] == 32 && fake.tx_preambles[1] == 32 && fake.tx_preambles[2] == 8);
    assert(fake.state == RX && !fake.armed && controller.phase == IOHC_EXCHANGE_IDLE);
    assert(diagnostics.count == 3 && stage[1].accepted_command == 0x3c &&
           stage[2].accepted_command == 0x33 && stage[2].acceptance == IOHC_ENROLLED);
    assert(!memcmp(fake.first_tx_freq, request_tune.freq, 3) &&
           !memcmp(fake.last_tx_freq, reply_tune.freq, 3));
    assert(stage[0].tx_frequency_hz == request_tune.actual.frequency_hz);
    for (size_t i = 0; i < diagnostics.count; ++i) {
        assert(stage[i].rx_frequency_hz == reply_tune.actual.frequency_hz);
        if (i) assert(stage[i].tx_frequency_hz == reply_tune.actual.frequency_hz);
    }
    /* The reply spans callbacks after more samples than a legacy RX buffer held. */
    init(&fake, &chip, &request_tune, &radio);
    plan.reply_tuning = NULL;
    fake.clean_first = true;
    fake.noise_chunks = 12;
    fake.chunk_words = 40;
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    assert(iohc_cc1101_discover(&radio, own, &plan, &reply) == IOHC_RADIO_DISCOVERY_REPLY);
    assert(reply.bytes[8] == 0x29 && !memcmp(reply.bytes + 9, discovered, sizeof(discovered)));
    assert(fake.arms == 1 && fake.strobes_tx == 1 && fake.state == RX && !fake.armed);

    /* A lost chunk invalidates a partial frame even when subsequent samples arrive. */
    init(&fake, &chip, &request_tune, &radio);
    fake.clean_first = true;
    fake.chunk_words = 40;
    fake.gap_at_split = true;
    queue(&fake, target, 0x29, discovered, sizeof(discovered));
    assert(iohc_cc1101_discover(&radio, own, &plan, &reply) == IOHC_RADIO_TIMEOUT);
    assert(fake.arms == 2 && fake.strobes_tx == 1 && fake.state == RX && !fake.armed);
    test_passive_split(&radio);

    const uint8_t confirm_replies[] = {0x2d, 0, 0xfe};
    const uint8_t refused = 1;
    for (size_t i = 0; i < sizeof(confirm_replies); ++i) {
        init(&fake, &chip, &request_tune, &radio);
        const uint8_t confirm_reply = confirm_replies[i];
        fake.clean_first = true;
        fake.silent_confirm = confirm_reply == 0;
        plan.reply_tuning = &reply_tune;
        plan.discovery_confirm_wait_us = 1500000;
        assert(iohc_controller_init(&controller, own, target, key, false, false, fake_encrypt));
        assert(iohc_begin_pairing(&controller, true, &out));
        queue(&fake, target, 0x29, discovered, sizeof(discovered));
        if (confirm_reply) {
            queue(&fake, target, confirm_reply, &refused, confirm_reply == 0xfe);
        }
        queue(&fake, target, 0x3c, challenge, sizeof(challenge));
        queue(&fake, target, 0x33, NULL, 0);
        const iohc_radio_result_t outcome = iohc_cc1101_exchange(&radio, &controller, &out, &plan, &reply);
        assert(fake.tx_commands[0] == 0x28 && fake.tx_commands[1] == 0x2c);
        assert(stage[1].confirm_timed_out == fake.silent_confirm);
        assert(stage[1].accepted_command == confirm_reply);
        if (confirm_reply == 0xfe) {
            assert(outcome == IOHC_RADIO_REFUSED && fake.waveforms == 2 && !controller.enrolled);
        } else {
            assert(outcome == IOHC_RADIO_ENROLLED && controller.enrolled);
            assert(fake.waveforms == 4 && fake.tx_commands[2] == 0x31 && fake.tx_commands[3] == 0x32);
            assert(stage[2].accepted_command == 0x3c && stage[3].accepted_command == 0x33);
        }
        assert(fake.state == RX && !fake.armed);
    }
    return 0;
}
