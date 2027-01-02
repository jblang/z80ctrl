"""Boot the packaged AltairZ80 disks and exercise the supplied applications."""

from pathlib import Path
import sys

from .fixtures import mtools, require

# The disk builder and the package check use the same portable console.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from cpm3_image import CPM_A, GuestConsole, MONITOR


def run(workdir, runner, card):
    image = workdir / "simh.img"
    print("Running", image.stem, flush=True)
    mtools("mformat", image, "-C", "-T", "131072", "::")
    mtools("mmd", image, "::/simh")
    for removed in ("128sssd.imd", "appleiicpm.dsk", "hd.dsk"):
        require(not (card / "simh" / removed).exists(), image,
                f"removed legacy simh/{removed}", str(card))
    for name in ("cpm2.dsk", "app.dsk", "cpm3.dsk", "i.dsk", "j.dsk", "k.dsk", "l.dsk"):
        disk = card / "simh" / name
        require(disk.is_file() and disk.stat().st_size, image, f"packaged simh/{name}", str(card))
        if name in ("i.dsk", "j.dsk", "k.dsk", "l.dsk"):
            require(disk.stat().st_size == 8 * 1024 * 1024, image, f"8 MiB {name}", str(card))
            require(disk.read_bytes() == b"\xe5" * (8 * 1024 * 1024), image,
                    f"empty E5h-filled {name}", str(card))
        mtools("mcopy", image, disk, "::/simh/")
    mtools("mcopy", image, card / "simhboot.bin", "::/")

    payload = bytes(range(256))
    data = workdir / "PKGTEST.BIN"
    data.write_bytes(payload)
    mtools("mcopy", image, data, "::/")

    with image.with_suffix(".log").open("w", encoding="utf-8") as log:
        with GuestConsole(runner, image) as guest:
            usage = guest.command("boot")
            log.write(usage)
            require("usage: boot <file> [file ...]" in usage, image, "boot requires an image", usage)
            boot = guest.command("boot /simh/cpm2.dsk /simh/app.dsk", CPM_A)
            log.write(boot)
            require("CP/M Version 2.2" in boot, image, "CP/M 2.2 boot", boot)
            listing = guest.command("DIR J:", CPM_A)
            log.write(listing)
            require("No file" in listing, image, "empty CP/M drive J:", listing)
            log.write(guest.command("B:FAC", rb"Factorial of:"))
            result = guest.command("5", rb"Factorial of:")
            log.write(result)
            require("120" in result.split(), image, "5! = 120", result)
            guest.send(b"\x03")
            guest.expect(CPM_A)
            guest.send(b"\x1d")
            guest.expect(MONITOR)
            mounts = guest.command("mount")
            log.write(mounts)
            for entry in (
                "A: CPM2.DSK (R/W)",
                "B: APP.DSK (R/W)",
                "I: I.DSK (R/W) HDSK SIMH",
                "J: J.DSK (R/W) HDSK SIMH",
                "K: K.DSK (R/W) HDSK SIMH",
                "L: L.DSK (R/W) HDSK SIMH",
            ):
                require(entry in mounts, image, f"mounted {entry}", mounts)
            log.write(guest.command("unmount A:"))
            log.write(guest.command("unmount B:"))
            guest.send(b"quit\r")
            require(guest.proc.wait(timeout=15) == 0, image, "host runner exit", "")

        with GuestConsole(runner, image) as guest:
            guest.send(b"boot /simh/cpm3.dsk\r")
            boot = guest.expect(rb"Date format used").decode("latin1")
            log.write(boot)
            guest.expect(CPM_A)
            require("BIOS3 Banked (z80ctrl banking)" in boot and "57K TPA" in boot and
                    "6D00" in boot and "3F00" in boot, image,
                    "banked CP/M 3 boot with the z80ctrl memory layout", boot)
            listing = guest.command("DIR I:", CPM_A)
            log.write(listing)
            require("No File" in listing, image, "empty CP/M drive I:", listing)
            for command in ("DIR", "R PKGTEST.BIN", "PIP I:PKGTEST.BIN=A:PKGTEST.BIN[OV]",
                            "PIP A:BACK.BIN=I:PKGTEST.BIN[OV]", "W BACK.BIN B"):
                log.write(guest.command(command, CPM_A))
                log.flush()
            guest.finish()

        with GuestConsole(runner, image) as guest:
            log.write(guest.command("mount I: /simh/l.dsk"))
            boot = guest.command("boot /simh/cpm2.dsk", CPM_A)
            log.write(boot)
            guest.send(b"\x1d")
            guest.expect(MONITOR)
            mounts = guest.command("mount")
            log.write(mounts)
            for entry in (
                "I: L.DSK (R/W) HDSK SIMH",
                "J: J.DSK (R/W) HDSK SIMH",
                "K: K.DSK (R/W) HDSK SIMH",
            ):
                require(entry in mounts, image, f"manual override {entry}", mounts)
            require("L:" not in mounts, image, "L: unmounted when L.DSK is on I:", mounts)
            guest.send(b"quit\r")
            require(guest.proc.wait(timeout=15) == 0, image, "host runner exit", "")

    require(mtools("mtype", image, "::/BACK.BIN") == payload, image,
            "byte-exact CP/M 3 file copy", image.with_suffix(".log").read_text())
