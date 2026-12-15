#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    IOHC_NODE_SIZE = 3,
    IOHC_KEY_SIZE = 16,
    IOHC_MAX_PAYLOAD = 23,
    IOHC_MAX_FRAME = 34,
    IOHC_MAX_PREAMBLE_BYTES = 512,
};

typedef struct {
    size_t size;
    uint8_t bytes[IOHC_MAX_FRAME];
} iohc_wire_frame_t;

/* Standard 2W frames only. Bytes include the on-air CRC. */
bool iohc_frame_build(iohc_wire_frame_t *frame, uint8_t flags, uint8_t control,
                      const uint8_t dst[3], const uint8_t src[3], uint8_t command,
                      const uint8_t *payload, size_t payload_size);
bool iohc_frame_valid(const uint8_t *bytes, size_t size);
bool iohc_frame_build_oneway(iohc_wire_frame_t *frame, const uint8_t src[3],
                             uint8_t control, uint8_t command,
                             const uint8_t *payload, size_t payload_size);

/* Pack alternating preamble, sync and 8N1 cells into MSB-first bytes.
 * Returns the exact symbol count. Unused low bits in the last byte are idle high. */
size_t iohc_pack_symbols(const iohc_wire_frame_t *frame, size_t preamble_bytes,
                         uint8_t *out, size_t capacity);

/* Find the next CRC-valid 2W frame in packed MSB-first demodulated symbols.
 * Returns the index immediately after its final symbol, or zero. */
size_t iohc_find_frame(const uint8_t *symbols, size_t symbol_count, size_t start,
                        iohc_wire_frame_t *out);

/* Passive framing also accepts nominal-length one-way frames. */
size_t iohc_find_passive_frame(const uint8_t *symbols, size_t symbol_count, size_t start,
                               iohc_wire_frame_t *out);

/* Prepare an RMT waveform in memory. Each word contains two level/duration
 * halves, with the level in bit 15. A zero high half ends an odd run count. */
size_t iohc_prepare_rmt(const uint8_t *symbols, size_t symbol_count, uint32_t tick_hz,
                         uint32_t bitrate, uint32_t *words, size_t capacity);

typedef bool (*iohc_encrypt_block_t)(const uint8_t key[16], const uint8_t input[16],
                                     uint8_t output[16]);
bool iohc_esp_encrypt_block(const uint8_t key[16], const uint8_t input[16], uint8_t output[16]);

enum {
    IOHC_ONEWAY_FIRST_CHANNEL = 1,
    IOHC_ONEWAY_LAST_CHANNEL = 5,
    IOHC_ONEWAY_LEGACY_CHANNEL = 5,
};

typedef enum {
    IOHC_1W_UP,
    IOHC_1W_DOWN,
    IOHC_1W_STOP,
    IOHC_1W_TILT_OPEN,
    IOHC_1W_TILT_CLOSE,
    IOHC_1W_ADD,
    IOHC_1W_REMOVE,
    IOHC_1W_OPEN_WINDOW,
    IOHC_1W_PROGRAM, /* Gesture handled by the service, with REMOVE and ADD frames. */
} iohc_oneway_action_t;

bool iohc_oneway_frame(iohc_wire_frame_t *out, iohc_oneway_action_t action,
                        const uint8_t own[3], const uint8_t key[16], uint16_t sequence,
                        iohc_encrypt_block_t encrypt);

typedef enum {
    IOHC_EXCHANGE_IDLE,
    IOHC_WAIT_DISCOVERY,
    IOHC_WAIT_DISCOVERY_CONFIRM,
    IOHC_WAIT_KEY_CHALLENGE,
    IOHC_WAIT_KEY_CONFIRM,
    IOHC_WAIT_KEY_CONFIRM_AFTER_AUTH,
    IOHC_WAIT_EXECUTE,
    IOHC_WAIT_EXECUTE_AFTER_AUTH,
} iohc_phase_t;

typedef enum {
    IOHC_IGNORED,
    IOHC_NEXT_FRAME,
    IOHC_ENROLLED,
    IOHC_EXECUTE_REPLY,
    IOHC_REFUSED,
    IOHC_CRYPTO_ERROR,
} iohc_reply_t;

typedef struct {
    uint8_t own[IOHC_NODE_SIZE];
    uint8_t target[IOHC_NODE_SIZE];
    uint8_t key[IOHC_KEY_SIZE];
    iohc_encrypt_block_t encrypt;
    iohc_wire_frame_t challenged;
    iohc_phase_t phase;
    bool enrolled;
    bool low_power;
    bool confirm_discovery;
} iohc_controller_t;

/* The caller owns transport, deadlines, address selection and durable enrollment.
 * The controller only creates byte arrays, even when an exchange is in progress. */
bool iohc_controller_init(iohc_controller_t *controller, const uint8_t own[3],
                          const uint8_t target[3], const uint8_t key[16], bool enrolled,
                          bool low_power, iohc_encrypt_block_t encrypt);
/* Discovery can be performed before the target address is known. Listing a
 * candidate does not bind it or generate a directed request. */
bool iohc_discovery_request(const uint8_t own[3], iohc_wire_frame_t *out);
bool iohc_discovery_candidate(const uint8_t own[3], const uint8_t *bytes, size_t size,
                               uint8_t target[3]);
bool iohc_begin_pairing(iohc_controller_t *controller, bool confirm_discovery,
                        iohc_wire_frame_t *out);
/* Proceed to key initiation when a directed discovery confirmation was unanswered. */
bool iohc_discovery_confirm_timeout(iohc_controller_t *controller, iohc_wire_frame_t *out);
/* After the caller explicitly selects a candidate and initializes controller
 * with its address, continue from that reply without repeating discovery. */
iohc_reply_t iohc_pair_discovered(iohc_controller_t *controller, bool confirm_discovery,
                                  const uint8_t *bytes, size_t size, iohc_wire_frame_t *out);
bool iohc_execute_position(iohc_controller_t *controller, unsigned closed_percent,
                            iohc_wire_frame_t *out);
bool iohc_execute_stop(iohc_controller_t *controller, iohc_wire_frame_t *out);
void iohc_cancel_exchange(iohc_controller_t *controller);

/* Only IOHC_NEXT_FRAME populates out. A reply is not proof of motor movement.
 * Read the original frame for reply payloads or refusal codes. */
iohc_reply_t iohc_accept_reply(iohc_controller_t *controller, const uint8_t *bytes,
                               size_t size, iohc_wire_frame_t *out);
