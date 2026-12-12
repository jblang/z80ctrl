"""Syntax-check the peripheral backends against installed AVR device headers.

Set AVR_INCLUDE_DIR if the PlatformIO AVR headers are elsewhere. This cannot
replace a target compile/link or AVR disassembly.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
INCLUDE = Path(
    os.environ.get(
        "AVR_INCLUDE_DIR",
        Path.home() / ".platformio/packages/toolchain-atmelavr/avr/include",
    )
)
CLANG = shutil.which("clang")
TARGETS = ("ATmega1284P", "AVR128DB64")
SOURCES = ("lib/avr/avr_timer.c", "lib/avr/avr_uart.c",
           "lib/avr/avr_spi.c", "lib/peripherals/chipsel.c")


def main():
    if not CLANG or not (INCLUDE / "avr/io.h").exists():
        print("clang and AVR_INCLUDE_DIR with avr/io.h are required", file=sys.stderr)
        return 2

    failed = False
    for device in TARGETS:
        target = [CLANG, "--target=avr", f"-mmcu={device.lower()}",
                  "-ffreestanding", "-fsyntax-only"]
        # Some Clang builds support AVR but lack newer device names. Probe
        # without project headers so a source error can never cause a skip.
        probe = subprocess.run([*target, "-x", "c", "-"], input="", text=True,
                               capture_output=True)
        if probe.returncode:
            if ("unknown target CPU" in probe.stderr
                    and os.environ.get("Z80CTRL_REQUIRE_AVR_HEADERS") != "1"):
                print(f"Skipping {device} peripheral checks. Clang does not support this CPU.",
                      file=sys.stderr)
                continue
            sys.stderr.write(probe.stderr)
            failed = True
            continue
        for source in SOURCES:
            command = [
                *target, "-O1", "-std=gnu11",
                "-Wall", "-Wextra", "-Werror",
                "-Wno-unknown-attributes",
                "-isystem", str(INCLUDE),
                f"-I{ROOT / 'lib/avr'}",
                f"-I{ROOT / 'lib/peripherals'}",
                "-DF_CPU=20000000UL",
                str(ROOT / source),
            ]
            result = subprocess.run(command, text=True, capture_output=True)
            print(f"{device} {source}: {'PASS' if result.returncode == 0 else 'FAIL'}")
            if result.returncode:
                sys.stderr.write(result.stderr)
                failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
