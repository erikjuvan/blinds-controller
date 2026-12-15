#include "iohc_controller.h"

#include <assert.h>
#include <string.h>

static const uint8_t own[] = {0x31, 0xba, 0xf7};
static const uint8_t target[] = {0x7f, 0x59, 0x58};
static const uint8_t other_motor[] = {0x81, 0x12, 0x34};
static const uint8_t key[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static const uint8_t challenge[] = {1, 2, 3, 4, 5, 6};

/* Fixed AES-128-ECB results generated separately with .NET AES. Verify the input
 * as well as output framing while keeping the native test dependency-free. */
static bool vector_encrypt(const uint8_t aes_key[16], const uint8_t iv[16], uint8_t output[16])
{
    const uint8_t key_iv[] = {0x31, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
                              0x00, 0x62, 1, 2, 3, 4, 5, 6};
    const uint8_t key_cipher[] = {0xb0, 0x19, 0x77, 0x24, 0x45, 0x57, 0x3d, 0x13,
                                  0xd7, 0xc9, 0x13, 0x28, 0x1f, 0xd9, 0xcd, 0xa6};
    const uint8_t execute_iv[] = {0x00, 0x01, 0x63, 0x0a, 0, 0, 0, 0x55,
                                  0x0c, 0x80, 1, 2, 3, 4, 5, 6};
    const uint8_t execute_cipher[] = {0x49, 0xf7, 0x6d, 0x25, 0x2c, 0xe5, 0x90, 0xd7,
                                      0x03, 0xc7, 0x4f, 0x5b, 0xb0, 0xb4, 0xff, 0x60};
    const uint8_t confirm_iv[] = {0x32, 0xb0, 0x18, 0x75, 0x27, 0x41, 0x52, 0x3b,
                                  0xa6, 0xa4, 1, 2, 3, 4, 5, 6};
    const uint8_t confirm_cipher[] = {0xd9, 0x46, 0x87, 0x41, 0x12, 0xab, 0x53, 0x82,
                                      0x42, 0xc1, 0x55, 0xc4, 0x13, 0x0e, 0xd2, 0xb6};
    const uint8_t transfer_key[] = {0x34, 0xc3, 0x46, 0x6e, 0xd8, 0x8f, 0x4e, 0x8e,
                                    0x16, 0xaa, 0x47, 0x39, 0x49, 0x88, 0x43, 0x73};
    if (!memcmp(aes_key, transfer_key, 16) && !memcmp(iv, key_iv, 16)) {
        memcpy(output, key_cipher, 16);
        return true;
    }
    if (!memcmp(aes_key, key, 16) && !memcmp(iv, execute_iv, 16)) {
        memcpy(output, execute_cipher, 16);
        return true;
    }
    if (!memcmp(aes_key, key, 16) && !memcmp(iv, confirm_iv, 16)) {
        memcpy(output, confirm_cipher, 16);
        return true;
    }
    return false;
}

static iohc_reply_t respond(iohc_controller_t *controller, const uint8_t source[3],
                             uint8_t command, const uint8_t *payload, size_t size,
                             iohc_wire_frame_t *out)
{
    iohc_wire_frame_t reply;
    assert(iohc_frame_build(&reply, 0x80, 0, own, source, command, payload, size));
    return iohc_accept_reply(controller, reply.bytes, reply.size, out);
}

static void check_packing(const iohc_wire_frame_t *frame)
{
    uint8_t packed[38];
    const size_t bits = iohc_pack_symbols(frame, 2, packed, sizeof(packed));
    assert(bits == 146);
    /* Two preamble bytes and the first 16 bits of the UART-wrapped ff 33. */
    const uint8_t prefix[] = {0x55, 0x55, 0x7f, 0xd9};
    assert(!memcmp(packed, prefix, sizeof(prefix)));
    assert(packed[4] >> 4 == 9);
    assert((packed[18] & 0x3f) == 0x3f);
    assert(!iohc_pack_symbols(frame, 2, packed, 18));
    assert(!iohc_pack_symbols(frame, 0, packed, sizeof(packed)));
    iohc_wire_frame_t decoded;
    assert(iohc_find_frame(packed, bits, 3, &decoded) == bits);
    assert(decoded.size == frame->size && !memcmp(decoded.bytes, frame->bytes, decoded.size));
    assert(!iohc_find_frame(packed, bits - 1, 0, &decoded));
    assert(!iohc_find_frame(packed, bits, 13, &decoded));
    assert(iohc_pack_symbols(frame, 2, packed + 19, 19) == bits);
    packed[5] ^= 0x40; /* Flip one data bit in the first frame and leave its CRC intact. */
    assert(!iohc_find_frame(packed, bits, 0, &decoded));
    assert(iohc_find_frame(packed, 152 + bits, 0, &decoded) == 152 + bits);
}

static void check_rmt(void)
{
    const uint8_t alternating = 0x55;
    uint32_t words[4];
    assert(iohc_prepare_rmt(&alternating, 8, 1000000, 38400, words, 4) == 4);
    uint32_t elapsed = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const uint32_t half = (words[i / 2] >> (16 * (i % 2))) & 0xffff;
        assert((half >> 15) == i % 2);
        elapsed += half & 0x7fff;
        assert(elapsed == ((i + 1) * 1000000 + 19200) / 38400);
    }
    assert(!iohc_prepare_rmt(&alternating, 8, 1000000, 38400, words, 3));
    assert(iohc_prepare_rmt(&alternating, 3, 1000000, 38400, words, 2) == 2);
    assert(words[1] == 26); /* Final low run, followed by the terminator half. */
    const uint8_t constant = 0xff;
    assert(iohc_prepare_rmt(&constant, 8, 8000000, 1000, words, 1) == 1);
    assert(words[0] == ((uint32_t)(0x8000 | (64000 - 0x7fff)) << 16 | 0xffff));
}

static void check_pairing(iohc_controller_t *controller, bool confirm_discovery)
{
    /* Header and command from the public J406 case. CRC calculated independently
     * with the existing Python decoder, since the capture logs omit CRC. */
    const uint8_t discover[] = {0xc8, 0, 0, 0, 0x3b, 0x31, 0xba, 0xf7, 0x28, 0x78, 0xfb};
    const uint8_t init[] = {0x48, 0x20, 0x7f, 0x59, 0x58, 0x31, 0xba, 0xf7,
                             0x31, 0xca, 0xd5};
    const uint8_t discovered[] = {0x08, 0x80, 0x7f, 0x59, 0x58, 2, 0xdc, 0, 0x0e};
    const uint8_t wrapped[] = {0xb0, 0x18, 0x75, 0x27, 0x41, 0x52, 0x3b, 0x14,
                               0xdf, 0xc0, 0x19, 0x23, 0x13, 0xd4, 0xc3, 0xa9};
    iohc_wire_frame_t out;
    assert(!iohc_execute_stop(controller, &out));
    if (confirm_discovery) {
        assert(iohc_discovery_request(own, &out));
        assert(out.size == sizeof(discover) && !memcmp(out.bytes, discover, sizeof(discover)));
        iohc_wire_frame_t reply;
        uint8_t candidate[IOHC_NODE_SIZE];
        assert(iohc_frame_build(&reply, 0xc0, 0, own, other_motor, 0x29, discovered, sizeof(discovered)));
        assert(iohc_discovery_candidate(own, reply.bytes, reply.size, candidate));
        assert(!memcmp(candidate, other_motor, sizeof(candidate)));
        assert(iohc_pair_discovered(controller, true, reply.bytes, reply.size, &out) == IOHC_IGNORED);
        assert(iohc_frame_build(&reply, 0xc0, 0, own, target, 0x29, discovered, sizeof(discovered)));
        assert(iohc_pair_discovered(controller, true, reply.bytes, reply.size, &out) == IOHC_NEXT_FRAME);
        assert(out.bytes[8] == 0x2c);
        assert(respond(controller, target, 0x33, NULL, 0, &out) == IOHC_IGNORED);
        assert(respond(controller, target, 0x2d, NULL, 0, &out) == IOHC_NEXT_FRAME);
    } else {
        assert(iohc_begin_pairing(controller, false, &out));
        assert(out.size == sizeof(discover) && !memcmp(out.bytes, discover, sizeof(discover)));
        check_packing(&out);
        assert(respond(controller, other_motor, 0x29, discovered, sizeof(discovered), &out) == IOHC_IGNORED);
        assert(respond(controller, target, 0x29, discovered, sizeof(discovered), &out) == IOHC_NEXT_FRAME);
    }
    assert(out.size == sizeof(init) && !memcmp(out.bytes, init, sizeof(init)));
    assert(respond(controller, target, 0x33, NULL, 0, &out) == IOHC_IGNORED);
    assert(respond(controller, target, 0x3c, challenge, 5, &out) == IOHC_IGNORED);
    assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_NEXT_FRAME);
    assert(out.size == 27 && out.bytes[8] == 0x32 && !memcmp(out.bytes + 9, wrapped, sizeof(wrapped)));
    iohc_wire_frame_t bad_reply;
    assert(iohc_frame_build(&bad_reply, 0x80, 0, own, target, 0x33, NULL, 0));
    bad_reply.bytes[10] ^= 0x80;
    assert(iohc_accept_reply(controller, bad_reply.bytes, bad_reply.size, &out) == IOHC_IGNORED);
    assert(respond(controller, other_motor, 0x33, NULL, 0, &out) == IOHC_IGNORED);
    if (confirm_discovery) {
        const uint8_t mac[] = {0xd9, 0x46, 0x87, 0x41, 0x12, 0xab};
        assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_NEXT_FRAME);
        assert(out.size == 17 && out.bytes[8] == 0x3d && !memcmp(out.bytes + 9, mac, sizeof(mac)));
        assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_IGNORED);
    }
    assert(!controller->enrolled);
    assert(respond(controller, target, 0x33, NULL, 0, &out) == IOHC_ENROLLED);
    assert(controller->enrolled && controller->phase == IOHC_EXCHANGE_IDLE);
}

static void check_motion(iohc_controller_t *controller)
{
    const uint8_t move[] = {0x4e, 0, 0x7f, 0x59, 0x58, 0x31, 0xba, 0xf7,
                             0, 0x01, 0x63, 0x0a, 0, 0, 0, 0x29, 0xc7};
    const uint8_t mac[] = {0x49, 0xf7, 0x6d, 0x25, 0x2c, 0xe5};
    const uint8_t stop[] = {0x4e, 0, 0x7f, 0x59, 0x58, 0x31, 0xba, 0xf7,
                             0, 0x01, 0x63, 0xd2, 0, 0, 0, 0x89, 0xda};
    const uint8_t accepted[] = {0x04, 0x80, 0x0a, 0, 0, 0};
    const uint8_t denied[] = {0x38};
    iohc_wire_frame_t out;
    assert(!iohc_begin_pairing(controller, false, &out));
    assert(!iohc_execute_position(controller, 101, &out));
    assert(iohc_execute_position(controller, 5, &out));
    assert(out.size == sizeof(move) && !memcmp(out.bytes, move, sizeof(move)));
    assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_NEXT_FRAME);
    assert(out.size == 17 && out.bytes[8] == 0x3d && !memcmp(out.bytes + 9, mac, sizeof(mac)));
    assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_IGNORED);
    assert(respond(controller, target, 0x04, accepted, sizeof(accepted), &out) == IOHC_EXECUTE_REPLY);
    assert(iohc_execute_stop(controller, &out));
    assert(out.size == sizeof(stop) && !memcmp(out.bytes, stop, sizeof(stop)));
    assert(respond(controller, target, 0xfe, denied, sizeof(denied), &out) == IOHC_REFUSED);
    assert(controller->enrolled && controller->phase == IOHC_EXCHANGE_IDLE);
    assert(iohc_execute_stop(controller, &out));
    assert(respond(controller, target, 0x3c, challenge, sizeof(challenge), &out) == IOHC_CRYPTO_ERROR);
    assert(controller->phase == IOHC_EXCHANGE_IDLE);
    assert(iohc_execute_stop(controller, &out));
    iohc_cancel_exchange(controller);
    assert(respond(controller, target, 0x04, accepted, sizeof(accepted), &out) == IOHC_IGNORED);
}

static bool oneway_vector_encrypt(const uint8_t aes_key[16], const uint8_t iv[16], uint8_t output[16])
{
    /* STOP, tilt, opener and enrollment fixtures with independently computed AES results. */
    const uint8_t stop_iv[] = {0, 1, 0x43, 0xd2, 0, 0, 0, 0x55,
                               5, 0, 5, 0x99, 0x55, 0x55, 0x55, 0x55};
    const uint8_t stop_cipher[] = {0x4e, 0x4e, 0xad, 0xce, 0x2a, 0x75, 0x0e, 0xa7,
                                   0x54, 0x73, 0x46, 0x31, 0xc8, 0x38, 0x85, 0x1f};
    const uint8_t add_iv[] = {0x38, 0x57, 0x62, 0x38, 0x57, 0x62, 0x38, 0x57,
                              0x62, 0x38, 0x57, 0x62, 0x38, 0x57, 0x62, 0x38};
    const uint8_t add_cipher[] = {0x32, 0xc8, 0x60, 0xed, 0x9a, 0x2d, 0xac, 0xd2,
                                  0x2f, 0xf2, 0x60, 0xe5, 0x77, 0x11, 0x2a, 0x30};
    const uint8_t tilt_open_iv[] = {0, 1, 0x43, 0xd2, 0, 0x20, 0xcc, 0xa2,
                                    0x12, 0xe8, 5, 0x99, 0x55, 0x55, 0x55, 0x55};
    const uint8_t tilt_open_cipher[] = {0xdd, 0x7a, 0x7b, 0x5c, 0x99, 0x4f, 0x70, 0x2a,
                                        0x9f, 0x37, 0xb7, 0xe2, 0x72, 0x52, 0x6f, 0xf4};
    const uint8_t tilt_close_iv[] = {0, 1, 0x43, 0xd2, 0, 0x20, 0xcd, 0x2e,
                                     0x10, 0xd0, 5, 0x99, 0x55, 0x55, 0x55, 0x55};
    const uint8_t tilt_close_cipher[] = {0x2a, 0x65, 0x2f, 0xc8, 0x27, 0xf5, 0x05, 0x0b,
                                         0xc0, 0xf1, 0x62, 0xaf, 0xd4, 0x6f, 0xc5, 0x46};
    const uint8_t window_iv[] = {0x2e, 0, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55,
                                 0, 0xb8, 5, 0x99, 0x55, 0x55, 0x55, 0x55};
    const uint8_t window_cipher[] = {0x5d, 0xbe, 0x88, 0x88, 0xec, 0x96, 0x84, 0x62,
                                     0x97, 0x88, 0xa5, 0x63, 0x3d, 0x05, 0xc4, 0xaf};
    if (!memcmp(aes_key, key, sizeof(key)) && !memcmp(iv, window_iv, sizeof(window_iv))) {
        memcpy(output, window_cipher, sizeof(window_cipher));
        return true;
    }
    if (!memcmp(aes_key, key, sizeof(key)) && !memcmp(iv, stop_iv, sizeof(stop_iv))) {
        memcpy(output, stop_cipher, sizeof(stop_cipher));
        return true;
    }
    if (memcmp(aes_key, key, sizeof(key)) && !memcmp(iv, add_iv, sizeof(add_iv))) {
        memcpy(output, add_cipher, sizeof(add_cipher));
        return true;
    }
    if (!memcmp(aes_key, key, sizeof(key)) && !memcmp(iv, tilt_open_iv, sizeof(tilt_open_iv))) {
        memcpy(output, tilt_open_cipher, sizeof(tilt_open_cipher));
        return true;
    }
    if (!memcmp(aes_key, key, sizeof(key)) && !memcmp(iv, tilt_close_iv, sizeof(tilt_close_iv))) {
        memcpy(output, tilt_close_cipher, sizeof(tilt_close_cipher));
        return true;
    }
    return false;
}

static void check_oneway(void)
{
    const uint8_t source[] = {0x38, 0x57, 0x62};
    const uint8_t stop[] = {0xf6, 0, 0, 0, 0x3f, 0x38, 0x57, 0x62, 0, 1, 0x43, 0xd2,
                             0, 0, 0, 5, 0x99, 0x4e, 0x4e, 0xad, 0xce, 0x2a, 0x75, 0x97, 0x12};
    const uint8_t add[] = {0xfc, 0, 0, 0, 0x3f, 0x38, 0x57, 0x62, 0x30, 0x32, 0xc9, 0x62,
                            0xee, 0x9e, 0x28, 0xaa, 0xd5, 0x27, 0xfb, 0x6a, 0xee, 0x7b,
                            0x1c, 0x24, 0x3f, 2, 1, 5, 0x99, 0x60, 0xad};
    const uint8_t tilt_open[] = {0xf8, 0, 0, 0, 0x3f, 0x38, 0x57, 0x62, 0, 1, 0x43, 0xd2,
                                  0, 0x20, 0xcc, 0xa2, 0, 5, 0x99, 0xdd, 0x7a, 0x7b,
                                  0x5c, 0x99, 0x4f, 0x6b, 0x6d};
    const uint8_t tilt_close[] = {0xf8, 0, 0, 0, 0x3f, 0x38, 0x57, 0x62, 0, 1, 0x43, 0xd2,
                                   0, 0x20, 0xcd, 0x2e, 0, 5, 0x99, 0x2a, 0x65, 0x2f,
                                   0xc8, 0x27, 0xf5, 0x3a, 0xb6};
    const uint8_t window[] = {0xf1, 0x20, 0, 0, 0x3f, 0x38, 0x57, 0x62, 0x2e, 0,
                               5, 0x99, 0x5d, 0xbe, 0x88, 0x88, 0xec, 0x96, 0xe2, 0xef};
    iohc_wire_frame_t frame, decoded;
    assert(iohc_oneway_frame(&frame, IOHC_1W_OPEN_WINDOW, source, key, 0x599, oneway_vector_encrypt));
    assert(frame.size == sizeof(window) && !memcmp(frame.bytes, window, sizeof(window)));
    assert(!iohc_oneway_frame(&frame, IOHC_1W_STOP, source, key, 0x598, oneway_vector_encrypt));
    assert(iohc_oneway_frame(&frame, IOHC_1W_STOP, source, key, 0x599, oneway_vector_encrypt));
    assert(frame.size == sizeof(stop) && !memcmp(frame.bytes, stop, sizeof(stop)));
    assert(iohc_oneway_frame(&frame, IOHC_1W_TILT_OPEN, source, key, 0x599, oneway_vector_encrypt));
    assert(frame.size == sizeof(tilt_open) && !memcmp(frame.bytes, tilt_open, sizeof(tilt_open)));
    assert(iohc_oneway_frame(&frame, IOHC_1W_TILT_CLOSE, source, key, 0x599, oneway_vector_encrypt));
    assert(frame.size == sizeof(tilt_close) && !memcmp(frame.bytes, tilt_close, sizeof(tilt_close)));
    assert(iohc_oneway_frame(&frame, IOHC_1W_ADD, source, key, 0x599, oneway_vector_encrypt));
    assert(frame.size == sizeof(add) && !memcmp(frame.bytes, add, sizeof(add)));
    uint8_t packed[64];
    const size_t bits = iohc_pack_symbols(&frame, 8, packed, sizeof(packed));
    assert(bits && iohc_find_passive_frame(packed, bits, 0, &decoded) == bits);
    assert(decoded.size == sizeof(add) && !memcmp(decoded.bytes, add, sizeof(add)));
    assert(!iohc_find_frame(packed, bits, 0, &decoded));
}

int main(void)
{
    check_rmt();
    check_oneway();
    iohc_controller_t controller;
    const uint8_t group[] = {0, 0, 0x3b};
    assert(!iohc_controller_init(&controller, own, group, key, false, false, vector_encrypt));
    assert(!iohc_controller_init(&controller, own, own, key, false, false, vector_encrypt));
    assert(iohc_controller_init(&controller, own, target, key, false, false, vector_encrypt));
    check_pairing(&controller, false);
    check_motion(&controller);
    assert(iohc_controller_init(&controller, own, target, key, false, false, vector_encrypt));
    check_pairing(&controller, true);
    return 0;
}
