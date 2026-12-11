"""Build a board profile with an isolated ESP-IDF configuration."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

PROFILES = {
    "devkit-rx": ("esp32", "OFF"),
    "supermini-rx": ("esp32c3", "OFF"),
    "supermini-bench": ("esp32c3", "ON"),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    args = parser.parse_args()
    if "IDF_PATH" not in os.environ:
        parser.error("activate ESP-IDF v5.5.6 first")
    firmware = Path(__file__).resolve().parent
    build = firmware.parent / "build" / args.profile
    target, controller = PROFILES[args.profile]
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
    subprocess.run([
        python, str(tools / "idf.py"), "-C", str(firmware), "-B", str(build),
        f"-DIDF_TARGET={target}", f"-DSDKCONFIG={(build / 'sdkconfig').as_posix()}",
        f"-DIOHC_BUILD_CONTROLLER={controller}", "build",
    ], check=True, env=env)


if __name__ == "__main__":
    main()
