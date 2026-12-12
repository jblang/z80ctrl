"""Exercise the production monitor and assembled guests on disposable FAT images."""

import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Keep the source checkout clean when importing the local runner modules.
sys.dont_write_bytecode = True

from integration import guests, monitor, romwbw
from run_host_tests import ROOT, build_rev6_mock, select_compiler

GUEST = ROOT.parent / "guest"
SOURCES = (
    "test/integration/main.c",
    "test/integration/board.c", "test/integration/uart.c",
    "src/term.c", "src/io.c", "src/z80.c", "src/hardware.c", "src/coleco.c",
    "src/cli.c", "src/cpm.c", "src/file.c", "src/memory.c",
    "lib/bus/io.c", "lib/bus/z80.c", "lib/bus/memory.c", "lib/bus/memstream.c",
    "lib/emulation/acia.c", "lib/emulation/bdos.c", "lib/emulation/channel.c",
    "lib/emulation/cpmclock.c", "lib/emulation/cpmfs.c", "lib/emulation/cpnet.c",
    "lib/emulation/diskimg.c", "lib/emulation/dma.c", "lib/emulation/fat.c",
    "lib/emulation/fcb.c", "lib/emulation/floppy.c", "lib/fatfs/ff.c",
    "lib/peripherals/rtc.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
)


def build(workdir):
    compiler, clang, flags = select_compiler(workdir)
    if not compiler:
        raise RuntimeError("Install Clang or GCC for the host runner")
    return build_rev6_mock(compiler, clang, flags, workdir, "integration", SOURCES, (
        "-Itest/avr_uart_mock", "-D__AVR_ATmega1284P__", "-DF_CPU=20000000UL",
        "-DFEAT_XYMODEM=0", "-DFEAT_INTEL_HEX=0", "-DFEAT_DISASM=0",
        "-DUSE_RTC", "-DFEAT_TMS9918=0", "-Werror=return-type",
    ))


def run(args, workdir):
    tools = ["mformat", "mmd", "mcopy", "mdir", "mtype"]
    if not args.card and args.suite in ("all", "both", "guests"):
        tools.extend(["make", args.assembler])
    missing = [tool for tool in tools if not shutil.which(tool)]
    if missing:
        raise RuntimeError("Missing tools: " + ", ".join(missing))
    runner = build(workdir)

    def execute(image, *arguments):
        print("Running", image.stem, flush=True)
        log = image.with_suffix(".log")
        trace = image.with_suffix(".trace")
        with log.open("wb") as stdout, trace.open("wb") as stderr:
            try:
                result = subprocess.run([runner, image, *arguments], stdout=stdout, stderr=stderr, timeout=90)
                error = f"exited {result.returncode}" if result.returncode else None
            except subprocess.TimeoutExpired:
                error = "exceeded the 90-second host timeout"
        output = log.read_bytes().decode("latin1")
        if error:
            raise RuntimeError(f"{image.stem} {error}\n{output}\n{trace.read_text(errors='replace')}")
        return output

    if args.suite in ("all", "both", "monitor"):
        monitor.run(workdir, execute)
    if args.suite in ("all", "both", "guests"):
        card = args.card or workdir / "sd-card"
        if not args.card:
            subprocess.run(["make", "-s", "-C", GUEST, "sd-card", f"ASSEMBLER={args.assembler}",
                            f"BUILD_DIR={workdir / 'guests'}", f"SD_CARD_DIR={card}"], check=True)
        guests.run(workdir, execute, card)
    if args.suite in ("all", "romwbw"):
        romwbw.run(workdir, execute, args.card or GUEST / "build/sd-card", args.seed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", nargs="?", default="both",
                        choices=("monitor", "guests", "both", "romwbw", "all"),
                        help="default: monitor and guests. all includes packaged RomWBW")
    parser.add_argument("--seed", type=int, default=0, help="RomWBW replay seed (default 0)")
    parser.add_argument("--card", type=Path, help="read staged artifacts from an existing SD-card directory")
    parser.add_argument("--assembler", choices=("z80asm", "sjasmplus"), default="z80asm")
    parser.add_argument("--keep", action="store_true", help="retain images, binaries, output and traces")
    args = parser.parse_args()
    workdir = Path(tempfile.mkdtemp(prefix="z80ctrl-integration-"))
    try:
        run(args, workdir)
    except (AssertionError, RuntimeError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        return 1
    finally:
        if args.keep:
            print(f"Retained {workdir}")
        else:
            shutil.rmtree(workdir)
    print("Integration checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
