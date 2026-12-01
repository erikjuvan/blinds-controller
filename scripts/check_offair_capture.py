"""Compare the decoder with rtl_433 25.12 on the public 300 kS/s Somfy recording."""

import argparse
import hashlib
from pathlib import Path
import re
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from iohc_toolkit.capture import CAPTURE_MODE, MAX_SYMBOLS
from iohc_toolkit.decoder import decode_records

REFERENCE_ROW = re.compile(r"somfy_iohc_decode: .* codes \{\d+\}([0-9a-f]+)")
CLOCK_HZ = 2_000_000


def fsk_blocks(path: Path):
    pairs = None
    scale_us = False
    for line in path.read_text(encoding="ascii").splitlines():
        if line.startswith(";timescale "):
            scale_us = line == ";timescale 1us"
        elif line.startswith(";fsk "):
            if not scale_us:
                raise ValueError("expected rtl_433 pulse durations in microseconds")
            pairs = []
        elif line == ";end" and pairs is not None:
            yield pairs
            pairs = None
        elif pairs is not None and line and not line.startswith(";"):
            high, low = (int(value) * 2 for value in line.split())
            if not 0 <= high <= 0x7fff or not 0 <= low <= 0x7fff:
                raise ValueError("pulse duration does not fit an RMT word")
            pairs.append((high, low))
    if pairs is not None:
        raise ValueError("unterminated FSK block")


def replay_records(path: Path):
    sequence = 0
    for burst, pairs in enumerate(fsk_blocks(path), 1):
        for start in range(0, len(pairs), MAX_SYMBOLS):
            block = pairs[start:start + MAX_SYMBOLS]
            wire = b"".join(struct.pack("<HH", 0x8000 | high, low) for high, low in block)
            sequence += 1
            yield {
                "type": "capture", "mode": CAPTURE_MODE, "tick_hz": CLOCK_HZ,
                "frequency_hz": 868_900_000, "config_id": 1, "callback_us": 0,
                "seq": sequence, "burst": burst, "dropped": 0, "symbol_count": len(block),
                "final": start + len(block) == len(pairs), "hex": wire.hex(),
            }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path, help="g001_868.9M_300k.cu8 from issue #3403")
    parser.add_argument("--rtl-433", default="rtl_433", help="path or name of the rtl_433 25.12 executable")
    args = parser.parse_args()
    tool = shutil.which(args.rtl_433)
    if tool is None:
        parser.error("could not find rtl_433")
    source = args.recording.resolve()
    print(f"{source.name} SHA-256 {hashlib.sha256(source.read_bytes()).hexdigest()}")
    with TemporaryDirectory() as directory:
        pulse_dump = Path(directory) / "reference.ook"
        result = subprocess.run(
            [str(Path(tool).resolve()), "-c", "0", "-R", "189:vv", "-Y", "level=-27",
             "-Y", "minmax", "-vvv", "-r", str(source), "-w", "OOK:reference.ook",
             "-F", "log", "-F", "null"],
            cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            encoding="utf-8", errors="replace", timeout=30, check=False,
        )
        expected = REFERENCE_ROW.findall(result.stdout)
        if result.returncode or not expected or not pulse_dump.is_file():
            raise SystemExit(f"rtl_433 did not produce both reference bytes and pulses:\n{result.stdout}")
        frames = list(decode_records(replay_records(pulse_dump)))
    actual = [frame["raw_hex"] for frame in frames if frame["crc_valid"]]
    print(f"rtl_433: {len(expected)} CRC-valid frames")
    print(f"Toolkit: {len(actual)} CRC-valid frames, {len(frames) - len(actual)} invalid candidates")
    if actual != expected:
        print(f"rtl_433 frame order: {expected}")
        print(f"Toolkit frame order: {actual}")
        return 1
    print("All frame bytes match, including CRC bytes.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
