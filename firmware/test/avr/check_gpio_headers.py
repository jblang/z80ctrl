"""Syntax-check the GPIO API against the supported AVR device headers.

Run with Python 3; set AVR_INCLUDE_DIR if the PlatformIO AVR headers are elsewhere.
This is a header/API check, not AVR code generation or a timing measurement.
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

SOURCE = r"""
#include "avr_gpio.h"
#define PORT_ID A
void probe(unsigned char mask, int condition) {
    GPIO_OUTPUT(PORT_ID, mask);
    GPIO_INPUT(PORT_ID, GPIO_PIN2);
    GPIO_WRITE(PORT_ID, 3);
    GPIO_SET(PORT_ID, 1);
    GPIO_CLEAR(PORT_ID, 1);
    GPIO_TOGGLE(PORT_ID, 1);
    if (condition) GPIO_PULLUP_ON(PORT_ID, mask);
    else GPIO_PULLUP_OFF(PORT_ID, mask);
    (void)GPIO_READ(PORT_ID);
    (void)GPIO_LATCH_READ(PORT_ID);
    (void)(GPIO_WRITE(PORT_ID, 1), GPIO_READ(PORT_ID));
}
"""

TARGETS = (
    ("ATmega1284P", 5),
    ("AVR128DB64", 104),
)


def main():
    if not CLANG or not (INCLUDE / "avr/io.h").exists():
        print("clang and AVR_INCLUDE_DIR with avr/io.h are required", file=sys.stderr)
        return 2

    failed = False
    for device, architecture in TARGETS:
        command = [
            CLANG,
            "-fsyntax-only",
            "-x", "c",
            "-std=gnu11",
            "-Wno-unknown-attributes",
            "-Wno-macro-redefined",
            f"-I{INCLUDE}",
            f"-I{ROOT / 'lib/avr'}",
            f"-D__AVR_{device}__",
            f"-D__AVR_ARCH__={architecture}",
            "-",
        ]
        result = subprocess.run(command, input=SOURCE, text=True, capture_output=True)
        print(f"{device}: {'PASS' if result.returncode == 0 else 'FAIL'}")
        if result.returncode:
            sys.stderr.write(result.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
