"""Offline Test 2. Read the original HW-016 and HW-018 DevKit records only."""
from collections import defaultdict
from itertools import groupby
from pathlib import Path
from statistics import mean, median

from iohc_toolkit.capture import load_records, pulses
from iohc_toolkit.decoder import decode_records, pulse_bits, SYNC

LOCAL = Path(__file__).resolve().parents[1] / "captures/local"


def uart(data):
    return "".join("0" + f"{byte:08b}"[::-1] + "1" for byte in data)


def compare(test):
    rows = list(load_records(LOCAL / f"hw{test:03d}-devkit.jsonl"))
    radio = rows[0]["radio"]
    assert rows[-1]["complete"] and radio["frequency_hz"] == 868994934
    assert (radio["modulation"], radio["bitrate"], radio["deviation_hz"],
            radio["bandwidth_hz"]) == ("2fsk", 38383, 19043, 270833)
    blocks = defaultdict(list)
    for r in rows:
        if r["type"] == "capture":
            blocks[r["burst"]].append(r)
    samples = defaultdict(list)
    for f in decode_records(rows):
        if not f["crc_valid"]:
            continue
        arm = blocks[f["burst"]]
        bits = "".join(pulse_bits(r, radio["bitrate"]) for r in arm)
        runs = [(level, ticks * 1e6 / r["tick_hz"]) for r in arm for level, ticks in pulses(r)]
        # Four trailing preamble symbols also form the start of the 24-bit marker.
        start = f["sync_bit_offset"] + 4
        raw = bytes.fromhex(f["raw_hex"])
        expected = uart(b"\xff\x33" + raw)
        assert bits[start - 4:start + 20] == SYNC
        if test == 18:
            assert raw[:5] == bytes.fromhex("c80000003b") and raw[8:-2] == b"\x28"
            assert bits[start:start + len(expected)] == expected
            print("Discovery sync and frame matched directly:", len(expected), "bits")
        # Count only the uninterrupted alternating suffix, excluding clipped starts.
        count = 0
        for bit in reversed(bits[:start]):
            if bit != "10"[count % 2]:
                break
            count += 1
        # The sync FF start is followed by a nine-bit high. Locate this run
        # in physical time independently of decoder breaks before the preamble.
        high = next(i for i, (level, us) in enumerate(runs)
                    if level and 8.6 <= us * radio["bitrate"] / 1e6 <= 9.4 and i >= 201)
        window = runs[high - 201:high - 1]
        if test == 18:
            # The final stop bit may merge with idle high. Time up to its leading edge.
            groups = [(int(level), len(list(group))) for level, group in groupby(expected)]
            measured = runs[high - 1:high - 1 + len(groups)]
            assert [v for v, _ in measured] == [v for v, _ in groups]
            print("Sync through last data bit:", sum(n for _, n in groups[:-1]),
                  "symbols in", sum(us for _, us in measured[:-1]), "us")
        assert count >= 200 and all(level == i % 2 and 15.7 < us < 36.4
                                    for i, (level, us) in enumerate(window))
        period = mean(us for _, us in window)
        samples[f["source"]].append((count, period, len(raw), f["mode"]))
    for source, values in samples.items():
        counts, periods, sizes, modes = zip(*values)
        print(source, len(values), set(modes), sorted(set(sizes)), "bytes, alternating bits",
              min(counts), max(counts), "median us", round(median(periods), 4),
              "symbols/s", round(1e6 / median(periods)))
    if test == 16:
        groups = []
        for arm in blocks.values():
            r = arm[-1]
            if not r["final"] or (r["rssi_half_dbm"] or -300) <= -140:
                continue
            if not groups or r["callback_us"] - groups[-1][-1]["callback_us"] > 1_000_000:
                groups.append([])
            groups[-1].append(r)
        assert len(groups) == 8
        for g in groups:
            assert len(g) >= 10 and all(r["carrier"] and r["gdo0_edges"] > 900 and r["gdo2_edges"] == 0
                                        for r in g[:10])
        print("First ten carrier-high windows per press (ms):",
              [round((g[9]["callback_us"] - g[0]["arm_us"]) / 1000, 2) for g in groups])
    return sum(map(len, samples.values()))


if __name__ == "__main__":
    for test, expected_count in [(18, 1), (16, 17)]:
        if compare(test) != expected_count:
            raise ValueError(f"Unexpected valid frame count in HW-{test:03d}")
