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

static iohc_send_result_t send(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame,
                           size_t preamble, uint64_t deadline)
{
    size_t words;
    uint8_t state;
    if (!prepare(radio, frame, preamble, &words, deadline) ||
        radio->io.now_us(radio->io.context) >= deadline) {
        return IOHC_SEND_EXPIRED;
    }
    if (!cc1101_state(radio->chip, &state) || state != STATE_RX) {
        return IOHC_SEND_FAULT;
    }
    if (radio->io.now_us(radio->io.context) >= deadline) {
        return IOHC_SEND_EXPIRED;
    }
    if (!strobe(radio->chip, STX)) {
        return IOHC_SEND_FAULT;
    }
    if (!wait_state(radio->chip, STATE_TX, &state)) {
        return state == STATE_RX ? IOHC_SEND_DENIED : IOHC_SEND_FAULT;
    }
    const bool sent = radio->io.waveform(radio->io.context, radio->waveform, words, deadline);
    if (!strobe(radio->chip, SIDLE) || !wait_state(radio->chip, STATE_IDLE, &state) || !sent) {
        return IOHC_SEND_FAULT;
    }
    return IOHC_SEND_OK;
}

iohc_radio_result_t iohc_cc1101_probe(iohc_cc1101_t *radio, const uint8_t own[3],
                                     size_t preamble, uint64_t deadline)
{
    iohc_wire_frame_t request;
    if (!radio->ready || !radio->io.now_us || !radio->io.waveform || !radio->io.release_tx ||
        preamble < 4 || preamble > IOHC_MAX_PREAMBLE_BYTES || !iohc_discovery_request(own, &request))
        return IOHC_RADIO_INVALID;
    switch (send(radio, &request, preamble, deadline)) {
    case IOHC_SEND_OK: return IOHC_RADIO_PROBE_SENT;
    case IOHC_SEND_DENIED: return IOHC_RADIO_TX_DENIED;
    case IOHC_SEND_EXPIRED: return IOHC_RADIO_TIMEOUT;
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

iohc_send_result_t iohc_cc1101_send_oneway(iohc_cc1101_t *radio, const iohc_wire_frame_t *frame,
                                           uint64_t deadline)
{
    if (!radio->ready || !radio->io.now_us || !radio->io.waveform || !radio->io.release_tx ||
        !frame->size || !(frame->bytes[0] & 0x20)) return IOHC_SEND_FAULT;

    /* The working Situo showed about 506 alternating bits before sync in HW-085.
     * Use a 512-bit lead-in to allow for the start of the burst lost in capture. */
    const iohc_send_result_t result = send(radio, frame, 64, deadline);
    uint8_t state;
    if (result == IOHC_SEND_FAULT ||
        (result == IOHC_SEND_OK &&
         (!strobe(radio->chip, SRX) || !wait_state(radio->chip, STATE_RX, &state)))) {
        fault(radio);
        return IOHC_SEND_FAULT;
    }
    return result;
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

enum { RX_FRAME_TAIL = 24 + IOHC_MAX_FRAME * 10 };

typedef bool (*rx_inspector_t)(iohc_cc1101_t *radio, size_t bits, size_t boundary, void *context);

typedef struct {
    iohc_controller_t *controller;
    const uint8_t *discovery_node;
    iohc_wire_frame_t *next, *heard;
    iohc_reply_t *accepted;
    iohc_exchange_stage_t *stage;
    uint64_t tx_end_us;
} exchange_rx_t;

static bool inspect_reply(iohc_cc1101_t *radio, size_t bits, size_t boundary, void *context)
{
    (void)boundary;
    exchange_rx_t *rx = context;
    for (size_t pos = 0; (pos = iohc_find_frame(radio->packed, bits, pos, rx->heard)) != 0;) {
        if (rx->controller) {
            if (rx->stage) {
                ++rx->stage->valid_candidates;
                rx->stage->addressed_candidates +=
                    !memcmp(rx->heard->bytes + 2, rx->controller->own, IOHC_NODE_SIZE) &&
                    !memcmp(rx->heard->bytes + 5, rx->controller->target, IOHC_NODE_SIZE);
                rx->stage->discovery_candidates += rx->heard->bytes[COMMAND_OFFSET] == 0x29;
            }
            *rx->accepted = iohc_accept_reply(rx->controller, rx->heard->bytes, rx->heard->size,
                                             rx->next);
            if (*rx->accepted != IOHC_IGNORED) {
                if (rx->stage) {
                    rx->stage->accepted_command = rx->heard->bytes[COMMAND_OFFSET];
                    rx->stage->acceptance = *rx->accepted;
                    rx->stage->accepted_after_tx_us = radio->io.now_us(radio->io.context) - rx->tx_end_us;
                }
                return true;
            }
        } else {
            uint8_t candidate[IOHC_NODE_SIZE];
            if (iohc_discovery_candidate(rx->discovery_node, rx->heard->bytes, rx->heard->size,
                                         candidate)) return true;
        }
    }
    return false;
}

static bool inspect_split_frame(iohc_cc1101_t *radio, size_t bits, size_t boundary, void *context)
{
    if (!boundary || bits <= boundary) return false;
    iohc_wire_frame_t *frame = context;
    for (size_t end = 0; (end = iohc_find_passive_frame(radio->packed, bits, end, frame)) != 0;) {
        const size_t start = end - (24 + frame->size * 10);
        if (start < boundary && end > boundary) return true;
    }
    return false;
}

/* Preserve enough bits for a sync marker and maximum frame across chunks. */
static size_t keep_rx_tail(iohc_cc1101_t *radio, size_t *bits)
{
    if (*bits <= RX_FRAME_TAIL) return 0;
    const size_t discard = (*bits - RX_FRAME_TAIL) / 8;
    *bits -= discard * 8;
    memmove(radio->packed, radio->packed + discard, (*bits + 7) / 8);
    return discard * 8;
}

static bool inspect_capture(iohc_cc1101_t *radio, const void *words, size_t count,
                            bool final, size_t *bits, rx_inspector_t inspect, void *context)
{
    size_t boundary = *bits;
    const uint32_t bitrate = radio->tuning.actual.bitrate;
    for (size_t i = 0; i < count; ++i) {
        uint32_t item;
        memcpy(&item, (const uint8_t *)words + i * sizeof(item), sizeof(item));
        for (unsigned half = 0; half < 2; ++half, item >>= 16) {
            const uint32_t ticks = item & 0x7fff;
            const bool high = (item & 0x8000) != 0;
            const uint32_t scaled = ticks * bitrate;
            uint32_t run = (scaled + IOHC_RADIO_TICK_HZ / 2) / IOHC_RADIO_TICK_HZ;
            const int32_t error = (int32_t)scaled - (int32_t)(run * IOHC_RADIO_TICK_HZ);
            const bool long_mark = high && run > 9;
            if (long_mark) run = 10;
            if (run && (long_mark || (run <= 9 && error >= -400000 && error <= 400000))) {
                if (*bits + run > IOHC_RADIO_MAX_SYMBOLS) {
                    if (inspect(radio, *bits, boundary, context)) {
                        return true;
                    }
                    const size_t discarded = keep_rx_tail(radio, bits);
                    boundary = discarded < boundary ? boundary - discarded : 0;
                }
                while (run--) {
                    uint8_t *byte = &radio->packed[*bits / 8];
                    const uint8_t mask = (uint8_t)(0x80u >> (*bits % 8));
                    if (*bits % 8 == 0) *byte = 0;
                    if (high) *byte |= mask;
                    ++*bits;
                }
                if (!long_mark) continue;
            }
            if (inspect(radio, *bits, boundary, context)) return true;
            *bits = 0;
            boundary = 0;
        }
    }
    if (inspect(radio, *bits, boundary, context)) return true;
    if (final) *bits = 0;
    else keep_rx_tail(radio, bits);
    return false;
}

bool iohc_cc1101_passive_split(iohc_cc1101_t *radio, const void *words, size_t count,
                               bool final, bool discontinuity, size_t *bits,
                               iohc_wire_frame_t *frame)
{
    if (discontinuity) *bits = 0;
    if (!inspect_capture(radio, words, count, final, bits, inspect_split_frame, frame)) return false;
    *bits = 0;
    return true;
}

static bool valid_plan(const iohc_cc1101_t *radio, const iohc_radio_exchange_t *plan)
{
    return radio->ready && radio->io.now_us && radio->io.waveform && radio->io.arm_rx &&
           radio->io.capture && radio->io.cancel_rx && radio->io.release_tx &&
           plan->initial_preamble_bytes && plan->initial_preamble_bytes <= IOHC_MAX_PREAMBLE_BYTES &&
           (!plan->reply_tuning || supported_tuning(plan->reply_tuning));
}

static iohc_exchange_stage_t *start_stage(iohc_exchange_diagnostics_t *diagnostics,
                                             const iohc_controller_t *controller, uint8_t command)
{
    if (!diagnostics) return NULL;
    if (diagnostics->count == IOHC_EXCHANGE_DIAG_STAGES) {
        ++diagnostics->omitted;
        return NULL;
    }
    iohc_exchange_stage_t *stage = &diagnostics->stages[diagnostics->count++];
    *stage = (iohc_exchange_stage_t){
        .tx_command = command,
        .phase = controller ? controller->phase : IOHC_EXCHANGE_IDLE,
    };
    return stage;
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
        const uint32_t confirm_wait = controller && controller->phase == IOHC_WAIT_DISCOVERY_CONFIRM
                                      ? plan->discovery_confirm_wait_us : 0;
        iohc_exchange_stage_t *stage = start_stage(controller ? plan->diagnostics : NULL,
                                                     controller, next.bytes[COMMAND_OFFSET]);
        if (stage) stage->tx_frequency_hz = radio->tuning.actual.frequency_hz;
        const iohc_send_result_t sent = send(radio, &next, preamble, plan->deadline_us);
        if (stage) stage->tx_result = sent;
        if (sent != IOHC_SEND_OK) {
            result = sent == IOHC_SEND_EXPIRED ? IOHC_RADIO_TIMEOUT :
                     sent == IOHC_SEND_DENIED ? IOHC_RADIO_TX_DENIED : IOHC_RADIO_IO_ERROR;
            break;
        }
        const uint64_t tx_end_us = stage || confirm_wait ? radio->io.now_us(radio->io.context) : 0;
        if (!resume_rx(radio, reply_tuning)) {
            result = IOHC_RADIO_IO_ERROR;
            break;
        }
        if (stage) {
            stage->rx_armed = true;
            stage->rx_frequency_hz = radio->tuning.actual.frequency_hz;
            stage->rx_after_tx_us = radio->io.now_us(radio->io.context) - tx_end_us;
        }
        reply_tuning = NULL;
        iohc_reply_t accepted = IOHC_IGNORED;
        exchange_rx_t rx = {controller, discovery_node, &next, &heard, &accepted, stage, tx_end_us};
        uint64_t receive_deadline = plan->deadline_us;
        if (confirm_wait && tx_end_us < receive_deadline && confirm_wait < receive_deadline - tx_end_us) {
            receive_deadline = tx_end_us + confirm_wait;
        }
        size_t bits = 0;
        bool received = false;
        while (radio->io.now_us(radio->io.context) < receive_deadline) {
            const void *words;
            size_t count;
            bool discontinuity;
            const iohc_capture_result_t capture =
                radio->io.capture(radio->io.context, receive_deadline, &words, &count, &discontinuity);
            const bool final = capture == IOHC_CAPTURE_READY;
            if (capture == IOHC_CAPTURE_TIMEOUT) break;
            if (!final && capture != IOHC_CAPTURE_MORE) {
                result = IOHC_RADIO_IO_ERROR;
                goto finish;
            }
            if (count > IOHC_RADIO_MAX_WORDS || (count && !words)) {
                result = IOHC_RADIO_IO_ERROR;
                goto finish;
            }
            if (radio->io.now_us(radio->io.context) >= receive_deadline) break;
            if (stage) {
                ++stage->chunks;
                stage->partial += !final;
                stage->empty += count == 0;
                stage->gaps += discontinuity;
            }
            if (discontinuity) bits = 0;
            if (inspect_capture(radio, words, count, final, &bits, inspect_reply, &rx)) {
                if (!final && accepted == IOHC_NEXT_FRAME && !radio->io.cancel_rx(radio->io.context)) {
                    result = IOHC_RADIO_IO_ERROR;
                    goto finish;
                }
                received = true;
                break;
            }
            if (final && !radio->io.arm_rx(radio->io.context)) {
                result = IOHC_RADIO_IO_ERROR;
                goto finish;
            }
        }
        if (!received) {
            if (receive_deadline == plan->deadline_us ||
                radio->io.now_us(radio->io.context) >= plan->deadline_us) {
                result = IOHC_RADIO_TIMEOUT;
                break;
            }
            if (!radio->io.cancel_rx(radio->io.context) ||
                !iohc_discovery_confirm_timeout(controller, &next)) {
                result = IOHC_RADIO_IO_ERROR;
                break;
            }
            if (stage) stage->confirm_timed_out = true;
            accepted = IOHC_NEXT_FRAME;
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
    if (plan->diagnostics) *plan->diagnostics = (iohc_exchange_diagnostics_t){0};
    if (!valid_plan(radio, plan) || !initial_matches(controller, initial) ||
        !plan->continuation_preamble_bytes || plan->continuation_preamble_bytes > IOHC_MAX_PREAMBLE_BYTES) {
        return IOHC_RADIO_INVALID;
    }
    return run(radio, controller, NULL, initial, plan, reply);
}
