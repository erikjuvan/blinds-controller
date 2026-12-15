"""One explicit C3 probe per attempt. Keep the complete raw reply windows."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from threading import Event
from types import SimpleNamespace

from .capture import Recorder, SCHEMA_VERSION, json_line, load_records, utc_now
from .decoder import decode_records
from .transport import C3_USB_CONTROLLER_PROFILES, DEVKIT_BAUDRATE, DEVKIT_USB_RX, LinkError

CHANNELS = (868250000, 868950000, 869850000)


def preflight(link, *profiles):
    info = link.request("info")
    radio = link.request("radio status")
    stats = link.request("capture statistics")
    can_receive = radio.get("marcstate") == 13 or (
        info.get("profile") in C3_USB_CONTROLLER_PROFILES and radio.get("standby") in ("idle", "sleep")
    )
    if (info.get("profile") not in profiles or info.get("schema") != SCHEMA_VERSION
            or not info.get("capture_ready") or not info.get("radio_ready")
            or stats.get("active") is not False or not can_receive):
        raise LinkError(f"expected an idle {' or '.join(profiles)} receiver")
    if info.get("profile") in C3_USB_CONTROLLER_PROFILES and info.get("bench_scan") is not True:
        raise LinkError("C3 firmware does not support bench-scan")
    return info, radio, stats


@contextmanager
def monitor(args, path, open_link, record_session):
    if not args.monitor_port:
        yield
        return
    with open_link(args.monitor_port, baudrate=DEVKIT_BAUDRATE) as link:
        _, radio, _ = preflight(link, DEVKIT_USB_RX)
        original = radio["requested_hz"]
        target = args.monitor_hz or original
        try:
            if target != original:
                status = link.request(f"radio frequency {target}")
                if status["requested_hz"] != target or status["marcstate"] != 13:
                    raise LinkError("monitor retune failed")
            opts = SimpleNamespace(port=args.monitor_port, output=path, label="discovery_monitor",
                                   note="Independent DevKit RX", seconds=15, show_hex=False)
            ready, stop = Event(), Event()
            with ThreadPoolExecutor(max_workers=1) as pool:
                worker = pool.submit(record_session, opts, link, ready=ready, stop=stop)
                try:
                    if not ready.wait(5) or worker.done():
                        raise LinkError("monitor did not start")
                    yield
                finally:
                    stop.set()
                    worker.result()
        finally:
            if target != original:
                link.request(f"radio frequency {original}")
            if preflight(link, DEVKIT_USB_RX)[1]["requested_hz"] != original:
                raise LinkError("monitor tuning was not restored")


def eligible(frame, own):
    src = frame["source"]
    return (frame["crc_valid"] and frame["mode"] == "2w" and frame["command"] == 0x29
            and frame["destination"] == own and not src.startswith("0000")
            and src not in (own, "ffffff"))


def analyze(path, own):
    rows = list(load_records(path))
    blocks = [r for r in rows if r["type"] == "capture"]
    before, end = rows[0]["initial_statistics"], rows[-1]
    stats = end["statistics"]
    loss = (not end["complete"] or any(r["type"] == "wire_fragment" for r in rows)
            or stats["dropped"] != before["dropped"] or stats["rearm_errors"] != before["rearm_errors"]
            or stats["blocks"] - before["blocks"] != len(blocks)
            or any(b["seq"] != a["seq"] + 1 for a, b in zip(blocks, blocks[1:])))
    frames = list(decode_records(rows))
    with path.with_suffix(".frames.jsonl").open("xb") as out:
        for frame in frames:
            out.write(json_line(dict(frame, eligible=eligible(frame, own))))
    return dict(blocks=len(blocks), loss=loss, frames=len(frames),
                replies=[f for f in frames if eligible(f, own)])


def run_scan(args, open_link, record_session):
    if not 4 <= args.preamble_bytes <= 512 or args.attempts not in (1, 2, 3):
        raise ValueError("use 4..512 preamble bytes and 1..3 attempts")
    if args.monitor_hz and not args.monitor_port:
        raise ValueError("--monitor-hz requires --monitor-port")
    if args.monitor_port and args.monitor_port.casefold() == args.port.casefold():
        raise ValueError("the monitor needs a separate port")
    if args.baud != 115200:
        raise ValueError("bench-scan uses the C3 at 115200 and optional DevKit at 921600")
    args.output.mkdir()
    cmd = f"bench scan 0x{args.pa_byte:02x} {args.preamble_bytes} {args.listen}"
    results = []
    with open_link(args.port, baudrate=args.baud) as link, (args.output / "results.jsonl").open("xb") as log:
        for number in range(1, args.attempts + 1):
            info, radio, before = preflight(link, *C3_USB_CONTROLLER_PROFILES)
            if radio["requested_hz"] not in CHANNELS:
                raise LinkError("select an io-homecontrol transmit channel first")
            path = args.output / f"{number}-c3.jsonl"
            other = args.output / f"{number}-devkit.jsonl"
            with monitor(args, other, open_link, record_session), Recorder(path) as output:
                output.append(dict(type="session", schema=SCHEMA_VERSION, utc=utc_now(), port=args.port,
                                   label="discovery_scan", note=cmd, radio=radio, firmware=info,
                                   registers=link.request("radio registers"), initial_statistics=before))
                complete, after = False, None
                try:
                    response = link.request(cmd, output.observe, timeout=6)
                    _, restored, after = preflight(link, *C3_USB_CONTROLLER_PROFILES)
                    if restored["requested_hz"] != radio["requested_hz"]:
                        raise LinkError("C3 tuning was not restored")
                    complete = True
                finally:
                    output.append(dict(type="session_end", utc=utc_now(), complete=complete, statistics=after))
            recordings = [path, other] if args.monitor_port else [path]
            reports = {p.stem: analyze(p, response["own"]) for p in recordings}
            entry = dict(attempt=number, response=response, recordings=reports)
            log.write(json_line(entry))
            log.flush()
            results.append(entry)
            if (response["result"] != "recorded" or response["dropped"]
                    or not response["blocks"] or response["blocks"] != reports[path.stem]["blocks"]
                    or any(r["loss"] or r["replies"] for r in reports.values())):
                break
    return results
