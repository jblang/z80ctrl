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
TARGETS = (("ATmega1284P", 5), ("AVR128DB64", 104))
SOURCES = ("lib/avr/avr_timer.c", "lib/avr/avr_uart.c",
           "lib/avr/avr_spi.c", "lib/peripherals/chipsel.c")


def main():
    if not CLANG or not (INCLUDE / "avr/io.h").exists():
        print("clang and AVR_INCLUDE_DIR with avr/io.h are required", file=sys.stderr)
        return 2

    failed = False
    for device, architecture in TARGETS:
        for source in SOURCES:
            command = [
                CLANG, "-fsyntax-only", "-O1", "-std=gnu11",
                "-Wall", "-Wextra", "-Werror",
                "-Wno-asm-operand-widths", "-Wno-unknown-attributes",
                "-Wno-macro-redefined", "-Wno-sometimes-uninitialized",
                f"-I{INCLUDE}", f"-I{ROOT / 'lib/avr'}",
                f"-I{ROOT / 'lib/peripherals'}",
                "-DF_CPU=20000000UL", f"-D__AVR_{device}__",
                f"-D__AVR_ARCH__={architecture}",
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
