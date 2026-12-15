import csv
import io
import itertools
import json
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import PropertyMock, patch

from iohc_toolkit.analyzer import summarize
from iohc_toolkit.capture import Recorder, export, load_records
from iohc_toolkit.cli import main, record_session
from iohc_toolkit.decoder import SYNC, BitStreamDecoder, crc_kermit, decode_records, parse_frame
from iohc_toolkit import transport
from iohc_toolkit.transport import LinkError, SerialLink

ROOT = Path(__file__).resolve().parents[2]
PUBLIC = ROOT / "captures/examples/upstream"
EXAMPLE = ROOT / "captures/examples/synthetic.jsonl"
BODY = bytes.fromhex("c8 00 112233 445566 aa")


def with_crc(body):
    return body + crc_kermit(body).to_bytes(2, "little")


def cells(data):
    return "".join("0" + f"{byte:08b}"[::-1] + "1" for byte in data)


def at_clock(data, seq=1, final=True):
    runs = []
    for level, group in itertools.groupby(data):
        count = len(list(group))
        runs.append(round(count * 2_000_000 / 38_400) | (int(level) << 15))
    if len(runs) % 2:
        runs.append(0)
    return {
        "type": "capture", "mode": "rmt-runs-v1", "tick_hz": 2_000_000,
        "hex": struct.pack(f"<{len(runs)}H", *runs).hex(), "symbol_count": len(runs) // 2,
        "seq": seq, "burst": 1, "final": final, "frequency_hz": 868950104,
        "config_id": 1, "callback_us": 1000 * seq, "dropped": 0, "rssi_half_dbm": -160,
    }


class DecoderTests(unittest.TestCase):
    def test_devkit_burst_split_across_serial_records(self):
        wire = with_crc(bytes.fromhex("480000003b11223328"))
        burst = at_clock("10" * 224 + SYNC + cells(wire) + "01" * 128)
        records = []
        for offset in range(0, burst["symbol_count"], 120):
            size = min(120, burst["symbol_count"] - offset)
            records.append(dict(burst, seq=len(records) + 1, symbol_count=size,
                                final=offset + size == burst["symbol_count"],
                                hex=burst["hex"][offset * 8:(offset + size) * 8]))
        self.assertEqual(len(records), 4)
        frames = list(decode_records(records))
        self.assertEqual([frame["raw_hex"] for frame in frames], [wire.hex()])

    def test_public_capture_fields_byte_exact(self):
        names = ("phase2_first_capture.csv", "phase2_updown_capture.csv", "phase2_velux_capture.csv")
        total = 0
        for name in names:
            with (PUBLIC / name).open(newline="", encoding="ascii") as source:
                for row in csv.DictReader(source):
                    total += 1
                    with self.subTest(file=name, timestamp=row["timestamp_us"]):
                        wire = bytes.fromhex(row["hex"])
                        frame = parse_frame(wire)
                        self.assertEqual(frame.raw_hex, wire.hex())
                        self.assertEqual(len(wire), int(row["len"]))
                        self.assertEqual(frame.source, row["src"].lower())
                        self.assertEqual(frame.destination, row["dst"].lower())
                        self.assertEqual(frame.command, int(row["cmdid"]))
                        self.assertEqual(frame.mode, "1w" if row["oneway"] == "1" else "2w")
                        self.assertEqual(frame.crc_valid, row["crc_ok"] == "1")
                        self.assertEqual(frame.sequence_counter, int.from_bytes(wire[-10:-8], "big"))
                        self.assertEqual(frame.authentication_hex, wire[-8:-2].hex())
        self.assertEqual(total, 92)

    def test_kermit_and_bad_crc(self):
        self.assertEqual(crc_kermit(b"123456789"), 0x2189)
        frame = parse_frame(with_crc(BODY))
        self.assertEqual(frame.mode, "2w")
        self.assertEqual(frame.destination, "112233")
        self.assertIsNone(frame.command_name)
        self.assertTrue(frame.crc_valid)
        bad = with_crc(BODY)[:-1] + bytes([with_crc(BODY)[-1] ^ 1])
        self.assertFalse(parse_frame(bad).crc_valid)
        self.assertFalse(BitStreamDecoder().feed(SYNC + cells(bad), True)[0][1].crc_valid)
        with self.assertRaises(ValueError):
            parse_frame(with_crc(BODY)[:-1])

    def test_alternate_authentication_layouts(self):
        body = bytes.fromhex("e8 00 112233 445566 30")
        trailer = bytes.fromhex("101112131415")
        wire = with_crc(body + trailer)
        frame = BitStreamDecoder().feed(SYNC + cells(wire), final=True)[0][1]
        self.assertTrue(frame.crc_valid)
        self.assertEqual(frame.authentication_hex, trailer.hex())
        self.assertIsNone(frame.sequence_counter)
        frame = parse_frame(with_crc(bytes.fromhex("ce 00 112233 445566 3d") + trailer))
        self.assertEqual(frame.payload_hex, trailer.hex())
        self.assertEqual(frame.authentication_layout, "2w_challenge_response")
        frame = parse_frame(with_crc(bytes.fromhex("e8 00 112233 445566 ee")))
        self.assertIsNone(frame.authentication_hex)

    def test_gapped_and_contiguous_capture(self):
        wire = with_crc(BODY)
        bits = SYNC + cells(wire)
        cut = next(i for i in range(70, 90) if bits[i - 1] != bits[i])
        parts = [at_clock(bits[:cut], final=False), at_clock(bits[cut:], seq=2)]
        found = list(decode_records(parts))
        self.assertEqual([frame["raw_hex"] for frame in found], [wire.hex()])
        parts[1]["seq"] = 3
        self.assertEqual(list(decode_records(parts)), [])
        self.assertEqual(summarize(parts)["missing_between_blocks"], 1)

    def test_long_mark_can_finish_only_a_crc_valid_terminal_cell(self):
        wire = with_crc(BODY)
        bits = SYNC + cells(wire)
        cut = bits.rstrip("1")
        extended = cut + "1" * 17
        frames = list(decode_records([at_clock(extended + bits)]))
        self.assertEqual([frame["raw_hex"] for frame in frames], [wire.hex(), wire.hex()])
        self.assertTrue(all(frame["crc_valid"] for frame in frames))

        corrupted = wire[:-2] + bytes([wire[-2] ^ 1, wire[-1]])
        bad_mark = (SYNC + cells(corrupted)).rstrip("1") + "1" * 17
        self.assertEqual(list(decode_records([at_clock(bad_mark)])), [])
        self.assertEqual(list(decode_records([at_clock(cut)])), [])

        # Even with a plausible start/stop pattern, a long high within the
        # frame cannot complete a cell before the declared CRC boundary.
        middle = bits.index("1", len(SYNC) + 10)
        before_crc = bits[:middle] + "1" * 17 + bits[middle:]
        self.assertEqual(list(decode_records([at_clock(before_crc)])), [])

    def test_decoder_preserves_unknown_and_bad_framing(self):
        bits = SYNC + cells(with_crc(BODY))
        stream = BitStreamDecoder()
        corrupted = bits[:55] + "|" + bits[56:]
        found = stream.feed(corrupted + bits + bits, final=True)
        self.assertEqual([offset for offset, _ in found], [len(bits), len(bits) * 2])
        self.assertEqual(list(decode_records([at_clock(bits.translate(str.maketrans("01", "10")))],
                                             invert=True))[0]["command"], 0xaa)


class FileTests(unittest.TestCase):
    def test_exports_and_summary_leave_source_unchanged(self):
        original = EXAMPLE.read_bytes()
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            exported = path / "derived.jsonl"
            export(EXAMPLE, exported, "jsonl")
            self.assertEqual(list(load_records(exported)), list(load_records(EXAMPLE)))
            derived = path / "derived.csv"
            export(EXAMPLE, derived, "csv")
            with derived.open(newline="") as file:
                rows = list(csv.DictReader(file))
            self.assertEqual(rows[1]["mode"], "rmt-runs-v1")
            with self.assertRaises(FileExistsError):
                export(EXAMPLE, EXAMPLE, "jsonl")
            self.assertEqual(EXAMPLE.read_bytes(), original)
            summary = summarize(load_records(EXAMPLE))
            self.assertEqual(summary["crc_valid_frames"], 1)
            self.assertEqual(summary["valid_frames_by_source"], {"445566": 1})
            output = path / "decode.jsonl"
            self.assertEqual(main(["decode", str(EXAMPLE), str(output)]), 0)
            self.assertEqual(json.loads(output.read_text())["raw_hex"], with_crc(BODY).hex())
            with redirect_stdout(io.StringIO()) as stdout:
                self.assertEqual(main(["summarize", str(EXAMPLE)]), 0)
                self.assertEqual(json.loads(stdout.getvalue())["crc_valid_frames"], 1)

    def test_record_preserves_device_bytes_and_refuses_overwrite(self):
        raw = b'{ "type": "response", "ok": true }\r\n'
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "original.jsonl"
            with Recorder(path) as recorder:
                recorder.append({"type": "session", "schema": 1})
                recorder.observe(raw, json.loads(raw))
                recorder.observe(b"boot noise\n", None)
                recorder.observe(b'{"not_a_record":true}\n', {"not_a_record": True})
            self.assertIn(raw, path.read_bytes())
            self.assertEqual([r["type"] for r in load_records(path)],
                             ["session", "response", "wire_fragment", "wire_fragment"])
            with self.assertRaises(FileExistsError):
                Recorder(path)

    def test_truncation_and_invalid_pulse_length(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "broken.jsonl"
            path.write_bytes(EXAMPLE.read_bytes().rstrip(b"\n"))
            with self.assertRaisesRegex(ValueError, "missing line terminator"):
                list(load_records(path))
            rows = list(load_records(EXAMPLE))
            rows[1]["hex"] = "00"
            path.write_text("\n".join(map(json.dumps, rows)) + "\n")
            with self.assertRaisesRegex(ValueError, "symbol count"):
                list(load_records(path))


class FakeSerial:
    def __init__(self, **_kwargs):
        self.incoming = bytearray()
        self.closed = False

    def open(self):
        assert self.port == "fake" and not self.dtr and not self.rts

    @property
    def in_waiting(self):
        return min(7, len(self.incoming))

    def write(self, wire):
        tag, command = wire.decode().strip().split(" ", 1)
        self.incoming.extend(b'boot\r\n{"type":"capture"}\n')
        for request_id in ("stale", tag[1:]):
            self.incoming.extend((json.dumps({
                "type": "response", "request_id": request_id, "ok": command != "bad",
                "hash": request_id, "error": "bad command",
            }) + "\n").encode())
        return len(wire)

    def read(self, size):
        result = bytes(self.incoming[:size])
        del self.incoming[:size]
        return result

    def close(self):
        self.closed = True


class ScanLink:
    def __init__(self, devkit=False):
        self.devkit = devkit
        self.profile = None
        self.hz = 868995000 if devkit else 868950000
        self.active = False
        self.buffer = bytearray()
        self.blocks = self.dropped = 0
        self.commands = []
        self.pending = []
        self.outcome = "recorded"
        self.supported = True

    def __enter__(self):
        return self

    def __exit__(self, *_):
        pass

    def read_line(self, deadline):
        import time
        time.sleep(0.001)
        return None

    def request(self, cmd, observe=None, timeout=4):
        self.commands.append(cmd)
        if cmd == "info":
            return dict(profile=self.profile or ("devkit-usb-rx" if self.devkit else "c3-supermini-usb-rx-tx"),
                        schema=1, radio_ready=True, capture_ready=True, bench_scan=self.supported)
        if cmd.startswith("radio frequency "):
            assert not self.active
            self.hz = int(cmd.split()[-1])
        if cmd == "radio status" or cmd.startswith("radio frequency "):
            return dict(requested_hz=self.hz, marcstate=13, config_id=1, bitrate=38383)
        if cmd == "radio registers":
            return {}
        if cmd in ("capture start", "capture stop") or cmd.startswith("bench scan "):
            assert cmd.startswith("bench scan ") != self.devkit
            self.active = cmd == "capture start"
            if self.active:
                return {"ok": True}
            for record in self.pending:
                observe((json.dumps(record) + "\n").encode(), record)
            self.blocks += len(self.pending)
            if not self.devkit:
                if self.outcome == "error":
                    raise LinkError("unconfirmed command")
                return dict(own="112233", result=self.outcome, dropped=self.dropped,
                            blocks=len(self.pending))
        else:
            assert cmd == "capture statistics", cmd
        return dict(active=self.active, dropped=self.dropped, blocks=self.blocks, rearm_errors=0)


class DiscoveryScanTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.output = Path(temp.name) / "trial"
        self.c3, self.devkit = ScanLink(), ScanLink(True)
        self.stdout = io.StringIO()

    def scan(self, *args):
        def connect(port, baudrate):
            self.assertIn((port, baudrate), [("C3", 115200), ("DEV", 921600)])
            return self.c3 if port == "C3" else self.devkit
        with patch("iohc_toolkit.cli.SerialLink", side_effect=connect), \
                redirect_stdout(self.stdout), redirect_stderr(io.StringIO()):
            return main(["bench-scan", "C3", str(self.output), "--pa-byte", "0x50", *args])

    def probes(self):
        return [s for s in self.c3.commands if s.startswith("bench ")]

    def test_defaults_and_exclusive_output(self):
        self.assertEqual(self.scan(), 0)
        self.assertEqual(self.scan(), 1)
        self.assertEqual(self.probes(), ["bench scan 0x50 32 other"])

    def test_unexpected_and_corrupt_frames_preserved_before_valid_reply(self):
        self.c3.profile = "c3-supermini-usb-wifi-rx-tx"
        good = with_crc(bytes.fromhex("c80011223344556629"))
        wires = [with_crc(bytes.fromhex("c800112233445566fe")),
                 with_crc(bytes.fromhex("c80012345644556629")), good[:-1] + bytes([good[-1] ^ 1]), good]
        self.c3.pending = [dict(at_clock(SYNC + cells(wire), seq=i), burst=i, config_id=i,
                                frequency_hz=869849823) for i, wire in enumerate(wires, 1)]
        self.assertEqual(self.scan("--attempts", "3", "--preamble-bytes", "48", "--listen", "3"), 0)
        self.assertEqual(self.probes(), ["bench scan 0x50 48 3"])
        frames = [json.loads(line) for line in (self.output / "1-c3.frames.jsonl").read_text().splitlines()]
        self.assertEqual([f["eligible"] for f in frames], [False, False, False, True])
        self.assertEqual([f["raw_hex"] for f in frames], [w.hex() for w in wires])

    def test_monitor_reply_stops_attempts_and_restores_frequency(self):
        self.devkit.pending = [at_clock(SYNC + cells(with_crc(bytes.fromhex("c80011223344556629"))))]
        self.assertEqual(self.scan("--monitor-port", "DEV", "--monitor-hz", "868295000",
                                   "--attempts", "3"), 0)
        self.assertEqual(len(self.probes()), 1)
        self.assertEqual(self.devkit.hz, 868995000)
        self.assertFalse(self.devkit.active)
        self.assertEqual(len(json.loads(self.stdout.getvalue())[0]["recordings"]["1-devkit"]["replies"]), 1)

    def test_monitor_cleanup_on_uncertain_transmission(self):
        self.c3.outcome = "error"
        self.assertEqual(self.scan("--monitor-port", "DEV", "--monitor-hz", "869895000",
                                   "--attempts", "3"), 1)
        self.assertEqual(len(self.probes()), 1)
        self.assertFalse(self.devkit.active)
        self.assertEqual(self.devkit.hz, 868995000)

    def test_no_retry_without_c3_capture_blocks(self):
        self.assertEqual(self.scan("--attempts", "3"), 0)
        self.assertEqual(len(self.probes()), 1)

    def test_explicit_retries_on_recorded_noise(self):
        self.c3.pending = [at_clock("10101010")]
        self.assertEqual(self.scan("--attempts", "3", "--listen", "all"), 0)
        self.assertEqual(self.probes(), ["bench scan 0x50 32 all"] * 3)

    def test_no_retry_after_busy(self):
        self.c3.outcome = "channel_busy"
        self.assertEqual(self.scan("--attempts", "3"), 0)
        self.assertEqual(len(self.probes()), 1)

    def test_no_retry_on_loss(self):
        self.c3.dropped = 1
        self.assertEqual(self.scan("--attempts", "3"), 0)
        self.assertEqual(len(self.probes()), 1)

    def test_wrong_profile_or_invalid_options_never_transmit(self):
        self.assertEqual(self.scan("--preamble-bytes", "513"), 1)
        self.assertEqual(self.scan("--monitor-port", "c3"), 1)
        self.assertEqual(self.scan("--monitor-hz", "868295000"), 1)
        self.c3.devkit = True
        self.assertEqual(self.scan(), 1)
        self.assertEqual(self.probes(), [])

    def test_old_firmware_never_probed(self):
        self.c3.supported = False
        self.assertEqual(self.scan(), 1)
        self.assertEqual(self.probes(), [])

    def test_retunes_never_stitch_a_reply_across_channels(self):
        bits = SYNC + cells(with_crc(bytes.fromhex("c80011223344556629")))
        first = at_clock(bits[:70], final=False)
        last = at_clock(bits[70:], seq=2)
        self.assertEqual(len(list(decode_records([first, last]))), 1)
        self.c3.pending = [first, dict(last, config_id=2, frequency_hz=868249878)]
        self.assertEqual(self.scan(), 0)
        self.assertEqual((self.output / "1-c3.frames.jsonl").read_bytes(), b"")


class SerialTests(unittest.TestCase):
    @patch("iohc_toolkit.cli.SerialLink")
    def test_network_status_uses_usb(self, serial_link):
        request = serial_link.return_value.__enter__.return_value.request
        for action, reply in (("wifi-status", {"wifi": "online", "ipv4": "192.0.2.1"}),
                              ("http-status", {"http": "ready", "esp_error": 0})):
            with self.subTest(action=action):
                serial_link.reset_mock()
                request.return_value = reply
                with redirect_stdout(io.StringIO()) as output:
                    self.assertEqual(main([action, "C3"]), 0)
                serial_link.assert_called_once_with("C3", baudrate=115200)
                request.assert_called_once_with(action.replace("-", " "))
                self.assertEqual(json.loads(output.getvalue()), reply)

    @unittest.skipUnless(sys.platform == "linux", "Linux USB Serial/JTAG handling")
    def test_native_usb_selection_uses_resolved_port_and_usb_id(self):
        native = SimpleNamespace(device="/dev/ttyACM0", vid=0x303A, pid=0x1001)
        other = SimpleNamespace(device="/dev/ttyACM1", vid=0x2341, pid=0x0043)
        stable_path = "/dev/serial/by-id/esp32-c3"
        with patch.object(transport.os.path, "realpath", side_effect=lambda path:
                          native.device if path == stable_path else path), \
                patch.object(transport.list_ports, "comports", return_value=[native, other]):
            self.assertIs(transport._serial_class(stable_path), transport._LinuxNativeUsbSerial)
            self.assertIs(transport._serial_class(native.device), transport._LinuxNativeUsbSerial)
            self.assertIs(transport._serial_class(other.device), transport.serial.Serial)
            self.assertIs(transport._serial_class("/dev/ttyUSB0"), transport.serial.Serial)

    @unittest.skipUnless(sys.platform == "linux", "Linux USB Serial/JTAG handling")
    def test_native_usb_clears_dtr_and_rts_with_one_ioctl(self):
        device = transport._LinuxNativeUsbSerial()
        device.fd = 42
        device.dtr = False
        device.rts = False
        with patch.object(transport.fcntl, "ioctl") as ioctl:
            device._update_dtr_state()
        tio = transport.termios
        ioctl.assert_called_once_with(42, tio.TIOCMBIC, struct.pack("I", tio.TIOCM_DTR | tio.TIOCM_RTS))

    @patch("iohc_toolkit.transport.time.sleep")
    @patch("iohc_toolkit.transport.serial.Serial")
    def test_devkit_switches_to_app_rate_after_open(self, serial_port, sleep):
        events = []
        device = serial_port.return_value
        device.open.side_effect = lambda: events.append("open")
        sleep.side_effect = lambda _seconds: events.append("settle")
        with patch.object(type(device), "baudrate", new_callable=PropertyMock, create=True) as baud:
            baud.side_effect = lambda rate: events.append(rate)
            with SerialLink("DEVKIT", baudrate=921600):
                serial_port.assert_called_once_with(baudrate=115200, timeout=0.1, write_timeout=2)
        self.assertEqual(events, ["open", "settle", 921600])
        device.close.assert_called_once_with()

    @patch("iohc_toolkit.cli.SerialLink")
    def test_devkit_uart_rate(self, serial_link):
        serial_link.return_value.__enter__.return_value.request.return_value = {"ok": True}
        with redirect_stdout(io.StringIO()):
            self.assertEqual(main(["--baud", "921600", "info", "DEVKIT"]), 0)
        serial_link.assert_called_once_with("DEVKIT", baudrate=921600)

    @patch("iohc_toolkit.cli.SerialLink")
    def test_bench_discovery_sends_one_explicit_command(self, serial_link):
        serial_link.return_value.__enter__.return_value.request.return_value = {"result": "timeout"}
        with redirect_stdout(io.StringIO()) as stdout:
            result = main(["bench-discover", "COM_TEST", "--pa-byte", "0x0A"])
        self.assertEqual(result, 0)
        serial_link.assert_called_once_with("COM_TEST", baudrate=115200)
        serial_link.return_value.__enter__.return_value.request.assert_called_once_with("bench discover 0x0a")
        self.assertEqual(json.loads(stdout.getvalue()), {"result": "timeout"})

    @patch("iohc_toolkit.cli.SerialLink")
    def test_bench_discovery_rejects_bad_pa_before_opening_port(self, serial_link):
        for args in ([], ["--pa-byte", "0x100"], ["--pa-byte", "0x+A"]):
            with self.subTest(args=args), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                main(["bench-discover", "COM_TEST", *args])
        serial_link.assert_not_called()

    @patch("iohc_toolkit.transport.serial.Serial", FakeSerial)
    def test_interleaved_capture_and_partial_serial_reads(self):
        seen = []
        with SerialLink("fake") as link:
            result = link.request("info", lambda raw, record: seen.append((raw, record)))
            self.assertNotEqual(result["hash"], "stale")
            self.assertIsNone(seen[0][1])
            self.assertEqual(seen[1][1]["type"], "capture")
            with self.assertRaisesRegex(LinkError, "bad command"):
                link.request("bad")
            with self.assertRaises(ValueError):
                link.request("info\nradio reset")
        self.assertTrue(link.port.closed)

    def test_record_session_saves_config_and_drained_blocks(self):
        block = at_clock(SYNC + cells(with_crc(BODY)))

        class FakeReceiver:
            def __init__(self):
                self.buffer = bytearray()
                self.commands = []

            def request(self, command, observe=None, **_kwargs):
                self.commands.append(command)
                response = {"type": "response", "ok": True}
                if command == "info":
                    response["schema"] = 1
                elif command == "radio status":
                    response.update({"config_id": 1, "bitrate": 38400})
                elif command == "capture stop":
                    response["blocks"] = 1
                    observe((json.dumps(block) + "\n").encode(), block)
                return response

            def read_line(self, _deadline):
                raise KeyboardInterrupt

        with tempfile.TemporaryDirectory() as temp, redirect_stdout(io.StringIO()):
            target = Path(temp) / "recording.jsonl"
            args = SimpleNamespace(port="fake", output=target, label="test", note="fixture",
                                   show_hex=False, seconds=None)
            receiver = FakeReceiver()
            record_session(args, receiver)
            self.assertEqual(receiver.commands[-2:], ["capture start", "capture stop"])
            rows = list(load_records(target))
            self.assertEqual(rows[0]["label"], "test")
            self.assertEqual(rows[1], block)
            self.assertTrue(rows[2]["complete"])
            self.assertEqual(summarize(rows)["crc_valid_frames"], 1)


if __name__ == "__main__":
    unittest.main()
