"""Serial enumeration and a bounded request/response transport."""
import json
import os
import secrets
import struct
import sys
import time
from collections.abc import Callable

import serial
from serial.tools import list_ports

if sys.platform == "linux":
    import fcntl
    import termios

MAX_LINE = 4096
MAX_COMMAND = 90
DEVKIT_USB_RX = "devkit-usb-rx"
C3_SUPERMINI_USB_RX_TX = "c3-supermini-usb-rx-tx"
C3_USB_CONTROLLER_PROFILES = (
    C3_SUPERMINI_USB_RX_TX,
    "c3-supermini-usb-wifi-rx-tx",
    "c3-supermini-usb-wifi-tx-ps00",
    "c3-supermini-usb-wifi-tx-ps01",
    "c3-supermini-usb-wifi-tx-ps02",
    "c3-supermini-usb-wifi-tx-ps03",
    "c3-supermini-usb-wifi-tx-ps04",
    "c3-supermini-usb-wifi-tx-ps05",
    "c3-supermini-usb-wifi-tx-ps06",
    "c3-supermini-usb-wifi-tx-ps07",
    "c3-supermini-usb-wifi-tx-ps08",
    "c3-supermini-usb-wifi-tx-ps09",
    "c3-supermini-usb-wifi-tx-ps10",
    "c3-supermini-usb-wifi-tx-ps11",
    "c3-supermini-usb-wifi-tx-ps12",
    "c3-supermini-usb-wifi-tx-ps13",
    "c3-supermini-usb-wifi-tx-ps14",
    "c3-supermini-usb-wifi-tx-ps15",
)
DEVKIT_BAUDRATE = 921600


class LinkError(RuntimeError):
    """The device rejected a request or the serial exchange failed."""


def devices() -> list[dict]:
    return [
        {"port": p.device, "description": p.description, "vid": p.vid, "pid": p.pid}
        for p in list_ports.comports()
    ]


def record_from_line(line: bytes) -> dict | None:
    try:
        record = json.loads(line)
    except (ValueError, UnicodeError):
        return None
    return record if isinstance(record, dict) else None


class _LinuxNativeUsbSerial(serial.Serial):
    def _update_dtr_state(self):
        if not self._dtr_state and not self._rts_state:
            # pySerial clears DTR first on open. The C3 resets if RTS is still high.
            mask = struct.pack("I", termios.TIOCM_DTR | termios.TIOCM_RTS)
            fcntl.ioctl(self.fd, termios.TIOCMBIC, mask)
        else:
            super()._update_dtr_state()


def _serial_class(port: str):
    if sys.platform == "linux":
        device = os.path.realpath(port)
        if device.startswith("/dev/ttyACM") and any(
            info.device == device and (info.vid, info.pid) == (0x303A, 0x1001)
            for info in list_ports.comports()
        ):
            return _LinuxNativeUsbSerial
    return serial.Serial


class SerialLink:
    def __init__(self, port: str, baudrate: int = 115200):
        devkit = baudrate == DEVKIT_BAUDRATE
        self.port = _serial_class(port)(baudrate=115200 if devkit else baudrate, timeout=0.1, write_timeout=2)
        self.port.dtr = False
        self.port.rts = False
        self.port.port = port
        self.port.open()
        if devkit:
            # Give the ESP32 time to boot before switching its CP210x connection to the app rate.
            try:
                time.sleep(0.5)
                self.port.baudrate = baudrate
            except BaseException:
                self.port.close()
                raise
        self.buffer = bytearray()

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        self.port.close()

    def read_line(self, deadline: float) -> bytes | None:
        """Read one complete wire record. Return oversized data as raw fragments."""
        while True:
            end = self.buffer.find(b"\n", 0, MAX_LINE)
            if end != -1:
                result = bytes(self.buffer[:end + 1])
                del self.buffer[:end + 1]
                return result
            if len(self.buffer) >= MAX_LINE:
                result = bytes(self.buffer[:MAX_LINE])
                del self.buffer[:MAX_LINE]
                return result
            if time.monotonic() >= deadline:
                return None
            self.buffer.extend(self.port.read(min(MAX_LINE, self.port.in_waiting or 1)))

    def request(self, command: str, observe: Callable[[bytes, dict | None], None] | None = None,
                timeout: float = 4) -> dict:
        if not (0 < len(command) <= MAX_COMMAND and command.isascii()
                and all(" " <= char <= "~" for char in command)):
            raise ValueError("invalid serial command")
        request_id = secrets.token_hex(4)
        # Leading LF recovers from an interrupted previous command.
        wire = f"\n@{request_id} {command}\n".encode("ascii")
        if self.port.write(wire) != len(wire):
            raise LinkError("short serial write")
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            raw = self.read_line(deadline)
            if raw is None:
                break
            message = record_from_line(raw)
            if observe is not None:
                observe(raw, message)
            if (message and message.get("type") == "response"
                    and message.get("request_id") == request_id):
                if message.get("ok") is not True:
                    raise LinkError(message.get("error", "device rejected the command"))
                return message
        raise LinkError(f"timed out waiting for {command}")
