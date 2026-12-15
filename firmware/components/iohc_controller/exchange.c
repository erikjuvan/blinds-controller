/* io-homecontrol exchange and IV construction adapted from Home IO Control.
 * See LICENSE.home-io-control and docs/RESOURCES.md for the pinned source. */
#include "iohc_controller.h"

#include <string.h>

enum {
    START = 0x40, END = 0x80, LOW_POWER = 0x20,
    EXECUTE = 0x00, EXECUTE_RESPONSE = 0x04, ERROR_RESPONSE = 0xfe,
    DISCOVER = 0x28, DISCOVER_RESPONSE = 0x29,
    DISCOVER_CONFIRM = 0x2c, DISCOVER_CONFIRM_ACK = 0x2d,
    KEY_INIT = 0x31, KEY_TRANSFER = 0x32, KEY_CONFIRM = 0x33,
    CHALLENGE = 0x3c, CHALLENGE_RESPONSE = 0x3d,
    CHALLENGE_SIZE = 6,
    COMMAND_OFFSET = 8, DATA_OFFSET = 9, FRAME_OVERHEAD = 11,
};

static const uint8_t discover_address[] = {0, 0, 0x3b};
static const uint8_t transfer_key[16] = {
    0x34, 0xc3, 0x46, 0x6e, 0xd8, 0x8f, 0x4e, 0x8e,
    0x16, 0xaa, 0x47, 0x39, 0x49, 0x88, 0x43, 0x73,
};

static bool individual(const uint8_t address[3])
{
    /* Reject the 00:00:xx group space and the all-ones sentinel. */
    return (address[0] || address[1]) &&
           !(address[0] == 0xff && address[1] == 0xff && address[2] == 0xff);
}

bool iohc_controller_init(iohc_controller_t *controller, const uint8_t own[3],
                          const uint8_t target[3], const uint8_t key[16], bool enrolled,
                          bool low_power, iohc_encrypt_block_t encrypt)
{
    if (!individual(own) || !individual(target) || !memcmp(own, target, 3) || !encrypt) {
        return false;
    }
    *controller = (iohc_controller_t){.encrypt = encrypt, .enrolled = enrolled,
                                      .low_power = low_power};
    memcpy(controller->own, own, 3);
    memcpy(controller->target, target, 3);
    memcpy(controller->key, key, 16);
    return true;
}

void iohc_cancel_exchange(iohc_controller_t *controller)
{
    controller->phase = IOHC_EXCHANGE_IDLE;
    memset(&controller->challenged, 0, sizeof(controller->challenged));
}

bool iohc_discovery_request(const uint8_t own[3], iohc_wire_frame_t *out)
{
    return individual(own) &&
           iohc_frame_build(out, START | END, 0, discover_address, own, DISCOVER, NULL, 0);
}

bool iohc_discovery_candidate(const uint8_t own[3], const uint8_t *bytes, size_t size,
                               uint8_t target[3])
{
    if (!iohc_frame_valid(bytes, size) || bytes[COMMAND_OFFSET] != DISCOVER_RESPONSE ||
        memcmp(bytes + 2, own, 3) || !individual(bytes + 5) || !memcmp(bytes + 5, own, 3)) {
        return false;
    }
    memcpy(target, bytes + 5, IOHC_NODE_SIZE);
    return true;
}

bool iohc_begin_pairing(iohc_controller_t *controller, bool confirm_discovery,
                        iohc_wire_frame_t *out)
{
    if (controller->phase != IOHC_EXCHANGE_IDLE || controller->enrolled ||
        !iohc_discovery_request(controller->own, out)) {
        return false;
    }
    controller->confirm_discovery = confirm_discovery;
    controller->phase = IOHC_WAIT_DISCOVERY;
    return true;
}

static bool execute(iohc_controller_t *controller, uint8_t main_parameter,
                    iohc_wire_frame_t *out)
{
    const uint8_t payload[] = {0x01, 0x63, main_parameter, 0, 0, 0};
    if (controller->phase != IOHC_EXCHANGE_IDLE || !controller->enrolled ||
        !iohc_frame_build(out, START, controller->low_power ? LOW_POWER : 0,
                          controller->target, controller->own, EXECUTE,
                          payload, sizeof(payload))) {
        return false;
    }
    controller->challenged = *out;
    controller->phase = IOHC_WAIT_EXECUTE;
    return true;
}

bool iohc_execute_position(iohc_controller_t *controller, unsigned closed_percent,
                            iohc_wire_frame_t *out)
{
    return closed_percent <= 100 && execute(controller, (uint8_t)(2 * closed_percent), out);
}

bool iohc_execute_stop(iohc_controller_t *controller, iohc_wire_frame_t *out)
{
    return execute(controller, 0xd2, out);
}

static void challenge_iv(const uint8_t *transcript, size_t size, const uint8_t challenge[6],
                         uint8_t iv[16])
{
    memset(iv, 0x55, 8);
    memcpy(iv, transcript, size < 8 ? size : 8);
    uint8_t first = 0, second = 0;
    for (size_t i = 0; i < size; ++i) {
        const uint8_t mixed = transcript[i] ^ second;
        const bool carry = (first & 0x80) != 0;
        first = (uint8_t)((first << 1) | (mixed >> 7));
        second = (uint8_t)(mixed << 1);
        if (carry) {
            first ^= 0x55;
            second ^= 0x5b;
        }
    }
    iv[8] = first;
    iv[9] = second;
    memcpy(iv + 10, challenge, CHALLENGE_SIZE);
}

/* Somfy one-way frame layouts from Home IO Control proto_commands.cpp
 * (ca3a646e7640f7bb36a4616d2369591559911e54). The caller supplies its own key. */
bool iohc_oneway_frame(iohc_wire_frame_t *out, iohc_oneway_action_t action,
                        const uint8_t own[3], const uint8_t key[16], uint16_t sequence,
                        iohc_encrypt_block_t encrypt)
{
    if (!individual(own) || !encrypt) return false;
    uint8_t iv[16], block[16];
    if (action == IOHC_1W_ADD) {
        for (size_t i = 0; i < sizeof(iv); ++i) iv[i] = own[i % IOHC_NODE_SIZE];
        if (!encrypt(transfer_key, iv, block)) return false;
        uint8_t payload[20];
        for (size_t i = 0; i < sizeof(block); ++i) payload[i] = block[i] ^ key[i];
        payload[16] = 2;  /* Somfy */
        payload[17] = 1;
        payload[18] = (uint8_t)(sequence >> 8);
        payload[19] = (uint8_t)sequence;
        return iohc_frame_build_oneway(out, own, 0, 0x30, payload, sizeof(payload));
    }

    uint8_t signed_data[9] = {EXECUTE, 1, 0x43, 0, 0, 0, 0, 0, 0};
    uint8_t control = 0;
    size_t signed_size = 7; /* Execute opcode and six plain parameters. */
    switch (action) {
    case IOHC_1W_UP: break;
    case IOHC_1W_DOWN: signed_data[3] = 0xc8; break;
    case IOHC_1W_STOP: signed_data[3] = 0xd2; break;
    case IOHC_1W_TILT_OPEN:
    case IOHC_1W_TILT_CLOSE: {
        /* Situo Venetian wheel frames from the Home IO Control corpus.
         * Keep current travel position (D200) and apply one relative FP3 step. */
        const uint16_t tilt_step = action == IOHC_1W_TILT_OPEN ? 0xcca2 : 0xcd2e;
        signed_data[3] = 0xd2;
        signed_data[5] = 0x20; /* FP3 present. */
        signed_data[6] = (uint8_t)(tilt_step >> 8);
        signed_data[7] = (uint8_t)tilt_step;
        signed_size = sizeof(signed_data);
        break;
    }
    case IOHC_1W_REMOVE:
        signed_data[0] = 0x39;
        signed_data[1] = 0;
        signed_size = 2;
        break;
    case IOHC_1W_OPEN_WINDOW:
        /* HW-088 and HW-094 show this authenticated 1W frame during the hold. */
        control = LOW_POWER;
        signed_data[0] = 0x2e;
        signed_data[1] = 0;
        signed_size = 2;
        break;
    default: return false;
    }
    const uint8_t tail[6] = {(uint8_t)(sequence >> 8), (uint8_t)sequence,
                             0x55, 0x55, 0x55, 0x55};
    challenge_iv(signed_data, signed_size, tail, iv);
    if (!encrypt(key, iv, block)) return false;
    uint8_t payload[sizeof(signed_data) - 1 + 2 + CHALLENGE_SIZE];
    const size_t parameter_size = signed_size - 1;
    memcpy(payload, signed_data + 1, parameter_size);
    memcpy(payload + parameter_size, tail, 2);
    memcpy(payload + parameter_size + 2, block, CHALLENGE_SIZE);
    return iohc_frame_build_oneway(out, own, control, signed_data[0], payload,
                                   parameter_size + 2 + CHALLENGE_SIZE);
}

static iohc_reply_t key_init(iohc_controller_t *controller, iohc_wire_frame_t *out)
{
    iohc_frame_build(out, START, LOW_POWER, controller->target, controller->own,
                     KEY_INIT, NULL, 0);
    controller->phase = IOHC_WAIT_KEY_CHALLENGE;
    return IOHC_NEXT_FRAME;
}

bool iohc_discovery_confirm_timeout(iohc_controller_t *controller, iohc_wire_frame_t *out)
{
    return controller->phase == IOHC_WAIT_DISCOVERY_CONFIRM &&
           key_init(controller, out) == IOHC_NEXT_FRAME;
}

static iohc_reply_t continue_pairing(iohc_controller_t *controller, iohc_wire_frame_t *out)
{
    if (!controller->confirm_discovery) {
        return key_init(controller, out);
    }
    iohc_frame_build(out, START, controller->low_power ? LOW_POWER : 0,
                     controller->target, controller->own, DISCOVER_CONFIRM, NULL, 0);
    controller->phase = IOHC_WAIT_DISCOVERY_CONFIRM;
    return IOHC_NEXT_FRAME;
}

iohc_reply_t iohc_pair_discovered(iohc_controller_t *controller, bool confirm_discovery,
                                  const uint8_t *bytes, size_t size, iohc_wire_frame_t *out)
{
    uint8_t candidate[IOHC_NODE_SIZE];
    if (controller->phase != IOHC_EXCHANGE_IDLE || controller->enrolled ||
        !iohc_discovery_candidate(controller->own, bytes, size, candidate) ||
        memcmp(candidate, controller->target, IOHC_NODE_SIZE)) {
        return IOHC_IGNORED;
    }
    controller->confirm_discovery = confirm_discovery;
    return continue_pairing(controller, out);
}

static iohc_reply_t key_transfer(iohc_controller_t *controller, const uint8_t *challenge,
                                iohc_wire_frame_t *out)
{
    const uint8_t command = KEY_INIT;
    uint8_t iv[16], wrapped[16];
    challenge_iv(&command, 1, challenge, iv);
    if (!controller->encrypt(transfer_key, iv, wrapped)) {
        iohc_cancel_exchange(controller);
        return IOHC_CRYPTO_ERROR;
    }
    for (size_t i = 0; i < sizeof(wrapped); ++i) {
        wrapped[i] ^= controller->key[i];
    }
    iohc_frame_build(out, 0, LOW_POWER, controller->target, controller->own,
                     KEY_TRANSFER, wrapped, sizeof(wrapped));
    controller->challenged = *out;
    controller->phase = IOHC_WAIT_KEY_CONFIRM;
    return IOHC_NEXT_FRAME;
}

static iohc_reply_t answer_challenge(iohc_controller_t *controller, const uint8_t *challenge,
                                    iohc_wire_frame_t *out, iohc_phase_t next)
{
    const iohc_wire_frame_t *request = &controller->challenged;
    uint8_t iv[16], response[16];
    challenge_iv(request->bytes + COMMAND_OFFSET, request->size - FRAME_OVERHEAD + 1,
                 challenge, iv);
    if (!controller->encrypt(controller->key, iv, response)) {
        iohc_cancel_exchange(controller);
        return IOHC_CRYPTO_ERROR;
    }
    iohc_frame_build(out, 0, LOW_POWER, controller->target, controller->own,
                     CHALLENGE_RESPONSE, response, CHALLENGE_SIZE);
    controller->phase = next;
    return IOHC_NEXT_FRAME;
}

iohc_reply_t iohc_accept_reply(iohc_controller_t *controller, const uint8_t *bytes,
                               size_t size, iohc_wire_frame_t *out)
{
    if (controller->phase == IOHC_EXCHANGE_IDLE || !iohc_frame_valid(bytes, size) ||
        memcmp(bytes + 2, controller->own, 3) || memcmp(bytes + 5, controller->target, 3)) {
        return IOHC_IGNORED;
    }
    const uint8_t command = bytes[COMMAND_OFFSET];
    const size_t payload_size = size - FRAME_OVERHEAD;
    const bool challenge = command == CHALLENGE && payload_size == CHALLENGE_SIZE;
    if (command == ERROR_RESPONSE && payload_size > 0) {
        iohc_cancel_exchange(controller);
        return IOHC_REFUSED;
    }

    switch (controller->phase) {
    case IOHC_WAIT_DISCOVERY:
        if (command == DISCOVER_RESPONSE) {
            return continue_pairing(controller, out);
        }
        break;
    case IOHC_WAIT_DISCOVERY_CONFIRM:
        if (command == DISCOVER_CONFIRM_ACK && payload_size == 0) {
            return key_init(controller, out);
        }
        break;
    case IOHC_WAIT_KEY_CHALLENGE:
        if (challenge) {
            return key_transfer(controller, bytes + DATA_OFFSET, out);
        }
        break;
    case IOHC_WAIT_KEY_CONFIRM:
    case IOHC_WAIT_KEY_CONFIRM_AFTER_AUTH:
        if (command == KEY_CONFIRM && payload_size == 0) {
            iohc_cancel_exchange(controller);
            controller->enrolled = true;
            return IOHC_ENROLLED;
        }
        if (challenge && controller->phase == IOHC_WAIT_KEY_CONFIRM) {
            return answer_challenge(controller, bytes + DATA_OFFSET, out,
                                    IOHC_WAIT_KEY_CONFIRM_AFTER_AUTH);
        }
        break;
    case IOHC_WAIT_EXECUTE:
    case IOHC_WAIT_EXECUTE_AFTER_AUTH:
        if (command == EXECUTE_RESPONSE && payload_size > 0) {
            iohc_cancel_exchange(controller);
            return IOHC_EXECUTE_REPLY;
        }
        if (challenge && controller->phase == IOHC_WAIT_EXECUTE) {
            return answer_challenge(controller, bytes + DATA_OFFSET, out,
                                    IOHC_WAIT_EXECUTE_AFTER_AUTH);
        }
        break;
    case IOHC_EXCHANGE_IDLE:
        break;
    }
    return IOHC_IGNORED;
}
