"""Boot the packaged AltairZ80 disks and exercise the supplied applications."""

from pathlib import Path
import sys

from .fixtures import mtools, require

# The disk builder and the package check use the same portable console.
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from cpm3_image import CPM_A, GuestConsole


def run(workdir, runner, card):
    image = workdir / "simh.img"
    print("Running", image.stem, flush=True)
    mtools("mformat", image, "-C", "-T", "65536", "::")
    mtools("mmd", image, "::/SIMH")
    for name in ("CPM2.DSK", "APP.DSK", "I.DSK", "128SSSD.IMD", "APPLEIICPM.DSK",
                 "CPM3.DSK", "HD.DSK"):
        disk = card / "SIMH" / name
        require(disk.is_file() and disk.stat().st_size, image, f"packaged SIMH/{name}", str(card))
        if name in ("HD.DSK", "I.DSK"):
            require(disk.stat().st_size == 8 * 1024 * 1024, image, f"8 MiB {name}", str(card))
        mtools("mcopy", image, disk, "::/SIMH/")
    mtools("mcopy", image, card / "SIMHBOOT.BIN", "::/")

    payload = bytes(range(256))
    data = workdir / "PKGTEST.BIN"
    data.write_bytes(payload)
    mtools("mcopy", image, data, "::/")

    with image.with_suffix(".log").open("w", encoding="utf-8") as log:
        with GuestConsole(runner, image) as guest:
            log.write(guest.command("mount B: /SIMH/APP.DSK"))
            log.write(guest.command("mount C: /SIMH/I.DSK simh"))
            boot = guest.command("boot /SIMH/CPM2.DSK", CPM_A)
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
            guest.finish()

        with GuestConsole(runner, image) as guest:
            log.write(guest.command("mount B: /SIMH/HD.DSK simh"))
            guest.send(b"boot /SIMH/CPM3.DSK\r")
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

    require(mtools("mtype", image, "::/BACK.BIN") == payload, image,
            "byte-exact CP/M 3 file copy", image.with_suffix(".log").read_text())
