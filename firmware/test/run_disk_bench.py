"""Compare block-mailbox and SIMH HDSK operations on disposable raw images."""

import argparse
from contextlib import contextmanager, nullcontext
import fcntl
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True

from rev6.checks import Smoke
from rev6.console import HALT, MONITOR, connect
from integration.fixtures import mtools
from rev6.media import inputs, require, save
from rev6.simh import CREATOR, DIRECTORY, HDSK, HDSK_CREATOR
from run_board import DEFAULT_STATE, ROOT, live, select_profile


PROGRAM = DIRECTORY + "/RAWBENCH.PRG"
READONLY = DIRECTORY + "/RO.IMG"
FLOPPY = DIRECTORY + "/FLOPPY.DSK"
SMALL = DIRECTORY + "/SMALL.IMG"
FILES = {Path(name).name for name in (PROGRAM, CREATOR, HDSK, READONLY, FLOPPY, SMALL)}
RAW_BYTES = 8 * 1024 * 1024
BLOCK_BYTES = 512
BENCH_BYTES = 65536


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", nargs="?", default="run", choices=("run", "rehearse"))
    parser.add_argument("--state", type=Path, default=os.getenv("Z80CTRL_BOARD_STATE", DEFAULT_STATE))
    parser.add_argument("--profile", default=os.getenv("Z80CTRL_BOARD_PROFILE"))
    parser.add_argument("--port", help="prepared board UART0 device")
    parser.add_argument("--card", type=Path, default=os.getenv("Z80CTRL_CARD", ROOT / "guest/build/sd-card"))
    parser.add_argument("--cpm2", type=Path, default=os.getenv("Z80CTRL_CPM2"), help="reference disk for rehearsal")
    parser.add_argument("--runner", type=Path, default=ROOT / "firmware/.pio/build/host/integration")
    parser.add_argument("--assembler", type=Path, default=ROOT / "firmware/.pio/build/host/z80asm/z80asm")
    geometry = parser.add_mutually_exclusive_group()
    geometry.add_argument("--sector-size", type=int, choices=(128,), default=128,
                          help="standard AltairZ80 HDSK geometry (default)")
    geometry.add_argument("--romwbw", action="store_true",
                          help="RomWBW HDSK geometry with 512-byte sectors")
    args = parser.parse_args()
    if args.romwbw:
        args.sector_size = 512
    if args.action == "rehearse" and not args.cpm2:
        parser.error("rehearse requires --cpm2")
    args.volume = None
    args.upload = False
    args.state = select_profile(args)
    return args


@contextmanager
def rehearsal(args):
    # Two 8 MiB fixtures need extra room beyond the standard 64 MiB card image.
    with tempfile.TemporaryDirectory(prefix="rawdisk-card-") as temp:
        base = Path(temp)
        profile = inputs(base / "card", args.card, args.cpm2, "REHEARSAL")
        image = base / "session.img"
        sectors = 262144
        with image.open("wb") as handle:
            handle.truncate(sectors * 512)
        mtools("mformat", image, "-T", str(sectors), "::")
        mtools("mcopy", image, "-s", *sorted((base / "card").iterdir()), "::/")
        yield profile, image


def assemble(assembler, binary):
    require(assembler.is_file(), "Build z80asm with 'pio run -e host -t z80asm' or supply --assembler")
    subprocess.run([str(assembler.resolve()), "-I", ".", "-o", str(binary.resolve()),
                    "rawdiskbench.asm"], cwd=ROOT / "guest", check=True)


def chmod_image(smoke, path, readonly):
    """Set or clear the FAT read-only bit through the native FAT mailbox."""
    # FCHMOD, then HALT. The monitor reset selects the default DMA mailbox.
    smoke.poke_bytes(0x2000, bytes.fromhex("3e40d30776"))
    smoke.poke_bytes(0x2120, path.encode("ascii") + b"\0")
    mailbox = bytes([0xff, int(readonly), 1, 0]) + (0x2120).to_bytes(2, "little") + bytes(6)
    smoke.poke_bytes(0xfef0, mailbox)
    smoke.c.monitor("run 2000")
    require(smoke.dump_bytes(0xfef0, 1) == b"\0", "Could not change the scratch image's read-only bit")


def raw_read(smoke, path, offset, length):
    smoke.c.monitor(f"loadbin 2000 {path} {offset:x} {length:x}")
    return smoke.dump_bytes(0x2000, length)


def stage(smoke, binary, romwbw):
    c = smoke.c
    for path, payload in ((CREATOR, HDSK_CREATOR), (PROGRAM, binary.read_bytes())):
        smoke.poke_bytes(0x2000, payload)
        c.quiet(f"savebin 2000 {0x2000 + len(payload) - 1:x} {path}")
    c.monitor(CREATOR, b"HDSK IMAGE PASS", timeout=180)
    c.quiet(f"ren {HDSK} {READONLY}")
    c.monitor(CREATOR, b"HDSK IMAGE PASS", timeout=180)
    c.monitor(f"copy /TESTS/CPMTEST.DSK {FLOPPY}", timeout=120)
    c.quiet("fill 2000 23ff 0", f"savebin 2000 23ff {SMALL}")
    original = raw_read(smoke, READONLY, 0, 512)
    chmod_image(smoke, READONLY, True)
    option = "" if romwbw else " simh"
    c.quiet(f"mount 1 {HDSK}{option}", f"mount 3 {FLOPPY}", f"mount 4 {SMALL}",
            f"mount 7 {READONLY}{option}")
    mounts = c.monitor("mount")
    geometry = b"" if romwbw else b" HDSK SIMH"
    require(b"B: HDSK.IMG (R/W)" + geometry in mounts.splitlines() and
            b"H: RO.IMG (R/O)" + geometry in mounts.splitlines(),
            f"Unexpected scratch mounts: {mounts!r}")
    return original


def cleanup(smoke):
    c = smoke.c
    if not c.cwd:
        c.send(HALT)
        c.expect(MONITOR)
    mounts = c.monitor("mount")
    for slot, filename in ((0, b"HD0.IMG"), (1, b"HDSK.IMG"),
                           (3, b"FLOPPY.DSK"), (4, b"SMALL.IMG"), (7, b"RO.IMG")):
        if f"{chr(ord('A') + slot)}: ".encode() + filename + b" " in mounts:
            c.quiet(f"unmount {slot}")
    c.monitor("mount", b"no disk images mounted")
    files = c.listing(DIRECTORY)
    require(files <= FILES, f"Unexpected scratch files: {files - FILES}")
    if Path(READONLY).name in files:
        chmod_image(smoke, READONLY, False)
    for name in sorted(files):
        c.quiet(f"del {DIRECTORY}/{name}")
    c.quiet(f"rmdir {DIRECTORY}", "break reset on", "cd /")
    require(Path(DIRECTORY).name + "/" not in c.listing("/"), "Scratch files remain")


def parse_results(output, report):
    checks = re.findall(rb"(?m)^PASS:\s*([^\n]+)", output)
    require(checks and b"RAW CHECKS PASS" in output and b"RAW BENCH PASS" in output and b"FAIL" not in output,
            f"Disk operation checks failed: {output[-2000:]!r}")
    report["operations"] = [name.decode().strip() for name in checks]
    rows = {}
    for name, count, elapsed in re.findall(
            rb"(?m)^BENCH\s+([\w-]+)\s+(\d+)\s*\nSIMH: Elapsed time in milliseconds = (\d+)\.", output):
        key = name.decode().lower()
        size, ms = int(count), int(elapsed)
        require(key not in rows and size == BENCH_BYTES and ms > 0,
                f"Invalid benchmark row: {key} {size} {ms}")
        rows[key] = {"bytes": size, "milliseconds": ms, "bytes_per_second": round(size * 1000 / ms)}
    expected = {f"{interface}-{order}-{direction}" for interface in ("dma", "hdsk")
                for order in ("seq", "random") for direction in ("read", "write")}
    require(set(rows) == expected, f"Missing benchmark rows: {expected - set(rows)}; extra: {set(rows) - expected}")
    report["benchmark"] = rows


def exercise(console, profile, folder, image, binary, report, romwbw):
    smoke = Smoke(console, profile, report, folder, image)
    smoke.monitor()
    survey = report["settings"]["survey"]
    require("I/O wait: 00-FF" in survey and "  FD    hdsk\n" in survey and "  FE    simh\n" in survey,
            "Install FEAT_SIMH=1 and FEAT_SIMH_HDSK=1 with all-I/O wait coverage")
    require(Path(DIRECTORY).name + "/" not in console.listing("/"), "Disk benchmark scratch directory in use")
    require(not any(re.fullmatch(r"HD[1-7]\.IMG", name) for name in console.listing("/ROMWBW")),
            "Extra automatically mounted images conflict with disk benchmark slots")
    console.quiet(f"mkdir {DIRECTORY}")
    try:
        before = stage(smoke, binary, romwbw)
        mode = 3 if romwbw else 0
        output = console.monitor(f"{PROGRAM} {mode}", timeout=240)
        (folder / "diskbench.txt").write_bytes(output)
        print(output.decode(errors="replace"), end="", flush=True)
        parse_results(output, report)
        console.quiet("unmount 7", "unmount 1")
        require(raw_read(smoke, READONLY, 0, 512) == before, "Read-only media changed")
        report["readonly_unchanged"] = True
        for offset, seed in ((0, 0x44), (BENCH_BYTES - BLOCK_BYTES, 0x44),
                             (RAW_BYTES - BLOCK_BYTES, 0x91)):
            expected = bytearray((i & 0xff) ^ seed ^ (0x80 + (i >> 8)) for i in range(BLOCK_BYTES))
            if offset == RAW_BYTES - BLOCK_BYTES:
                # The guest also replaces the first byte of the last HDSK record.
                expected[384] ^= 0xff
            else:
                expected[::128] = bytes([offset // BLOCK_BYTES]) * 4
            require(raw_read(smoke, HDSK, offset, BLOCK_BYTES) == expected,
                    f"Persistent image data mismatch at {offset:x}h")
        report["persistent_blocks"] = [0, BENCH_BYTES // BLOCK_BYTES - 1,
                                         RAW_BYTES // BLOCK_BYTES - 1]
    finally:
        cleanup(smoke)
        report["cleanup"] = "passed"


def main():
    args = arguments()
    args.state.mkdir(parents=True, exist_ok=True)
    with (args.state / "lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        name = time.strftime("rawdisk-%Y%m%d-%H%M%S") + f"-{time.time_ns() % 1000000000:09}"
        folder = args.state / "runs" / name
        folder.mkdir(parents=True)
        print(f"Recording {folder}", flush=True)
        report = {"status": "failed", "mode": args.action, "sector_size": args.sector_size,
                  "geometry": "romwbw" if args.romwbw else "altairz80",
                  "cleanup": "not run"}
        try:
            with tempfile.TemporaryDirectory(prefix="rawdisk-") as temp:
                binary = Path(temp) / "RAWBENCH.PRG"
                assemble(args.assembler, binary)
                session = rehearsal(args) if args.action == "rehearse" else nullcontext((live(args), None))
                with session as (profile, image):
                    with connect(args, profile, folder, image, 0) as console:
                        exercise(console, profile, folder, image, binary, report, args.romwbw)
            report["status"] = "passed"
        except Exception as exc:
            report["error"] = str(exc) or type(exc).__name__
            raise
        finally:
            save(folder / "report.json", report)


if __name__ == "__main__":
    main()
