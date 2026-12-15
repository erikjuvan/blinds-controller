#include "iohc_controller.h"

#include <string.h>

enum {
    HEADER_SIZE = 9,
    CRC_SIZE = 2,
    LENGTH_MASK = 0x1f,
    ONE_WAY = 0x20,
};

static uint16_t crc_kermit(const uint8_t *bytes, size_t size)
{
    uint16_t crc = 0;
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0x8408 : 0);
        }
    }
    return crc;
}

static bool frame_build(iohc_wire_frame_t *frame, uint8_t flags, uint8_t control,
                      const uint8_t dst[3], const uint8_t src[3], uint8_t command,
                      const uint8_t *payload, size_t payload_size)
{
    if (payload_size > IOHC_MAX_PAYLOAD || (payload_size && !payload)) {
        return false;
    }
    const size_t declared = HEADER_SIZE + payload_size;
    frame->bytes[0] = flags | (uint8_t)(declared - 1);
    frame->bytes[1] = control;
    memcpy(frame->bytes + 2, dst, 3);
    memcpy(frame->bytes + 5, src, 3);
    frame->bytes[8] = command;
    if (payload_size) {
        memcpy(frame->bytes + HEADER_SIZE, payload, payload_size);
    }
    const uint16_t crc = crc_kermit(frame->bytes, declared);
    frame->bytes[declared] = (uint8_t)crc;
    frame->bytes[declared + 1] = (uint8_t)(crc >> 8);
    frame->size = declared + CRC_SIZE;
    return true;
}

bool iohc_frame_build(iohc_wire_frame_t *frame, uint8_t flags, uint8_t control,
                      const uint8_t dst[3], const uint8_t src[3], uint8_t command,
                      const uint8_t *payload, size_t payload_size)
{
    return !(flags & 0x3f) &&
           frame_build(frame, flags, control, dst, src, command, payload, payload_size);
}

bool iohc_frame_build_oneway(iohc_wire_frame_t *frame, const uint8_t src[3],
                             uint8_t control, uint8_t command,
                             const uint8_t *payload, size_t payload_size)
{
    static const uint8_t broadcast[] = {0, 0, 0x3f};
    return frame_build(frame, 0xc0 | ONE_WAY, control, broadcast, src, command, payload, payload_size);
}

static bool frame_crc_valid(const uint8_t *bytes, size_t size)
{
    const uint16_t received = (uint16_t)bytes[size - 1] << 8 | bytes[size - 2];
    return received == crc_kermit(bytes, size - CRC_SIZE);
}

static bool nominal_frame_valid(const uint8_t *bytes, size_t size)
{
    if (size < HEADER_SIZE + CRC_SIZE || size > IOHC_MAX_FRAME ||
        (size_t)(bytes[0] & LENGTH_MASK) + 1 + CRC_SIZE != size) {
        return false;
    }
    return frame_crc_valid(bytes, size);
}

bool iohc_frame_valid(const uint8_t *bytes, size_t size)
{
    return nominal_frame_valid(bytes, size) && !(bytes[0] & ONE_WAY);
}

static void pack_cell(uint8_t *out, size_t *offset, uint8_t byte)
{
    /* A zero start bit, eight data bits LSB first and a high stop bit. */
    const uint16_t cell = (uint16_t)byte << 1 | 0x200;
    for (unsigned i = 0; i < 10; ++i, ++*offset) {
        const uint8_t mask = (uint8_t)(0x80u >> (*offset % 8));
        if (!(cell & (1u << i))) {
            out[*offset / 8] &= (uint8_t)~mask;
        }
    }
}

size_t iohc_pack_symbols(const iohc_wire_frame_t *frame, size_t preamble_bytes,
                         uint8_t *out, size_t capacity)
{
    if (preamble_bytes == 0 || preamble_bytes > IOHC_MAX_PREAMBLE_BYTES ||
        !nominal_frame_valid(frame->bytes, frame->size)) {
        return 0;
    }
    const size_t symbols = preamble_bytes * 8 + (frame->size + 2) * 10;
    const size_t packed_size = (symbols + 7) / 8;
    if (packed_size > capacity) {
        return 0;
    }
    memset(out, 0x55, preamble_bytes);
    memset(out + preamble_bytes, 0xff, packed_size - preamble_bytes);
    size_t offset = preamble_bytes * 8;
    pack_cell(out, &offset, 0xff);
    pack_cell(out, &offset, 0x33);
    for (size_t i = 0; i < frame->size; ++i) {
        pack_cell(out, &offset, frame->bytes[i]);
    }
    return symbols;
}

static unsigned symbol_at(const uint8_t *symbols, size_t index)
{
    return (symbols[index / 8] >> (7 - index % 8)) & 1u;
}

static bool unpack_cell(const uint8_t *symbols, size_t offset, uint8_t *byte)
{
    if (symbol_at(symbols, offset) || !symbol_at(symbols, offset + 9)) {
        return false;
    }
    unsigned value = 0;
    for (unsigned i = 0; i < 8; ++i) {
        value |= symbol_at(symbols, offset + 1 + i) << i;
    }
    *byte = (uint8_t)value;
    return true;
}

static size_t unpack_candidate(const uint8_t *symbols, size_t count, size_t start,
                               bool passive, iohc_wire_frame_t *out)
{
    iohc_wire_frame_t candidate = {0};
    const size_t available = (count - start) / 10;
    if (!available || !unpack_cell(symbols, start, &candidate.bytes[0])) {
        return 0;
    }
    const uint8_t control = candidate.bytes[0];
    candidate.size = (control & LENGTH_MASK) + 1u + CRC_SIZE;
    if ((!passive && (control & ONE_WAY)) || candidate.size < HEADER_SIZE + CRC_SIZE ||
        candidate.size > available) {
        return 0;
    }
    for (size_t i = 1; i < candidate.size; ++i) {
        if (!unpack_cell(symbols, start + i * 10, &candidate.bytes[i])) {
            return 0;
        }
    }
    if (!frame_crc_valid(candidate.bytes, candidate.size)) {
        return 0;
    }
    *out = candidate;
    return start + candidate.size * 10;
}

static size_t find_frame(const uint8_t *symbols, size_t symbol_count, size_t start,
                         bool passive, iohc_wire_frame_t *out)
{
    uint32_t sync = 0;
    for (size_t i = start; i < symbol_count; ++i) {
        sync = ((sync << 1) | symbol_at(symbols, i)) & 0xffffffu;
        if (sync == 0x57fd99u && i - start >= 23) {
            const size_t end = unpack_candidate(symbols, symbol_count, i + 1, passive, out);
            if (end) {
                return end;
            }
        }
    }
    return 0;
}

size_t iohc_find_frame(const uint8_t *symbols, size_t symbol_count, size_t start,
                       iohc_wire_frame_t *out)
{
    return find_frame(symbols, symbol_count, start, false, out);
}

size_t iohc_find_passive_frame(const uint8_t *symbols, size_t symbol_count, size_t start,
                               iohc_wire_frame_t *out)
{
    return find_frame(symbols, symbol_count, start, true, out);
}

size_t iohc_prepare_rmt(const uint8_t *symbols, size_t symbol_count, uint32_t tick_hz,
                         uint32_t bitrate, uint32_t *words, size_t capacity)
{
    const size_t max_symbols = IOHC_MAX_PREAMBLE_BYTES * 8 + (IOHC_MAX_FRAME + 2) * 10;
    if (symbol_count > max_symbols || !symbol_count || !bitrate || tick_hz < bitrate) {
        return 0;
    }

    size_t count = 0;
    uint64_t previous_tick = 0;
    uint32_t first_half = 0;
    for (size_t start = 0; start < symbol_count;) {
        const unsigned level = symbol_at(symbols, start);
        size_t end = start + 1;
        while (end < symbol_count && symbol_at(symbols, end) == level) {
            ++end;
        }
        /* Round each edge from the same origin to avoid drift across the preamble. */
        const uint64_t tick = ((uint64_t)end * tick_hz + bitrate / 2) / bitrate;
        uint64_t remaining = tick - previous_tick;
        while (remaining) {
            const uint32_t ticks = remaining > 0x7fff ? 0x7fff : (uint32_t)remaining;
            const uint32_t half = level << 15 | ticks;
            if (!first_half) {
                first_half = half;
            } else {
                if (count >= capacity) {
                    return 0;
                }
                words[count++] = first_half | half << 16;
                first_half = 0;
            }
            remaining -= ticks;
        }
        previous_tick = tick;
        start = end;
    }
    if (first_half) {
        if (count >= capacity) {
            return 0;
        }
        words[count++] = first_half;
    }
    return count;
}
