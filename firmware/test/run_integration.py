"""Exercise the production monitor and assembled guests on disposable FAT images."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

# Keep the source checkout clean when importing the local runner modules.
sys.dont_write_bytecode = True

from host_cases import SOURCES
from integration import guests, monitor, romwbw
from integration.fixtures import missing_mtools
from run_host_tests import ROOT, build_rev6_mock, select_compiler

GUEST = ROOT.parent / "guest"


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
    missing = missing_mtools()
    if not args.card and args.suite in ("all", "both", "guests"):
        missing.extend(tool for tool in ("make", args.assembler) if not shutil.which(tool))
    if missing:
        raise RuntimeError("Missing tools: " + ", ".join(missing))
    runner = args.runner or build(workdir)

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
    parser.add_argument("--assembler", choices=("z80asm", "sjasmplus"), default="z80asm",
                        help="fresh guest build (default z80asm through PlatformIO)")
    parser.add_argument("--runner", type=Path, help="use a prebuilt integration executable")
    parser.add_argument("--keep", action="store_true", help="retain images, binaries, output and traces")
    args = parser.parse_args()
    if args.assembler == "z80asm" and not args.card and args.suite in ("all", "both", "guests"):
        if args.runner:
            parser.error("pass --card with --runner for prebuilt guests")
        windows = sys.platform == "win32"
        pio = shutil.which("pio") or Path.home() / ".platformio/penv" / ("Scripts/pio.exe" if windows else "bin/pio")
        if not Path(pio).is_file():
            parser.error("install PlatformIO, supply --card, or select --assembler sjasmplus")
        settings = dict(os.environ, Z80CTRL_SUITE=args.suite, Z80CTRL_SEED=str(args.seed),
                        Z80CTRL_KEEP=str(int(args.keep)))
        settings.pop("Z80CTRL_CARD", None)
        return subprocess.run([pio, "run", "-e", "host-win" if windows else "host", "-t", "integration"],
                              cwd=ROOT.parent, env=settings).returncode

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
