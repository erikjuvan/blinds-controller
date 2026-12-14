"""Verify all three stock firmware builds in the ESP-IDF Python environment."""
import json
from pathlib import Path

from elftools.elf.elffile import ELFFile


ROOT = Path(__file__).resolve().parents[1]
PINS = ("SCLK", "MISO", "MOSI", "CS", "DATA", "CARRIER")
BENCH = {"bench_discover_parse", "bench_scan_parse", "bench_pair_parse", "bench_trace_parse",
         "iohc_prepare_enrollment", "iohc_save_enrollment", "iohc_cc1101_probe",
         "iohc_cc1101_discover", "iohc_esp_radio_open", "iohc_esp_radio_open_passive",
         "iohc_oneway_frame", "iohc_reserve_oneway", "iohc_cc1101_send_oneway",
         "iohc_oneway_execute", "iohc_restore_diagnostic_rx", "iohc_command_execute",
         "iohc_command_queue_init", "iohc_command_service_next"}


def verify(profile, target, pins, bench=False):
    build = ROOT / "build" / profile
    config = json.loads((build / "config/sdkconfig.json").read_text(encoding="utf-8"))
    actual = tuple(config["IOHC_GPIO_" + pin] for pin in PINS)
    if config["IDF_TARGET"] != target or actual != pins:
        raise ValueError(f"{profile}: unexpected target or pin map {actual}")
    devkit = target == "esp32"
    if config.get("IOHC_DEVKIT_RX_OFFSET_HZ", 0) != (45000 if devkit else 0):
        raise ValueError(f"{profile}: unexpected startup receive offset")
    console = "ESP_CONSOLE_NONE" if devkit else "ESP_CONSOLE_USB_SERIAL_JTAG"
    if not config.get(console) or config["FREERTOS_HZ"] != 1000:
        raise ValueError(f"{profile}: unexpected console or tick rate")
    with (build / "iohc_rx.elf").open("rb") as stream:
        if f'"profile":"{profile}"'.encode("ascii") not in stream.read():
            raise ValueError(f"{profile}: incorrect USB info profile")
        stream.seek(0)
        elf = ELFFile(stream)
        if elf["e_machine"] != ("EM_XTENSA" if devkit else "EM_RISCV"):
            raise ValueError(f"{profile}: wrong ELF architecture")
        symbols = {s.name for s in elf.get_section_by_name(".symtab").iter_symbols()}
    if symbols & BENCH != (BENCH if bench else set()):
        raise ValueError(f"{profile}: incorrect bench symbols")
    expected = "uart_read_bytes" if devkit else "usb_serial_jtag_read_bytes"
    if expected not in symbols or "rf_capture_start" not in symbols:
        raise ValueError(f"{profile}: missing transport or capture")
    if not bench and any(s.startswith("iohc_cc1101_") for s in symbols):
        raise ValueError(f"{profile}: controller radio linked into receiver")
    print(f"{profile}: {target}, {actual}, {expected}, bench={bench}")


if __name__ == "__main__":
    verify("devkit-usb-rx", "esp32", (18, 19, 23, 5, 21, 22))
    verify("c3-supermini-usb-rx", "esp32c3", (4, 5, 6, 7, 3, 10))
    verify("c3-supermini-usb-rx-tx", "esp32c3", (4, 5, 6, 7, 3, 10), bench=True)
