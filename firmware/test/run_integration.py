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

from integration import disasm, guests, interactive, monitor, romwbw, sd_dist, simh, test_interactive
from integration.fixtures import missing_mtools


def run(args, workdir):
    missing = missing_mtools()
    if missing:
        raise RuntimeError("Missing tools: " + ", ".join(missing))

    def execute(image, *arguments, keys=None):
        print("Running", image.stem, flush=True)
        log = image.with_suffix(".log")
        trace = image.with_suffix(".trace")
        with log.open("wb") as stdout, trace.open("wb") as stderr:
            try:
                result = subprocess.run([args.runner, image, *arguments], input=keys,
                                        stdout=stdout, stderr=stderr, timeout=90)
                error = f"exited {result.returncode}" if result.returncode else None
            except subprocess.TimeoutExpired:
                error = "exceeded the 90-second host timeout"
        output = log.read_bytes().decode("latin1")
        if error:
            raise RuntimeError(f"{image.stem} {error}\n{output}\n{trace.read_text(errors='replace')}")
        return output

    if args.suite in ("all", "both", "monitor"):
        monitor.run(workdir, execute)
        test_interactive.run(workdir, execute)
    if args.suite in ("all", "both", "disasm") and args.z80asm:
        disasm.run(workdir, execute, args.z80asm)
    if args.suite in ("all", "both", "guests"):
        guests.run(workdir, execute, args.card)
        simh.run(workdir, args.runner, args.card)
        sd_dist.run(workdir, args.runner, args.card)
    if args.suite == "benchmark":
        guests.benchmark(workdir, execute, args.card)
    if args.suite in ("all", "romwbw"):
        romwbw.run(workdir, execute, args.card, args.seed, runner=args.runner)
    if os.name == "posix" and args.suite in ("all", "both", "monitor"):
        from integration import test_terminal
        card = None if args.suite == "monitor" else args.card
        test_terminal.run(workdir, args.runner, card, args.suite == "all")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", nargs="?", default="both",
                        choices=("monitor", "disasm", "guests", "both", "romwbw", "all", "benchmark"),
                        help="default: monitor and guests. all includes packaged RomWBW")
    parser.add_argument("--seed", type=int, default=0, help="RomWBW replay seed (default 0)")
    parser.add_argument("--card", type=Path, help="read staged artifacts from an existing SD-card directory")
    parser.add_argument("--interactive", action="store_true", help="run a live console instead of a suite")
    parser.add_argument("--image", type=Path, help="create or reopen a writable interactive image")
    parser.add_argument("--runner", type=Path, required=True, help="prebuilt C integration executable")
    parser.add_argument("--z80asm", type=Path, help="assemble and check the disassembler fixture")
    parser.add_argument("--keep", action="store_true", help="retain images, binaries, output and traces")
    args = parser.parse_args()
    if args.image and not args.interactive:
        parser.error("--image is only for interactive sessions")
    if args.suite == "disasm" and not args.z80asm:
        parser.error("supply --z80asm for the disassembler test")
    if (args.interactive or args.suite not in ("monitor", "disasm")) and not args.card:
        parser.error("supply --card with the staged files for this suite")

    workdir = Path(tempfile.mkdtemp(prefix="z80ctrl-integration-"))
    try:
        if args.interactive:
            return interactive.run(args.runner, args.card, args.image or workdir / "session.img")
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
