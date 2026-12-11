#include "iohc_cc1101.h"

#include <string.h>

/* TI SWRS061I, §§10, 17.4 and 27.1. Keep TX strobes out of the diagnostic driver. */
enum {
    IOCFG2 = 0x00, IOCFG0 = 0x02, MCSM1 = 0x17, FREND0 = 0x22, PATABLE = 0x3e,
    SRES = 0x30, SRX = 0x34, STX = 0x35, SIDLE = 0x36,
    STATE_IDLE = 0x01, STATE_RX = 0x0d, STATE_TX = 0x13,
    STATE_POLL_US = 25, STATE_TIMEOUT_US = 5000,
    COMMAND_OFFSET = 8, START_FLAG = 0x40,
};

typedef enum {
    SEND_OK, SEND_EXPIRED, SEND_DENIED, SEND_FAULT,
} send_result_t;

static bool strobe(cc1101_t *chip, uint8_t command)
{
    return chip->bus.transfer(chip->bus.context, &command, NULL, 1);
}

static bool set_register(cc1101_t *chip, uint8_t addr, uint8_t value)
{
    const uint8_t write[] = {addr, value};
    const uint8_t read[] = {addr | 0x80, 0};
    uint8_t result[2];
    return chip->bus.transfer(chip->bus.context, write, NULL, sizeof(write)) &&
           chip->bus.transfer(chip->bus.context, read, result, sizeof(read)) &&
           result[1] == value;
}

static bool wait_state(cc1101_t *chip, uint8_t expected, uint8_t *state)
{
    for (unsigned elapsed = 0; elapsed < STATE_TIMEOUT_US; elapsed += STATE_POLL_US) {
        if (!cc1101_state(chip, state)) {
            *state = 0xff;
            return false;
        }
        if (*state == expected) {
            return true;
        }
        chip->bus.delay_us(chip->bus.context, STATE_POLL_US);
    }
    return false;
}

static bool supported_tuning(const cc1101_tuning_t *tuning)
{
    return tuning->actual.bitrate >= 37000 && tuning->actual.bitrate <= 40000 &&
           (tuning->actual.modulation == CC1101_2FSK || tuning->actual.modulation == CC1101_GFSK);
}

bool iohc_cc1101_open(iohc_cc1101_t *radio, cc1101_t *chip, const cc1101_tuning_t *tuning,
                      uint8_t pa_setting)
{
    uint8_t state;
    radio->ready = false;
    if (!supported_tuning(tuning) || !cc1101_start(chip, tuning) ||
        !strobe(chip, SIDLE) || !wait_state(chip, STATE_IDLE, &state) ||
        !set_register(chip, IOCFG0, 0x2e) || !set_register(chip, IOCFG2, 0x0d) ||
        !set_register(chip, MCSM1, 0x30) || /* STX from RX uses RSSI and RX state. */
        !set_register(chip, FREND0, 0x10) || !set_register(chip, PATABLE, pa_setting) ||
        !strobe(chip, SRX) || !wait_state(chip, STATE_RX, &state)) {
        return false;
    }
    radio->chip = chip;
    radio->tuning = *tuning;
    radio->ready = true;
    return true;
}

static void fault(iohc_cc1101_t *radio)
{
    radio->ready = false;
    radio->io.release_tx(radio->io.context);
    uint8_t state;
    if ((!strobe(radio->chip, SIDLE) || !wait_state(radio->chip, STATE_IDLE, &state)) &&
        (!strobe(radio->chip, SIDLE) || !wait_state(radio->chip, STATE_IDLE, &state))) {
        (void)strobe(radio->chip, SRES);
    }
}

static bool prepare(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame, size_t preamble,
                    size_t *words, uint64_t deadline)
{
    const size_t bits = iohc_pack_symbols(frame, preamble, radio->packed, sizeof(radio->packed));
    const uint64_t now = radio->io.now_us(radio->io.context);
    if (now >= deadline ||
        ((uint64_t)bits * IOHC_RADIO_TICK_HZ + radio->tuning.actual.bitrate - 1) /
            radio->tuning.actual.bitrate >= deadline - now) {
        return false;
    }
    *words = iohc_prepare_rmt(radio->packed, bits, IOHC_RADIO_TICK_HZ,
                              radio->tuning.actual.bitrate, radio->waveform, IOHC_RADIO_MAX_WORDS);
    return *words != 0;
}

static send_result_t send(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame,
                           size_t preamble, uint64_t deadline)
{
    size_t words;
    uint8_t state;
    if (!prepare(radio, frame, preamble, &words, deadline) ||
        radio->io.now_us(radio->io.context) >= deadline) {
        return SEND_EXPIRED;
    }
    if (!cc1101_state(radio->chip, &state) || state != STATE_RX) {
        return SEND_FAULT;
    }
    if (radio->io.now_us(radio->io.context) >= deadline) {
        return SEND_EXPIRED;
    }
    if (!strobe(radio->chip, STX)) {
        return SEND_FAULT;
    }
    if (!wait_state(radio->chip, STATE_TX, &state)) {
        return state == STATE_RX ? SEND_DENIED : SEND_FAULT;
    }
    const bool sent = radio->io.waveform(radio->io.context, radio->waveform, words, deadline);
    if (!strobe(radio->chip, SIDLE) || !wait_state(radio->chip, STATE_IDLE, &state) || !sent) {
        return SEND_FAULT;
    }
    return SEND_OK;
}

iohc_radio_result_t iohc_cc1101_probe(iohc_cc1101_t *radio, const uint8_t own[3],
                                     size_t preamble, uint64_t deadline)
{
    iohc_wire_frame_t request;
    if (!radio->ready || !radio->io.now_us || !radio->io.waveform || !radio->io.release_tx ||
        preamble < 4 || preamble > IOHC_MAX_PREAMBLE_BYTES || !iohc_discovery_request(own, &request))
        return IOHC_RADIO_INVALID;
    switch (send(radio, &request, preamble, deadline)) {
    case SEND_OK: return IOHC_RADIO_PROBE_SENT;
    case SEND_DENIED: return IOHC_RADIO_TX_DENIED;
    case SEND_EXPIRED: return IOHC_RADIO_TIMEOUT;
    default: fault(radio); return IOHC_RADIO_IO_ERROR;
    }
}

static bool resume_rx(iohc_cc1101_t *radio, const cc1101_tuning_t *reply_tuning)
{
    uint8_t state;
    if (!radio->io.arm_rx(radio->io.context)) {
        return false;
    }
    if (reply_tuning) {
        if (!cc1101_apply(radio->chip, reply_tuning)) {
            return false;
        }
        radio->tuning = *reply_tuning;
        return true;
    }
    return strobe(radio->chip, SRX) && wait_state(radio->chip, STATE_RX, &state);
}

static bool initial_matches(const iohc_controller_t *c, const iohc_wire_frame_t *initial)
{
    if (!iohc_frame_valid(initial->bytes, initial->size) || memcmp(initial->bytes + 5, c->own, 3)) {
        return false;
    }
    const uint8_t command = initial->bytes[COMMAND_OFFSET];
    if (c->phase == IOHC_WAIT_DISCOVERY) {
        const uint8_t discover[3] = {0, 0, 0x3b};
        return command == 0x28 && !memcmp(initial->bytes + 2, discover, 3);
    }
    return !memcmp(initial->bytes + 2, c->target, 3) &&
           ((c->phase == IOHC_WAIT_DISCOVERY_CONFIRM && command == 0x2c) ||
            (c->phase == IOHC_WAIT_KEY_CHALLENGE && command == 0x31) ||
            (c->phase == IOHC_WAIT_EXECUTE && initial->size == c->challenged.size &&
             !memcmp(initial->bytes, c->challenged.bytes, initial->size)));
}

/* Convert direct-mode edges to symbols. A long idle high can complete the last
 * UART cell, but only a CRC-valid frame can make it through the decoder. */
static bool inspect_capture(iohc_cc1101_t *radio, iohc_controller_t *controller,
                             const uint8_t *discovery_node, const void *words, size_t count,
                             iohc_wire_frame_t *next, iohc_wire_frame_t *heard, iohc_reply_t *accepted)
{
    const uint32_t bitrate = radio->tuning.actual.bitrate;
    size_t bits = 0;
    for (size_t i = 0; i <= count; ++i) {
        uint32_t item = 0;
        if (i < count) {
            memcpy(&item, (const uint8_t *)words + i * sizeof(item), sizeof(item));
        }
        for (unsigned half = 0; half < 2; ++half, item >>= 16) {
            const uint32_t ticks = item & 0x7fff;
            const bool high = (item & 0x8000) != 0;
            const uint32_t scaled = ticks * bitrate;
            uint32_t run = (scaled + IOHC_RADIO_TICK_HZ / 2) / IOHC_RADIO_TICK_HZ;
            const int32_t error = (int32_t)scaled - (int32_t)(run * IOHC_RADIO_TICK_HZ);
            const bool long_mark = high && run > 9;
            if (long_mark) {
                run = 10;
            }
            if (run && bits + run <= IOHC_RADIO_MAX_SYMBOLS &&
                (long_mark || (run <= 9 && error >= -400000 && error <= 400000))) {
                while (run--) {
                    if (bits % 8 == 0) {
                        radio->packed[bits / 8] = 0;
                    }
                    if (high) {
                        radio->packed[bits / 8] |= (uint8_t)(0x80u >> (bits % 8));
                    }
                    ++bits;
                }
                if (!long_mark) {
                    continue;
                }
            }
            for (size_t pos = 0; (pos = iohc_find_frame(radio->packed, bits, pos, heard)) != 0;) {
                if (controller) {
                    *accepted = iohc_accept_reply(controller, heard->bytes, heard->size, next);
                    if (*accepted != IOHC_IGNORED) {
                        return true;
                    }
                } else {
                    uint8_t candidate[IOHC_NODE_SIZE];
                    if (iohc_discovery_candidate(discovery_node, heard->bytes, heard->size, candidate)) {
                        return true;
                    }
                }
            }
            bits = 0;
        }
    }
    return false;
}

static bool valid_plan(const iohc_cc1101_t *radio, const iohc_radio_exchange_t *plan)
{
    return radio->ready && radio->io.now_us && radio->io.waveform && radio->io.arm_rx &&
           radio->io.capture && radio->io.cancel_rx && radio->io.release_tx &&
           plan->initial_preamble_bytes && plan->initial_preamble_bytes <= IOHC_MAX_PREAMBLE_BYTES &&
           (!plan->reply_tuning || supported_tuning(plan->reply_tuning));
}

static iohc_radio_result_t run(iohc_cc1101_t *radio, iohc_controller_t *controller,
                                const uint8_t *discovery_node, const iohc_wire_frame_t *initial,
                                const iohc_radio_exchange_t *plan, iohc_wire_frame_t *reply)
{
    iohc_wire_frame_t next = *initial, heard;
    size_t preamble = plan->initial_preamble_bytes;
    const cc1101_tuning_t *reply_tuning = plan->reply_tuning;
    iohc_radio_result_t result;
    for (;;) {
        const send_result_t sent = send(radio, &next, preamble, plan->deadline_us);
        if (sent != SEND_OK) {
            result = sent == SEND_EXPIRED ? IOHC_RADIO_TIMEOUT :
                     sent == SEND_DENIED ? IOHC_RADIO_TX_DENIED : IOHC_RADIO_IO_ERROR;
            break;
        }
        if (!resume_rx(radio, reply_tuning)) {
            result = IOHC_RADIO_IO_ERROR;
            break;
        }
        reply_tuning = NULL;
        iohc_reply_t accepted = IOHC_IGNORED;
        for (;;) {
            if (radio->io.now_us(radio->io.context) >= plan->deadline_us) {
                result = IOHC_RADIO_TIMEOUT;
                goto finish;
            }
            const void *words;
            size_t count;
            const iohc_capture_result_t capture =
                radio->io.capture(radio->io.context, plan->deadline_us, &words, &count);
            if (capture != IOHC_CAPTURE_READY) {
                result = capture == IOHC_CAPTURE_TIMEOUT ? IOHC_RADIO_TIMEOUT : IOHC_RADIO_IO_ERROR;
                goto finish;
            }
            if (count > IOHC_RADIO_MAX_WORDS || (count && !words)) {
                result = IOHC_RADIO_IO_ERROR;
                goto finish;
            }
            if (radio->io.now_us(radio->io.context) >= plan->deadline_us) {
                result = IOHC_RADIO_TIMEOUT;
                goto finish;
            }
            if (inspect_capture(radio, controller, discovery_node, words, count, &next, &heard, &accepted)) {
                break;
            }
            if (!radio->io.arm_rx(radio->io.context)) {
                result = IOHC_RADIO_IO_ERROR;
                goto finish;
            }
        }
        if (!controller) {
            *reply = heard;
            result = IOHC_RADIO_DISCOVERY_REPLY;
            break;
        }
        if (accepted == IOHC_NEXT_FRAME) {
            preamble = (next.bytes[0] & START_FLAG) ? plan->initial_preamble_bytes :
                       plan->continuation_preamble_bytes;
            continue;
        }
        if (accepted != IOHC_CRYPTO_ERROR) {
            *reply = heard;
        }
        switch (accepted) {
        case IOHC_ENROLLED: result = IOHC_RADIO_ENROLLED; break;
        case IOHC_EXECUTE_REPLY: result = IOHC_RADIO_EXECUTE_REPLY; break;
        case IOHC_REFUSED: result = IOHC_RADIO_REFUSED; break;
        default: result = IOHC_RADIO_CRYPTO_ERROR; break;
        }
        break;
    }

finish:
    if (!radio->io.cancel_rx(radio->io.context) || result == IOHC_RADIO_IO_ERROR) {
        fault(radio);
        result = IOHC_RADIO_IO_ERROR;
    }
    if (controller) {
        iohc_cancel_exchange(controller);
    }
    return result;
}

iohc_radio_result_t iohc_cc1101_discover(iohc_cc1101_t *radio, const uint8_t own[IOHC_NODE_SIZE],
                                         const iohc_radio_exchange_t *plan,
                                         iohc_wire_frame_t *reply)
{
    iohc_wire_frame_t request;
    if (!valid_plan(radio, plan) || !iohc_discovery_request(own, &request)) {
        return IOHC_RADIO_INVALID;
    }
    return run(radio, NULL, own, &request, plan, reply);
}

iohc_radio_result_t iohc_cc1101_exchange(iohc_cc1101_t *radio, iohc_controller_t *controller,
                                         const iohc_wire_frame_t *initial,
                                         const iohc_radio_exchange_t *plan,
                                         iohc_wire_frame_t *reply)
{
    if (!valid_plan(radio, plan) || !initial_matches(controller, initial) ||
        !plan->continuation_preamble_bytes || plan->continuation_preamble_bytes > IOHC_MAX_PREAMBLE_BYTES) {
        return IOHC_RADIO_INVALID;
    }
    return run(radio, controller, NULL, initial, plan, reply);
}
