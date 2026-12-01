"""Immutable source JSONL, run decoding, and derived exports."""
import csv
import json
import struct
from collections.abc import Iterator
from datetime import datetime, timezone
from pathlib import Path

CAPTURE_MODE = "rmt-runs-v1"
SCHEMA_VERSION = 1
MAX_SYMBOLS = 120

CSV_FIELDS = (
    "type", "utc", "label", "note", "port", "schema", "stage", "details",
    "mode", "callback_us", "rssi_sample_us", "rssi_half_dbm", "carrier",
    "frequency_hz", "config_id", "seq", "burst", "dropped", "tick_hz",
    "symbol_count", "final", "hex", "wire_hex",
)


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def json_line(record: dict) -> bytes:
    return (json.dumps(record, separators=(",", ":"), ensure_ascii=True) + "\n").encode()


class Recorder:
    """Open exclusively and preserve each complete device record byte for byte."""

    def __init__(self, path: Path):
        self.file = path.open("xb")

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        self.file.close()

    def append(self, record: dict) -> None:
        self.file.write(json_line(record))
        self.file.flush()

    def observe(self, raw: bytes, record: dict | None) -> None:
        if record is None or not isinstance(record.get("type"), str) or not raw.endswith(b"\n"):
            self.append({"type": "wire_fragment", "wire_hex": raw.hex()})
        else:
            self.file.write(raw)
            self.file.flush()


def load_records(path: Path) -> Iterator[dict]:
    """Read a toolkit recording. A truncated final line is an explicit error."""
    with path.open("rb") as file:
        header = False
        for line_num, line in enumerate(file, 1):
            try:
                record = json.loads(line)
                if not isinstance(record, dict) or not isinstance(record.get("type"), str):
                    raise ValueError("expected an object with a type")
                if not line.endswith(b"\n"):
                    raise ValueError("missing line terminator")
                if line_num == 1:
                    if record["type"] != "session" or record.get("schema") != SCHEMA_VERSION:
                        raise ValueError("unsupported or missing session header")
                    header = True
                if record["type"] == "capture":
                    pulse_bytes(record)
                yield record
            except (TypeError, KeyError, ValueError, UnicodeError) as error:
                raise ValueError(f"{path}:{line_num}: {error}") from error
        if not header:
            raise ValueError(f"{path}: missing session header")


def pulse_bytes(record: dict) -> bytes:
    if record.get("mode") != CAPTURE_MODE:
        raise ValueError("unsupported capture mode")
    raw = bytes.fromhex(record["hex"])
    count = record["symbol_count"]
    if type(count) is not int or not 0 <= count <= MAX_SYMBOLS or len(raw) != count * 4:
        raise ValueError("pulse data and symbol count disagree")
    for key in ("callback_us", "frequency_hz", "tick_hz", "config_id", "seq", "burst", "dropped"):
        if type(record.get(key)) is not int or record[key] < 0:
            raise ValueError(f"invalid capture field {key}")
    if record["tick_hz"] == 0 or type(record.get("final")) is not bool:
        raise ValueError("invalid capture clock or final flag")
    return raw


def pulses(record: dict) -> Iterator[tuple[int, int]]:
    """Yield (level, duration_ticks) in capture order, excluding zero-length sentinels."""
    for (word,) in struct.iter_unpack("<H", pulse_bytes(record)):
        if word & 0x7fff:
            yield word >> 15, word & 0x7fff


def export(source: Path, destination: Path, output_format: str) -> None:
    with destination.open("x", encoding="utf-8", newline="") as output:
        if output_format == "csv":
            writer = csv.DictWriter(output, CSV_FIELDS)
            writer.writeheader()
            for row in load_records(source):
                known = {key: value for key, value in row.items() if key in CSV_FIELDS}
                extra = {key: value for key, value in row.items() if key not in CSV_FIELDS}
                if extra:
                    known["details"] = json.dumps(extra, ensure_ascii=True)
                writer.writerow(known)
        else:
            for row in load_records(source):
                output.write(json_line(row).decode("ascii"))
