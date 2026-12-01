"""Summarize capture volume, loss, device samples, and decoded frames."""
from collections import Counter

from .decoder import decode_records


def summarize(records, bitrate: int | None = None, invert: bool = False) -> dict:
    by_frequency = Counter()
    sources = Counter()
    commands = Counter()
    blocks = symbols = missing = 0
    first_us = last_us = previous = None
    final_device_statistics = None
    rssi_min = rssi_max = None
    frame_counts = Counter()

    def collect():
        nonlocal blocks, symbols, missing, first_us, last_us, previous
        nonlocal rssi_min, rssi_max, final_device_statistics
        for record in records:
            if record["type"] == "capture":
                blocks += 1
                symbols += record["symbol_count"]
                by_frequency[str(record["frequency_hz"])] += 1
                timestamp = record["callback_us"]
                if first_us is None:
                    first_us = timestamp
                last_us = timestamp
                if previous is not None:
                    missing += (record["seq"] - previous - 1) & 0xffffffff
                previous = record["seq"]
                rssi = record.get("rssi_half_dbm")
                if rssi is not None:
                    rssi_min = rssi if rssi_min is None else min(rssi, rssi_min)
                    rssi_max = rssi if rssi_max is None else max(rssi, rssi_max)
            elif record["type"] == "session_end":
                final_device_statistics = record.get("statistics")
            yield record

    for frame in decode_records(collect(), bitrate, invert):
        if frame["crc_valid"]:
            frame_counts["valid"] += 1
            sources[frame["source"]] += 1
            commands[f"{frame['command']:02x}"] += 1
        else:
            frame_counts["invalid"] += 1
    return {
        "blocks": blocks, "symbols": symbols, "missing_between_blocks": missing,
        "blocks_by_frequency_hz": dict(by_frequency),
        "first_callback_us": first_us, "last_callback_us": last_us,
        "min_rssi_dbm": None if rssi_min is None else rssi_min / 2,
        "max_rssi_dbm": None if rssi_max is None else rssi_max / 2,
        "crc_valid_frames": frame_counts["valid"], "crc_invalid_candidates": frame_counts["invalid"],
        "valid_frames_by_source": dict(sources), "valid_frames_by_command": dict(commands),
        "device_statistics_at_stop": final_device_statistics,
    }
