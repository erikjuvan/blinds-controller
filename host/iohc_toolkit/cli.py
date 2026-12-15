"""iohc command-line entry point."""
import argparse
import json
import sys
import time
from pathlib import Path

import serial

from .analyzer import summarize
from .capture import Recorder, SCHEMA_VERSION, export, json_line, load_records, utc_now
from .decoder import decode_records
from .discovery import run_scan
from .transport import LinkError, SerialLink, devices, record_from_line


def positive_float(text: str) -> float:
    value = float(text)
    if not 0 < value < float("inf"):
        raise argparse.ArgumentTypeError("expected a positive finite number")
    return value


def positive_int(text: str) -> int:
    value = int(text)
    if value <= 0:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return value


def pa_byte(text: str) -> int:
    if len(text) != 4 or not text.startswith("0x") or any(
        char not in "0123456789abcdefABCDEF" for char in text[2:]
    ):
        raise argparse.ArgumentTypeError("expected a hexadecimal PA byte in 0xNN form")
    return int(text, 16)


def print_json(message) -> None:
    print(json.dumps(message, indent=2, ensure_ascii=True), flush=True)


def record_session(args, link: SerialLink, *, ready=None, stop=None) -> None:
    info = link.request("info")
    if info.get("schema") != SCHEMA_VERSION:
        raise LinkError("unsupported firmware schema")
    radio = link.request("radio status")
    registers = link.request("radio registers")
    baseline = link.request("capture statistics")
    if baseline.get("active"):
        raise LinkError("another capture is active; use stop to end it")
    with Recorder(args.output) as recorder:
        recorder.append({
            "type": "session", "schema": SCHEMA_VERSION, "utc": utc_now(), "port": args.port,
            "label": args.label, "note": args.note, "firmware": info, "radio": radio,
            "registers": registers, "initial_statistics": baseline,
        })

        def observe(raw, message):
            recorder.observe(raw, message)
            if args.show_hex and message is not None and message.get("type") == "capture":
                print(f"{message['seq']:6}  {message['frequency_hz']} Hz  {message['hex']}", flush=True)

        completed = False
        statistics = None
        try:
            link.request("capture start", observe)
            if ready is not None:
                ready.set()
            deadline = time.monotonic() + args.seconds if args.seconds is not None else float("inf")
            health_check = time.monotonic() + 3
            while time.monotonic() < deadline and (stop is None or not stop.is_set()):
                line = link.read_line(min(deadline, health_check))
                if line is not None:
                    observe(line, record_from_line(line))
                if health_check <= time.monotonic() < deadline:
                    health = link.request("capture statistics", observe)
                    if health.get("active") is not True:
                        raise LinkError("device stopped capture unexpectedly")
                    health_check = time.monotonic() + 3
            completed = True
        except KeyboardInterrupt:
            completed = True
        finally:
            # Try to stop even if the device accepted start but its response was lost.
            try:
                statistics = link.request("capture stop", observe, timeout=8)
            except (serial.SerialException, LinkError, KeyboardInterrupt) as error:
                print(f"Capture stop was not confirmed ({error})", file=sys.stderr)
            finally:
                if link.buffer:
                    recorder.observe(bytes(link.buffer), None)
                    link.buffer.clear()
                recorder.append({
                    "type": "session_end", "utc": utc_now(), "complete": completed and statistics is not None,
                    "statistics": statistics,
                })

    if statistics is None:
        raise LinkError("capture recording saved with an unconfirmed stop")
    if ready is None:
        print_json(statistics)


def add_decode_options(parser) -> None:
    parser.add_argument("--bitrate", type=positive_int, help="override recorded bitrate")
    parser.add_argument("--invert", action="store_true", help="invert captured logic levels")


def make_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baud", type=int, choices=(115200, 921600), default=115200,
                        help="serial rate (921600 for the instrumented DevKit receiver)")
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("ports", help="list USB serial devices")
    bench = commands.add_parser("bench-discover", help="send one discovery probe on isolated bench equipment")
    bench.add_argument("port")
    bench.add_argument("--pa-byte", type=pa_byte, required=True, help="verified CC1101 PA setting (0xNN)")
    scan = commands.add_parser("bench-scan", help="active discovery with recorded reply windows")
    scan.add_argument("port")
    scan.add_argument("output", type=Path, help="new directory for raw recordings and decoded frames")
    scan.add_argument("--pa-byte", type=pa_byte, required=True)
    scan.add_argument("--listen", choices=("other", "all", "same", "1", "2", "3"), default="other")
    scan.add_argument("--attempts", type=int, choices=(1, 2, 3), default=1)
    scan.add_argument("--preamble-bytes", type=positive_int, default=32, metavar="4..512")
    scan.add_argument("--monitor-port", help="optional receive-only DevKit on a separate port")
    scan.add_argument("--monitor-hz", type=positive_int, help="absolute DevKit tuning including correction")
    for action in ("info", "status", "wifi-status", "http-status", "system-diagnostics", "registers", "reset", "stop", "statistics",
                   "configure", "rssi", "capture"):
        command = commands.add_parser(action)
        command.add_argument("port")
        if action == "configure":
            command.add_argument("setting", choices=("frequency", "bitrate", "bandwidth", "deviation", "modulation"))
            command.add_argument("value", help="integer Hz or bit/s, or 2fsk, gfsk, ook")
        elif action == "rssi":
            command.add_argument("--watch", action="store_true")
            command.add_argument("--interval", type=positive_float, default=0.25)
        elif action == "capture":
            command.add_argument("output", type=Path)
            command.add_argument("--label", required=True)
            command.add_argument("--note", default="")
            command.add_argument("--seconds", type=positive_float)
            command.add_argument("--show-hex", action="store_true")
    for action in ("summarize", "decode", "export"):
        command = commands.add_parser(action)
        command.add_argument("source", type=Path)
        if action in ("summarize", "decode"):
            add_decode_options(command)
        if action in ("decode", "export"):
            command.add_argument("output", type=Path)
        if action == "export":
            command.add_argument("--format", choices=("jsonl", "csv"), required=True)
    return parser


def main(argv=None) -> int:
    args = make_parser().parse_args(argv)
    requests = {
        "info": "info", "status": "radio status", "registers": "radio registers",
        "reset": "radio reset", "stop": "capture stop", "statistics": "capture statistics",
        "wifi-status": "wifi status",
        "system-diagnostics": "system diagnostics",
        "http-status": "http status",
    }
    try:
        if args.action == "ports":
            print_json(devices())
        elif args.action == "export":
            export(args.source, args.output, args.format)
        elif args.action == "summarize":
            print_json(summarize(load_records(args.source), args.bitrate, args.invert))
        elif args.action == "decode":
            with args.output.open("xb") as file:
                for frame in decode_records(load_records(args.source), args.bitrate, args.invert):
                    file.write(json_line(frame))
        elif args.action == "bench-scan":
            print_json(run_scan(args, SerialLink, record_session))
        else:
            with SerialLink(args.port, baudrate=args.baud) as link:
                if args.action in requests:
                    print_json(link.request(requests[args.action]))
                elif args.action == "configure":
                    print_json(link.request(f"radio {args.setting} {args.value}"))
                elif args.action == "bench-discover":
                    print_json(link.request(f"bench discover 0x{args.pa_byte:02x}"))
                elif args.action == "capture":
                    record_session(args, link)
                elif args.action == "rssi":
                    while True:
                        result = link.request("radio rssi")
                        print(f"{result['rssi_half_dbm'] / 2:.1f} dBm  carrier={result['carrier']}", flush=True)
                        if not args.watch:
                            break
                        time.sleep(args.interval)
    except KeyboardInterrupt:
        return 130
    except (OSError, LinkError, ValueError) as error:
        print(f"iohc: {error}", file=sys.stderr)
        return 1
    return 0
