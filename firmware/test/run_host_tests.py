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


def run_rev6_mock(clang, build_dir, name, sources, extra_flags=()):
    executable = Path(build_dir) / name
    mock = "test/memory_transfer_mock"
    # Link only the production functions reached by this test and its mocks.
    strip_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    command = [
        clang, "-std=gnu11", *SANITIZER_FLAGS,
        "-ffunction-sections", "-fdata-sections", strip_unused,
        "-DBOARD_REV=6", "-DBANK_PORT=0x78", "-DTMS_BASE=0xBE",
        *extra_flags,
        f"-I{mock}", "-Iinclude", "-Ilib/bus", "-Ilib/fatfs",
        "-Ilib/avr", "-Ilib/emulation", "-Ilib/iox", "-Ilib/peripherals", "-Ilib/util",
        "-include", f"{mock}/stdio_compat.h",
        *sources, "-o", str(executable),
    ]
    print(f"rev6 {name} mock", flush=True)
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

            run_rev6_mock(clang, build_dir, "memory-transfer", (
                "test/memory_transfer_mock_test.c", "lib/bus/memory.c",
                "lib/emulation/filedma.c", "lib/emulation/disk.c", "lib/util/ffwrap.c",
                "lib/util/strutil.c", "lib/util/xmodem.c", "src/memory.c", "src/file.c",
            ))
            run_rev6_mock(clang, build_dir, "cli", (
                "test/cli_mock_test.c", "src/cli.c", "src/cpm.c", "src/memory.c",
                "lib/emulation/bdos.c", "lib/emulation/fcb.c",
                "lib/emulation/filedma.c", "lib/util/strutil.c",
            ))
            io_sources = ("test/io_mock_test.c", "lib/bus/io.c", "lib/util/strutil.c")
            io_flags = ("-DMSX_KEY_BASE=0xA9", "-DSN76489_PORT=0xFF",
                        "-Werror=incompatible-function-pointer-types", "-Werror=return-type")
            run_rev6_mock(clang, build_dir, "io", io_sources, io_flags)
            run_rev6_mock(clang, build_dir, "io-rtc", io_sources, (*io_flags, "-DUSE_RTC"))
            run_rev6_mock(clang, build_dir, "disk", (
                "test/disk_mock_test.c", "lib/emulation/disk.c",
                "lib/util/ffwrap.c", "lib/util/strutil.c",
            ))
            run_rev6_mock(clang, build_dir, "xmodem", (
                "test/xmodem_mock_test.c", "lib/util/xmodem.c", "lib/util/ffwrap.c",
            ))
            run_rev6_mock(clang, build_dir, "bdos", (
                "test/bdos_mock_test.c", "lib/emulation/fcb.c",
                "lib/util/ffwrap.c", "lib/util/strutil.c",
            ), ("-Werror=return-type",))
            run_rev6_mock(clang, build_dir, "file-dma", (
                "test/filedma_mock_test.c",
            ), ("-Werror=return-type", "-Werror=undef"))
            run_rev6_mock(clang, build_dir, "ihex", (
                "test/ihex_mock_test.c", "lib/util/ihex.c", "lib/util/strutil.c",
            ), ("-Dfprintf_P=fprintf",))
            run_rev6_mock(clang, build_dir, "rtc-ds1302", (
                "test/rtc_ds1302_mock_test.c", "lib/peripherals/rtc_ds1302.c",
            ), ("-DDS1302_RTC",))
            run_rev6_mock(clang, build_dir, "rtc-ds1306", (
                "test/rtc_ds1306_mock_test.c", "lib/peripherals/rtc_ds1306.c",
            ), ("-DDS1306_RTC",))
            run_rev6_mock(clang, build_dir, "tms-multicolor", (
                "test/tms_multicolor_mock_test.c", "lib/peripherals/tms9918.c",
            ))
            run_rev6_mock(clang, build_dir, "disasm", (
                "test/disasm_mock_test.c", "lib/util/disasm.c",
            ), ("-Dsprintf_P=sprintf", "-Werror=return-type", "-Werror=unsequenced"))
            run_rev6_mock(clang, build_dir, "strutil", (
                "test/strutil_mock_test.c", "lib/util/strutil.c",
            ), ("-Werror=return-type",))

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
