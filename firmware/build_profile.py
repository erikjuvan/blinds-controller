"""Build a board profile with an isolated ESP-IDF configuration."""
import argparse
from dataclasses import dataclass
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


@dataclass(frozen=True)
class BuildProfile:
    target: str
    enable_rf_transmit: bool
    enable_wifi: bool = False
    cc1101_standby: str | None = None
    modem_sleep: str = "NONE"
    cpu_dfs: bool = False
    auto_light_sleep: bool = False


PROFILES = {
    # The four development profiles default to a fixed 160 MHz CPU.
    # ESP32 DevKit, USB-to-UART, Wi-Fi off, receive diagnostics only.
    "devkit-usb-rx": BuildProfile(target="esp32", enable_rf_transmit=False),
    # ESP32-C3 SuperMini, native USB, Wi-Fi off, continuous CC1101 RX, no TX.
    "c3-supermini-usb-rx": BuildProfile(target="esp32c3", enable_rf_transmit=False),
    # ESP32-C3 SuperMini, native USB, Wi-Fi off, continuous CC1101 RX and bench TX.
    "c3-supermini-usb-rx-tx": BuildProfile(target="esp32c3", enable_rf_transmit=True),
    # ESP32-C3 SuperMini, native USB and Wi-Fi, continuous CC1101 RX and TX by default.
    # Wi-Fi modem sleep is off by default.
    "c3-supermini-usb-wifi-rx-tx": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True),

    # All numbered profiles use the ESP32-C3 SuperMini, native USB, Wi-Fi and TX.
    # The CC1101 setting describes its state between RF operations.
    # DFS and automatic light sleep profiles use a 40–160 MHz CPU range.
    # Maximum modem sleep profiles use a listen interval of 3 beacons.
    # Wi-Fi modem sleep off; CC1101 IDLE; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps00": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True, cc1101_standby="IDLE"),
    # Wi-Fi modem sleep off; CC1101 IDLE; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps01": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", cpu_dfs=True),
    # Wi-Fi modem sleep off; CC1101 SLEEP; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps02": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True, cc1101_standby="SLEEP"),
    # Wi-Fi modem sleep off; CC1101 SLEEP; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps03": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", cpu_dfs=True),
    # Minimum Wi-Fi modem sleep; CC1101 IDLE; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps04": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MIN"),
    # Minimum Wi-Fi modem sleep; CC1101 IDLE; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps05": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MIN", cpu_dfs=True),
    # Minimum Wi-Fi modem sleep; CC1101 IDLE; CPU DFS and automatic light sleep.
    "c3-supermini-usb-wifi-tx-ps06": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MIN", cpu_dfs=True, auto_light_sleep=True),
    # Minimum Wi-Fi modem sleep; CC1101 SLEEP; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps07": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MIN"),
    # Minimum Wi-Fi modem sleep; CC1101 SLEEP; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps08": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MIN", cpu_dfs=True),
    # Minimum Wi-Fi modem sleep; CC1101 SLEEP; CPU DFS and automatic light sleep.
    "c3-supermini-usb-wifi-tx-ps09": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MIN", cpu_dfs=True, auto_light_sleep=True),
    # Maximum Wi-Fi modem sleep; CC1101 IDLE; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps10": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MAX", cpu_dfs=False),
    # Maximum Wi-Fi modem sleep; CC1101 IDLE; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps11": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MAX", cpu_dfs=True),
    # Maximum Wi-Fi modem sleep; CC1101 IDLE; CPU DFS and automatic light sleep.
    "c3-supermini-usb-wifi-tx-ps12": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="IDLE", modem_sleep="MAX", cpu_dfs=True, auto_light_sleep=True),
    # Maximum Wi-Fi modem sleep; CC1101 SLEEP; CPU fixed at 160 MHz.
    "c3-supermini-usb-wifi-tx-ps13": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MAX", cpu_dfs=False),
    # Maximum Wi-Fi modem sleep; CC1101 SLEEP; CPU DFS, automatic light sleep off.
    "c3-supermini-usb-wifi-tx-ps14": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MAX", cpu_dfs=True),
    # Maximum Wi-Fi modem sleep; CC1101 SLEEP; CPU DFS and automatic light sleep.
    "c3-supermini-usb-wifi-tx-ps15": BuildProfile(
        target="esp32c3", enable_rf_transmit=True, enable_wifi=True,
        cc1101_standby="SLEEP", modem_sleep="MAX", cpu_dfs=True, auto_light_sleep=True),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    args = parser.parse_args()
    if "IDF_PATH" not in os.environ:
        parser.error("activate ESP-IDF v5.5.6 first")
    firmware = Path(__file__).resolve().parent
    build = firmware.parent / "build" / args.profile
    profile = PROFILES[args.profile]
    target = profile.target
    env = dict(os.environ, IDF_TARGET=target)
    tools = Path(env["IDF_PATH"]) / "tools"
    # EIM's C3-only PowerShell profile may omit a subsequently installed compiler.
    if target == "esp32" and not shutil.which("xtensa-esp32-elf-gcc"):
        manifest = json.loads((tools / "tools.json").read_text(encoding="utf-8"))
        tool = next(t for t in manifest["tools"] if t["name"] == "xtensa-esp-elf")
        version = next(v["name"] for v in tool["versions"] if v["status"] == "recommended")
        root = Path(env.get("IDF_TOOLS_PATH", Path.home() / ".espressif"))
        compiler = root / "tools" / tool["name"] / version / tool["name"] / "bin"
        env["PATH"] = str(compiler) + os.pathsep + env["PATH"]
        if not shutil.which("xtensa-esp32-elf-gcc", path=env["PATH"]):
            parser.error("install xtensa-esp-elf with ESP-IDF's idf_tools.py")
    python = sys.executable
    if env.get("IDF_PYTHON_ENV_PATH"):
        python = str(Path(env["IDF_PYTHON_ENV_PATH"]) /
                     ("Scripts/python.exe" if os.name == "nt" else "bin/python"))
    controller = "ON" if profile.enable_rf_transmit else "OFF"
    wifi = "ON" if profile.enable_wifi else "OFF"
    power_options = []
    if profile.cc1101_standby is not None:
        build.mkdir(parents=True, exist_ok=True)
        defaults = build / "sdkconfig.power.defaults"
        pm_enable = "y" if profile.cpu_dfs else "n"
        light_sleep = "y" if profile.auto_light_sleep else "n"
        defaults_text = (
            f"CONFIG_IOHC_WIFI_CC1101_{profile.cc1101_standby}=y\n"
            f"CONFIG_IOHC_WIFI_{profile.modem_sleep}_MODEM_SLEEP=y\n"
            "CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_160=y\n"
            f"CONFIG_PM_ENABLE={pm_enable}\n"
            f"CONFIG_FREERTOS_USE_TICKLESS_IDLE={light_sleep}\n"
            f"CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION={light_sleep}\n"
        )
        if not defaults.exists() or defaults.read_text(encoding="utf-8") != defaults_text:
            defaults.write_text(defaults_text, encoding="utf-8")
        power_options = [
            f"-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;{defaults.as_posix()}",
            f"-DIOHC_POWER_PROFILE={args.profile}",
            f"-DIOHC_POWER_CC1101_STANDBY={profile.cc1101_standby}",
            f"-DIOHC_POWER_CPU_DFS={'ON' if profile.cpu_dfs else 'OFF'}",
            f"-DIOHC_POWER_AUTO_LIGHT_SLEEP={'ON' if profile.auto_light_sleep else 'OFF'}",
            f"-DIOHC_POWER_MODEM_SLEEP={profile.modem_sleep}",
        ]
    subprocess.run([
        python, str(tools / "idf.py"), "-C", str(firmware), "-B", str(build),
        f"-DIDF_TARGET={target}", f"-DSDKCONFIG={(build / 'sdkconfig').as_posix()}",
        f"-DIOHC_BUILD_CONTROLLER={controller}", f"-DIOHC_BUILD_WIFI={wifi}",
        *power_options, "build",
    ], check=True, env=env)


if __name__ == "__main__":
    main()
