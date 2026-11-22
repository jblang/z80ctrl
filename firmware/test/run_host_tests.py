"""Run the sanitized firmware mocks and AVR header checks."""

from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))
SANITIZER_FLAGS = (
    "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
)


def run_memory_transfer_test(clang, build_dir):
    executable = Path(build_dir) / "memory-transfer"
    mock = "test/memory_transfer_mock"
    # Link only the production functions reached by this test and its mocks.
    strip_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    command = [
        clang, "-std=gnu11", *SANITIZER_FLAGS,
        "-ffunction-sections", "-fdata-sections", strip_unused,
        "-DBOARD_REV=6", "-DBANK_PORT=0x78", "-DTMS_BASE=0xBE",
        f"-I{mock}", "-Iinclude", "-Ilib/bus", "-Ilib/fatfs",
        "-Ilib/avr", "-Ilib/emulation", "-Ilib/iox", "-Ilib/peripherals", "-Ilib/util",
        "-include", f"{mock}/stdio_compat.h",
        f"{mock}_test.c", "lib/bus/memory.c", "lib/emulation/filedma.c",
        "lib/emulation/disk.c", "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/xmodem.c",
        "src/memory.c", "src/file.c", "-o", str(executable),
    ]
    print("rev6 memory transfer and FatFs mocks", flush=True)
    subprocess.run(command, cwd=ROOT, check=True)
    subprocess.run([executable], check=True)


def main():
    clang = shutil.which("clang")
    if clang is None:
        print("clang with AddressSanitizer and UndefinedBehaviorSanitizer is required", file=sys.stderr)
        return 1

    try:
        with TemporaryDirectory(prefix="z80ctrl-host-") as build_dir:
            for device, architecture in DEVICES:
                for peripheral in ("uart", "spi", "timer"):
                    mock = f"test/avr_{peripheral}_mock"
                    executable = Path(build_dir) / f"{device}-{peripheral}"
                    command = [
                        clang,
                        "-std=c11", *SANITIZER_FLAGS,
                        f"-D__AVR_{device}__",
                        f"-D__AVR_ARCH__={architecture}",
                        "-DF_CPU=20000000UL",
                        f"-I{mock}", "-Ilib/avr",
                        f"{mock}_test.c", "-o", str(executable),
                    ]
                    print(f"{device} {peripheral} mock", flush=True)
                    subprocess.run(command, cwd=ROOT, check=True)
                    subprocess.run([executable], check=True)

            run_memory_transfer_test(clang, build_dir)

            for script in ("check_gpio_headers.py", "check_peripheral_headers.py"):
                print(script, flush=True)
                subprocess.run([sys.executable, f"test/avr/{script}"], cwd=ROOT, check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        return 1

    print("Host regression suite passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
