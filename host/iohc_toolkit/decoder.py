"""Passive io-homecontrol parsing and streaming recovery from demodulated pulses."""
from dataclasses import asdict, dataclass

from .capture import pulses

FRAME_MIN = 11
FRAME_MAX = 34
SYNC = f"{0x57FD99:024b}"
LONG_MARK = "!"
MAX_LOOKAHEAD = len(SYNC) + (FRAME_MAX + 6) * 10

COMMANDS = {
    0x00: "execute", 0x01: "private", 0x02: "private_response",
    0x20: "write_private", 0x28: "discover_request", 0x29: "discover_response",
    0x30: "send_key_1w", 0x3c: "challenge", 0x3d: "challenge_response",
}


@dataclass(frozen=True)
class Frame:
    raw_hex: str
    declared_length: int
    control_0: int
    control_1: int
    source: str
    destination: str
    mode: str
    command: int
    command_name: str | None
    data_hex: str
    payload_hex: str
    sequence_counter: int | None
    authentication_hex: str | None
    authentication_layout: str | None
    received_crc: int
    calculated_crc: int
    crc_valid: bool


def crc_kermit(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            low_bit = crc & 1
            crc >>= 1
            if low_bit:
                crc ^= 0x8408
    return crc


def parse_frame(data: bytes) -> Frame:
    """Parse bytes from CTRL0 through CRC inclusive. Unknown command data stays opaque."""
    if len(data) < FRAME_MIN:
        raise ValueError("frame is shorter than the common header and CRC")
    control, features = data[:2]
    declared = (control & 0x1f) + 1
    command = data[8]
    one_way = bool(control & 0x20)
    trailer = one_way and command == 0x30 and len(data) == declared + 8
    if declared < 9 or (not trailer and len(data) != declared + 2):
        raise ValueError("frame size disagrees with CTRL0")
    payload = body = data[9:declared]
    counter = auth = layout = None
    if trailer:
        auth = data[declared:-2].hex()
        layout = "1w_extra_trailer"
    elif one_way and command != 0x30 and len(body) >= 8:
        payload = body[:-8]
        counter = int.from_bytes(body[-8:-6], "big")
        auth = body[-6:].hex()
        layout = "1w_sequence_and_mac_candidate"
    elif not one_way and command == 0x3d and len(body) == 6:
        auth = body.hex()
        layout = "2w_challenge_response"
    received = int.from_bytes(data[-2:], "little")
    calculated = crc_kermit(data[:-2])
    return Frame(
        data.hex(), declared, control, features, data[5:8].hex(), data[2:5].hex(),
        "1w" if one_way else "2w", command, COMMANDS.get(command), body.hex(), payload.hex(),
        counter, auth, layout, received, calculated, received == calculated,
    )


def uart_bytes(bits: str) -> bytes:
    """Unwrap complete 8N1 cells up to the first framing error."""
    cells = bytearray()
    for pos in range(0, len(bits) - 9, 10):
        cell = bits[pos:pos + 10]
        if cell[0] != "0" or cell[-1] != "1" or "|" in cell or LONG_MARK in cell:
            break
        cells.append(int(cell[1:9][::-1], 2))
    return bytes(cells)


def _frame_at_length(bits: str, raw: bytes, length: int) -> Frame | None:
    if len(raw) >= length:
        return parse_frame(raw[:length])
    if len(raw) != length - 1:
        return None

    # A long measured high may include the end of the last data byte plus
    # UART idle. Consume only the high bits needed to finish that byte.
    start = len(raw) * 10
    end = start + 10
    mark = bits.find(LONG_MARK, start + 1, end)
    if mark < 0:
        return None
    terminal = uart_bytes(bits[start:mark] + "1" * (end - mark))
    if not terminal:
        return None
    frame = parse_frame(raw + terminal)
    return frame if frame.crc_valid else None


def candidate(bits: str) -> Frame | None:
    raw = uart_bytes(bits)
    if not raw:
        return None
    nominal = (raw[0] & 0x1f) + 3
    if nominal < FRAME_MIN:
        return None
    basic = _frame_at_length(bits, raw, nominal)
    if basic is not None and not basic.crc_valid and basic.mode == "1w" and basic.command == 0x30:
        longer = _frame_at_length(bits, raw, nominal + 6)
        if longer is not None and longer.crc_valid:
            return longer
    return basic


class BitStreamDecoder:
    """Consume one contiguous segment with bounded lookahead and no duplicate frames."""

    def __init__(self):
        self.bits = ""
        self.position = 0

    def feed(self, bits: str, final: bool) -> list[tuple[int, Frame]]:
        self.bits += bits
        results = []
        scan = 0
        while (start := self.bits.find(SYNC, scan)) >= 0:
            if not final and len(self.bits) - start < MAX_LOOKAHEAD:
                scan = start
                break
            frame = candidate(self.bits[start + len(SYNC):start + MAX_LOOKAHEAD])
            scan = start + 1
            if frame is not None:
                results.append((self.position + start, frame))
                if frame.crc_valid:
                    end = start + len(SYNC) + len(frame.raw_hex) * 5
                    mark = self.bits.find(LONG_MARK, end - 10, end)
                    scan = mark + 1 if mark != -1 else end
        else:
            scan = max(scan, len(self.bits) - len(SYNC) + 1)
        if final:
            scan = len(self.bits)
        self.bits = self.bits[scan:]
        self.position += scan
        return results


def pulse_bits(record: dict, bitrate: int, invert: bool = False) -> str:
    """Quantize runs to symbols. Unusable runs become explicit decoder breaks."""
    clock = record["tick_hz"]
    bits = []
    for level, ticks in pulses(record):
        scaled = ticks * bitrate
        count = (scaled + clock // 2) // clock
        level ^= int(invert)
        if count > 9 and level == 1:
            bits.append(LONG_MARK)
        elif 1 <= count <= 9 and abs(scaled - count * clock) * 10 <= clock * 4:
            bits.append(str(level) * count)
        else:
            bits.append("|")
    return "".join(bits)


def decode_records(records, bitrate: int | None = None, invert: bool = False):
    """Yield derived frames tagged with their source segment and bit offset."""
    rates = {}
    fallback = 38400
    stream = BitStreamDecoder()
    last = context = None
    for record in records:
        if record["type"] != "capture":
            if record["type"] == "response" and record.get("bitrate", 0) > 0:
                rates[record["config_id"]] = record["bitrate"]
            elif record["type"] == "session":
                settings = record.get("radio", {})
                # The scan changes config_id on every retune, but keeps the original PHY.
                fallback = settings.get("bitrate", 38400) if record.get("label") == "discovery_scan" else 38400
                if settings.get("bitrate", 0) > 0:
                    rates[settings["config_id"]] = settings["bitrate"]
            continue
        key = (record["config_id"], record["burst"], record["frequency_hz"], record["tick_hz"])
        if context is None or key != context["key"] or record["seq"] != ((last + 1) & 0xffffffff):
            if context is not None:
                yield from _derived(stream.feed("", final=True), context, last)
            stream = BitStreamDecoder()
            context = {"key": key, "first_seq": record["seq"]}
        last = record["seq"]
        rate = bitrate or rates.get(record["config_id"], fallback)
        results = stream.feed(pulse_bits(record, rate, invert), record["final"])
        yield from _derived(results, context, last)
        if record["final"]:
            context = None
    if context is not None:
        yield from _derived(stream.feed("", final=True), context, last)


def _derived(results, context, last):
    config, burst, frequency, _clock = context["key"]
    for bit_offset, frame in results:
        yield {
            "type": "frame", "frequency_hz": frequency, "config_id": config, "burst": burst,
            "segment_first_seq": context["first_seq"], "segment_through_seq": last,
            "sync_bit_offset": bit_offset, **asdict(frame),
        }
