"""Reproduce the passive HW-012 comparison. Reads only the two original files."""
from collections import Counter
from itertools import groupby
from pathlib import Path

from iohc_toolkit.capture import MAX_SYMBOLS, load_records, pulse_bytes, pulses
from iohc_toolkit.decoder import decode_records


LOCAL = Path(__file__).resolve().parents[1] / "captures/local"


def valid(records):
    return Counter((f["burst"], f["raw_hex"]) for f in decode_records(records) if f["crc_valid"])


def bounded(header, blocks, skip):
    """Keep 448 words per C3 arm. This models capacity only, not GPIO or ISR timing."""
    yield header
    seq = 0
    for _, group in groupby(blocks, key=lambda b: b["burst"]):
        arm = list(group)
        raw = b"".join(map(pulse_bytes, arm))[4 * skip:4 * (skip + 448)]
        for offset in range(0, len(raw), 4 * MAX_SYMBOLS):
            part = raw[offset:offset + 4 * MAX_SYMBOLS]
            seq += 1
            yield dict(arm[0], hex=part.hex(), symbol_count=len(part) // 4,
                       seq=seq, final=offset + len(part) == len(raw))


def compare(name):
    records = list(load_records(LOCAL / f"hw012-{name}.jsonl"))
    header = records[0]
    blocks = [r for r in records if r["type"] == "capture"]
    frames = valid(records)
    print(name, "valid frames", sum(frames.values()))
    # RSSI is sampled at serialization. Cluster by sample time within each
    # device, then inspect callback times separately to avoid queue bias.
    groups = []
    for r in blocks:
        if r["rssi_half_dbm"] is None or r["rssi_half_dbm"] <= -140:
            continue
        stamp = r["rssi_sample_us"]
        if not groups or stamp - groups[-1][-1] > 1_000_000:
            groups.append([])
        groups[-1].append(stamp)
    print("relative_s  blocks  max_arm_words  max_arm_ms  max_queue_ms  dropped_to_date")
    for group in groups:
        window = [r for r in blocks if abs(r["callback_us"] - group[0]) <= 520_000]
        arms = [list(g) for _, g in groupby(window, key=lambda r: r["burst"])]
        words = [sum(r["symbol_count"] for r in arm) for arm in arms]
        durations = [sum(t * 1000 / r["tick_hz"] for r in arm for _, t in pulses(r))
                     for arm in arms]
        lag = [(r["rssi_sample_us"] - r["callback_us"]) / 1000 for r in window]
        print(round((group[0] - groups[0][0]) / 1e6, 3), len(window), max(words, default=0),
              round(max(durations, default=0), 3), round(max(lag, default=0), 2),
              max((r["dropped"] for r in window), default=None))
    if name == "c3":
        if any(b["seq"] != a["seq"] + 1 for a, b in zip(blocks, blocks[1:])):
            raise ValueError("reference contains gaps")
        decoded = {burst for burst, _ in frames}
        valid_arms = [list(g) for k, g in groupby(blocks, key=lambda r: r["burst"]) if k in decoded]
        if valid_arms:
            sizes = [sum(r["symbol_count"] for r in arm) for arm in valid_arms]
            times = [sum(t * 1000 / r["tick_hz"] for r in arm for _, t in pulses(r))
                     for arm in valid_arms]
            print("decoded arms", len(valid_arms), "words", min(sizes), max(sizes),
                  "ms", round(min(times), 3), round(max(times), 3))
        for skip in (0, 20, 40):
            replay = valid(bounded(header, blocks, skip))
            print("skip", skip, "matched", sum((frames & replay).values()),
                  "missing", sum((frames - replay).values()), "extra", sum((replay - frames).values()))


if __name__ == "__main__":
    for receiver in ("c3", "devkit"):
        compare(receiver)
