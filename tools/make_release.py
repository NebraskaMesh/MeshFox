#!/usr/bin/env python3
"""Make the MeshFox release bundle for the Cardputer-Adv.

Run after `pio run -e meshfox`. Reads the version from src/ui/strings.h
(splash_version), merges bootloader + partitions + firmware into one
full-flash image with esptool, and writes into release/:

  MeshFox-<ver>-CardputerADV-full.bin     whole flash from 0x0 (web flasher / esptool)
  MeshFox-<ver>-CardputerADV-update.bin   firmware.bin alone (write at 0x10000)
  SHA256SUMS.txt

No boot_app0.bin is included: a blank otadata boots app0 directly.
"""

import hashlib
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build" / "meshfox"
STRINGS_H = ROOT / "src" / "ui" / "strings.h"
RELEASE_DIR = ROOT / "release"

# Build artifacts and their flash offsets for merge-bin.
PARTS = [
    ("bootloader.bin", 0x0),
    ("partitions.bin", 0x8000),
    ("firmware.bin", 0x10000),
]


def die(msg):
    print(f"make_release: error: {msg}", file=sys.stderr)
    sys.exit(1)


def read_version():
    m = re.search(r'splash_version\s*=\s*"([^"]+)"', STRINGS_H.read_text(encoding="utf-8"))
    if not m:
        die(f'could not find splash_version = "..." in {STRINGS_H}')
    return m.group(1)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    if not BUILD_DIR.is_dir():
        die(f"build dir not found: {BUILD_DIR} (run: pio run -e meshfox)")
    missing = [name for name, _ in PARTS if not (BUILD_DIR / name).is_file()]
    if missing:
        die(f"missing build artifact(s) in {BUILD_DIR}: {', '.join(missing)} "
            f"(run: pio run -e meshfox)")

    version = read_version()
    RELEASE_DIR.mkdir(exist_ok=True)
    full_path = RELEASE_DIR / f"MeshFox-{version}-CardputerADV-full.bin"
    update_path = RELEASE_DIR / f"MeshFox-{version}-CardputerADV-update.bin"

    # One esptool sanity check first, so a missing module gets a clear message
    # instead of a raw CalledProcessError from merge-bin.
    probe = subprocess.run([sys.executable, "-m", "esptool", "version"],
                           capture_output=True, text=True)
    if probe.returncode != 0:
        die("esptool not found (install it: pip install esptool)")

    # Merge into one image. No boot_app0.bin: a blank otadata boots app0.
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "merge-bin",
           "-o", str(full_path),
           "--flash-mode", "dio", "--flash-freq", "80m", "--flash-size", "8MB"]
    for name, addr in PARTS:
        cmd += [f"{addr:#x}", str(BUILD_DIR / name)]
    try:
        subprocess.run(cmd, check=True)
    except subprocess.CalledProcessError as e:
        die(f"esptool merge-bin failed (exit {e.returncode})")

    shutil.copyfile(BUILD_DIR / "firmware.bin", update_path)

    sums = RELEASE_DIR / "SHA256SUMS.txt"
    lines = [f"{sha256(p)}  {p.name}" for p in (full_path, update_path)]
    sums.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"MeshFox {version} release bundle -> {RELEASE_DIR}")
    for p in (full_path, update_path):
        print(f"  {p.name}  ({p.stat().st_size:,} bytes)")
    print("  SHA256SUMS.txt")


if __name__ == "__main__":
    main()