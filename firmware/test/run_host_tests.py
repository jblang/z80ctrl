"""Run the sanitized peripheral mocks and AVR header checks."""

from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))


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
                        "-std=c11", "-O1", "-g",
                        "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=all",
                        f"-D__AVR_{device}__",
                        f"-D__AVR_ARCH__={architecture}",
                        "-DF_CPU=20000000UL",
                        f"-I{mock}", "-Ilib/avr",
                        f"{mock}_test.c", "-o", str(executable),
                    ]
                    print(f"{device} {peripheral} mock", flush=True)
                    subprocess.run(command, cwd=ROOT, check=True)
                    subprocess.run([executable], check=True)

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
