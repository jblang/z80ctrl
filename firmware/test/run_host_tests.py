"""Run the sanitized firmware mocks and AVR header checks."""

from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))
SANITIZER_FLAGS = (
    "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
)
FALLBACK_FLAGS = ("-O1", "-g")


def select_compiler(build_dir):
    clang = shutil.which("clang")
    compiler = clang or shutil.which("gcc")
    if compiler is None:
        return None, False, ()

    is_clang = clang is not None
    probe_src = Path(build_dir) / "_probe.c"
    probe_bin = Path(build_dir) / "_probe"
    probe_src.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    probe = subprocess.run(
        [compiler, *SANITIZER_FLAGS, str(probe_src), "-o", str(probe_bin)],
        capture_output=True,
        text=True,
    )
    if probe.returncode == 0:
        return compiler, is_clang, SANITIZER_FLAGS

    print(
        f"Warning: {Path(compiler).name} sanitizers unavailable; running host tests without ASan/UBSan",
        file=sys.stderr,
    )
    return compiler, is_clang, FALLBACK_FLAGS


def adapt_flags(flags, is_clang):
    if is_clang:
        return list(flags)
    flag_map = {
        "-Werror=incompatible-function-pointer-types": "-Werror=incompatible-pointer-types",
        "-Werror=unsequenced": "-Werror=sequence-point",
    }
    return [flag_map.get(flag, flag) for flag in flags]


def build_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags=()):
    executable = Path(build_dir) / name
    mock = "test/memory_transfer_mock"
    # Link only the production functions reached by this test and its mocks.
    strip_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    command = [
        compiler, "-std=gnu11", *compile_flags,
        "-ffunction-sections", "-fdata-sections", strip_unused,
        "-DBOARD_REV=6", "-DBANK_PORT=0x78", "-DTMS_BASE=0xBE",
        *adapt_flags(extra_flags, is_clang),
        f"-I{mock}", "-Iinclude", "-Ilib/bus", "-Ilib/fatfs",
        "-Ilib/avr", "-Ilib/emulation", "-Ilib/iox", "-Ilib/peripherals", "-Ilib/util",
        "-include", f"{mock}/stdio_compat.h",
        *sources, "-o", str(executable),
    ]
    print(f"rev6 {name} mock", flush=True)
    subprocess.run(command, cwd=ROOT, check=True)
    return executable


def run_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags=(), test_args=()):
    executable = build_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags)
    subprocess.run([executable, *test_args], check=True)


def make_fat16_image(path):
    """Make an empty 8 MiB FAT16 volume with two FAT copies."""
    sector_size, sectors, fat_sectors = 512, 16384, 32
    boot = bytearray(sector_size)
    boot[:11] = b"\xeb\x3c\x90MSDOS5.0"
    struct.pack_into("<HBHBHHBHHHII", boot, 11, sector_size, 2, 1, 2, 512,
                     sectors, 0xf8, fat_sectors, 63, 255, 0, 0)
    boot[36:39] = b"\x80\x00\x29"
    boot[43:62] = b"NO NAME    FAT16   "
    boot[510:512] = b"\x55\xaa"
    with path.open("xb") as image:
        image.truncate(sectors * sector_size)
        image.write(boot)
        for sector in (1, 1 + fat_sectors):
            image.seek(sector * sector_size)
            image.write(b"\xf8\xff\xff\xff")


def main():
    try:
        with TemporaryDirectory(prefix="z80ctrl-host-") as build_dir:
            compiler, is_clang, compile_flags = select_compiler(build_dir)
            if compiler is None:
                print("clang or gcc is required to run host tests", file=sys.stderr)
                return 1

            for device, architecture in DEVICES:
                for peripheral in ("uart", "spi", "timer"):
                    mock = f"test/avr_{peripheral}_mock"
                    executable = Path(build_dir) / f"{device}-{peripheral}"
                    command = [
                        compiler,
                        "-std=c11", *compile_flags,
                        f"-D__AVR_{device}__",
                        f"-D__AVR_ARCH__={architecture}",
                        "-DF_CPU=20000000UL",
                        f"-I{mock}", "-Ilib/avr",
                        f"{mock}_test.c", "-o", str(executable),
                    ]
                    print(f"{device} {peripheral} mock", flush=True)
                    subprocess.run(command, cwd=ROOT, check=True)
                    subprocess.run([executable], check=True)

            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "bus-reset", (
                "test/bus_reset_mock_test.c", "lib/bus/bus.c",
            ))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "memory-transfer", (
                "test/memory_transfer_mock_test.c", "lib/bus/memory.c", "lib/bus/memstream.c",
                "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
                "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/xmodem.c", "src/memory.c", "src/file.c",
            ))
            cli_sources = (
                "test/cli_mock_test.c", "src/cli.c", "src/cpm.c", "src/memory.c",
                "lib/bus/memstream.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "lib/emulation/cpmclock.c",
                "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli", cli_sources)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-bdos-only", cli_sources, ("-DFEAT_CPNET_FAT=0",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-reduced", cli_sources,
                          ("-DFEAT_DISASM=0", "-DFEAT_INTEL_HEX=0", "-DFEAT_XYMODEM=0",
                           "-DFEAT_HELP_DESCRIPTIONS=0", "-DFEAT_TMS9918=0",
                           "-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_INITIAL_USER=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-no-bdos", cli_sources, ("-DFEAT_BDOS_FAT=0",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-no-altair", cli_sources, ("-DFEAT_SIMH_FLOPPY=0",))
            native_flags = ("-DFEAT_ROMWBW=0", "-DFEAT_SIMH_FLOPPY=0", "-DFEAT_BDOS_FAT=0")
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-no-romwbw", cli_sources, ("-DFEAT_ROMWBW=0",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-native", cli_sources, native_flags)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cli-trace", cli_sources,
                          ("-DDEBUG_BDOS=1",))
            io_sources = ("test/io_mock_test.c", "lib/bus/io.c", "lib/bus/z80.c", "lib/util/strutil.c")
            io_flags = ("-DMSX_KEY_BASE=0xA9", "-DSN76489_PORT=0xFF",
                        "-Werror=incompatible-function-pointer-types", "-Werror=return-type")
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "io", io_sources, io_flags)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "io-no-bdos", io_sources, (*io_flags, "-DFEAT_BDOS_FAT=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "io-no-altair", io_sources, (*io_flags, "-DFEAT_SIMH_FLOPPY=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "io-no-video", io_sources, (*io_flags, "-DFEAT_TMS9918=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "io-rtc", io_sources, (*io_flags, "-DUSE_RTC"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "acia", (
                "test/acia_mock_test.c", "lib/emulation/acia.c", "lib/util/strutil.c",
            ), ("-Werror=return-type",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "channel", (
                "test/channel_mock_test.c", "lib/emulation/channel.c",
                "lib/emulation/acia.c", "lib/bus/io.c", "lib/util/strutil.c",
            ), ("-DMSX_KEY_BASE=0xA9", "-DSN76489_PORT=0xFF", "-Werror=return-type"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "floppy", (
                "test/floppy_mock_test.c", "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
                "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            ), test_args=(ROOT.parent / "guest/assets/SIMHBOOT.BIN",))
            dma_sources = (
                "test/dma_mock_test.c", "lib/emulation/dma.c",
                "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
                "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            dma_flags = ("-DF_CPU=20000000UL", "-Werror=return-type")
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma", dma_sources, dma_flags)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma-no-bdos", dma_sources, (*dma_flags, "-DFEAT_BDOS_FAT=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma-no-altair", dma_sources, (*dma_flags, "-DFEAT_SIMH_FLOPPY=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma-no-romwbw", dma_sources, (*dma_flags, "-DFEAT_ROMWBW=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma-native", dma_sources, (*dma_flags, *native_flags))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "dma-rtc", (
                "test/dma_mock_test.c", "lib/emulation/dma.c",
                "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
                "lib/peripherals/mmc.c", "lib/peripherals/rtc.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            ), ("-DF_CPU=20000000UL", "-DUSE_RTC", "-Werror=return-type"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "xmodem", (
                "test/xmodem_mock_test.c", "lib/util/xmodem.c", "lib/util/ffwrap.c",
            ))
            bdos_sources = (
                "test/bdos_mock_test.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "lib/emulation/cpmclock.c", "lib/emulation/fcb.c",
                "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "bdos", bdos_sources, ("-Werror=return-type",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "bdos-bdos-only", bdos_sources, ("-DFEAT_CPNET_FAT=0",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "bdos-reduced", bdos_sources,
                          ("-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_SUBMIT_SCAN=0",
                           "-DFEAT_BDOS_FAT_FILE_STAMP_WRITE=0", "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "bdos-trace", bdos_sources,
                          ("-DDEBUG_BDOS=1", "-Werror=return-type"))
            cpmfs_sources = (
                "test/cpmfs_mock_test.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "lib/emulation/fcb.c",
                "lib/emulation/diskimg.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpmfs", cpmfs_sources, ("-Werror=return-type",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpmfs-exact-mutations", cpmfs_sources,
                          ("-DFEAT_BDOS_FAT_WILDCARD_MUTATIONS=0",))
            clock_sources = (
                "test/cpmclock_mock_test.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
            )
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpmclock", clock_sources)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpmclock-rtc", clock_sources, ("-DUSE_RTC",))
            cpnet_common = (
                "lib/emulation/cpnet.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
                "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            cpnet_sources = ("test/cpnet_mock_test.c", "lib/bus/memstream.c", *cpnet_common)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpnet", cpnet_sources, ("-Werror=return-type",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpnet-rtc-trace", cpnet_sources,
                          ("-DUSE_RTC", "-DDEBUG_BDOS=1", "-Werror=return-type"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpnet-read-clock", cpnet_sources,
                          ("-DUSE_RTC", "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpnet-cpm22", cpnet_sources,
                          ("-DFEAT_CPNET_FAT_CPM3=0", "-Werror=return-type"))
            cpnet_image = Path(build_dir) / "cpnet.img"
            make_fat16_image(cpnet_image)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "cpnet-fat-image", (
                "test/cpnet_fat_image_test.c", "lib/fatfs/ff.c", "lib/bus/memstream.c",
                "lib/emulation/diskimg.c", *cpnet_common,
            ), ("-Werror=return-type",), test_args=(cpnet_image,))
            fat_sources = (
                "test/fat_mock_test.c", "lib/emulation/fat.c",
                "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            )
            fat_flags = ("-Werror=return-type",)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "fat", fat_sources, fat_flags)
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "fat-no-bdos", fat_sources, (*fat_flags, "-DFEAT_BDOS_FAT=0"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "fat-native",
                          (*fat_sources, "lib/emulation/diskimg.c"), (*fat_flags, *native_flags))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "ihex", (
                "test/ihex_mock_test.c", "lib/util/ihex.c", "lib/util/strutil.c",
            ), ("-Dfprintf_P=fprintf",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "rtc-ds1302", (
                "test/rtc_ds1302_mock_test.c", "lib/peripherals/rtc_ds1302.c", "lib/peripherals/rtc.c",
            ), ("-DDS1302_RTC",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "rtc-ds1306", (
                "test/rtc_ds1306_mock_test.c", "lib/peripherals/rtc_ds1306.c", "lib/peripherals/rtc.c", "src/hardware.c",
            ), ("-DDS1306_RTC", "-DUSE_RTC"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "tms-multicolor", (
                "test/tms_multicolor_mock_test.c", "lib/peripherals/tms9918.c",
                "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
            ), test_args=(ROOT.parent / "guest/assets/FONT.BIN",))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "disasm", (
                "test/disasm_mock_test.c", "lib/util/disasm.c",
            ), ("-Dsprintf_P=sprintf", "-Werror=return-type", "-Werror=unsequenced"))
            run_rev6_mock(compiler, is_clang, compile_flags, build_dir, "strutil", (
                "test/strutil_mock_test.c", "lib/util/strutil.c",
            ), ("-Werror=return-type",))

            if is_clang:
                for script in ("check_gpio_headers.py", "check_peripheral_headers.py"):
                    print(script, flush=True)
                    subprocess.run([sys.executable, f"test/avr/{script}"], cwd=ROOT, check=True)
            else:
                print("Skipping AVR clang header checks (clang not installed)", flush=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        return 1

    print("Host regression suite passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
