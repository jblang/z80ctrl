"""Build an 8000h-common CP/M 3 disk for the native z80ctrl bank mapper."""

import argparse
import os
from pathlib import Path
from queue import Empty, Queue
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread
import time
from zipfile import BadZipFile, ZipFile, is_zipfile


ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "firmware/test"))
from integration.fixtures import missing_mtools, mtools

MONITOR = rb"(?:^|(?<=[\r\n]))Z:\\>"
CPM_A = rb"(?:^|[\r\n])A>"
CPM_B = rb"(?:^|[\r\n])B>"
DISK_SIZE = 254 * 32 * 137
COMMAND_TIMEOUT = 120


def require(condition, detail):
    if not condition:
        raise RuntimeError(detail)


def extract_disk(source, name, destination):
    """Extract just the named disk, or copy a raw image into the work area."""
    if is_zipfile(source):
        with ZipFile(source) as archive:
            matches = [entry for entry in archive.infolist()
                       if Path(entry.filename).name.lower() == name.lower()]
            require(len(matches) == 1, f"{source}: expected one {name}")
            require(matches[0].file_size == DISK_SIZE,
                    f"{source}: unexpected disk size")
            with archive.open(matches[0]) as src, destination.open("wb") as dst:
                shutil.copyfileobj(src, dst)
    else:
        require(source.stat().st_size == DISK_SIZE,
                f"{source}: unexpected disk size")
        shutil.copyfile(source, destination)


class GuestConsole:
    """Bounded prompt waits on redirected subprocess output, including Windows."""

    def __init__(self, runner, image):
        self.proc = subprocess.Popen([str(runner), str(image), "interactive"],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, bufsize=0)
        self.pending = b""
        self.chunks = Queue()
        self.reader = Thread(target=self.read_output, daemon=True)
        self.reader.start()

    def read_output(self):
        try:
            while chunk := self.proc.stdout.read(4096):
                self.chunks.put(chunk)
        finally:
            self.chunks.put(None)

    def __enter__(self):
        try:
            self.expect(MONITOR)
        except BaseException:
            self.__exit__()
            raise
        return self

    def __exit__(self, *_args):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait(timeout=10)
        self.proc.stdin.close()
        self.reader.join(timeout=10)
        self.proc.stdout.close()

    def expect(self, pattern, timeout=COMMAND_TIMEOUT):
        deadline = time.monotonic() + timeout
        while True:
            match = re.search(pattern, self.pending)
            if match:
                response = self.pending[:match.start()]
                self.pending = self.pending[match.end():]
                return response
            try:
                wait = deadline - time.monotonic()
                if wait <= 0:
                    raise Empty
                chunk = self.chunks.get(timeout=wait)
            except Empty as exc:
                raise RuntimeError(f"Timed out waiting for {pattern!r}: "
                                   f"{self.pending[-1000:]!r}") from exc
            require(chunk is not None,
                    f"Host runner exited before {pattern!r}: {self.pending[-1000:]!r}")
            self.pending += chunk
            require(len(self.pending) < 1024 * 1024, "Unexpectedly large console output")

    def send(self, command):
        self.proc.stdin.write(command)
        self.proc.stdin.flush()

    def command(self, line, prompt=MONITOR):
        print(line, flush=True)
        self.send(line.encode("ascii") + b"\r")
        response = self.expect(prompt).decode("latin1")
        # GENCPM reports the expected Bank 0 trim before completing.
        checked = response
        if line.startswith("GENCPM "):
            checked = response.replace("ERROR:  Memory conflict - segment trimmed.", "")
        require(not re.search(r"(?im)^(?:error:|invalid |unknown |file not found)"
                              r"|disk error|can't open|could not|undefined external"
                              r"|bad sector|not found|does not exist|\?\s*\Z", checked),
                f"{line} failed: {response[-1200:]}")
        return response

    def boot_cpm2(self):
        self.command("mount B: CPM3.DSK")
        response = self.command("boot CPM2.DSK", CPM_A)
        require("CP/M Version 2.2" in response, f"Expected CP/M 2.2: {response}")
        self.command("B:", CPM_B)

    def finish(self, second_disk=True):
        self.send(b"\x1d")
        self.expect(MONITOR)
        self.command("unmount A:")
        if second_disk:
            self.command("unmount B:")
        self.send(b"quit\r")
        require(self.proc.wait(timeout=15) == 0, "Host runner failed to exit")


def change_config(work):
    """Retain all system generation settings except the common-memory size."""
    defs = (work / "DEFSB.LIB").read_bytes()
    defs, changed = re.subn(rb"(?im)^(expcom[ \t]+equ[ \t]+)0?c000h\b",
                            rb"\g<1>08000h", defs)
    require(changed == 1, "DEFSB.LIB does not specify the C000h common base")
    (work / "DEFS.LIB").write_bytes(defs)

    config = (work / "GENCPMB.DAT").read_bytes()
    config, changed = re.subn(rb"(?im)^(COMBAS[ \t]*=[ \t]*)C0\b", rb"\g<1>80", config)
    require(changed == 1, "GENCPMB.DAT does not specify the C000h common base")
    for bank in range(1, 16):
        pattern = rb"(?im)^(MEMSEG%02X[ \t]*=[ \t]*00,)C0(?=,)" % bank
        config, changed = re.subn(pattern, rb"\g<1>80", config)
        require(changed == 1, f"Unexpected GENCPMB.DAT memory segment {bank:02X}")
    (work / "GENCPM.DAT").write_bytes(config)


def change_bios(work):
    """Replace the reference BIOS's FEh banking calls with the native port."""
    bios = (work / "BIOS3.MAC").read_bytes()
    newline = b"\r\n" if b"\r\n" in bios else b"\n"
    changes = (
        (rb"(?m)^hasBankedMemory[^\r\n]*\r?\nsetBankSelect[^\r\n]*\r?\ngetCommon[^\r\n]*\r?\n",
         (b"; BEGIN z80ctrl: direct banking",
          b"bankport\tequ\t078h\t\t; two-window 512 KiB RAM mapper",
          b"; END z80ctrl: direct banking")),
        (rb"(?ms)^selmem:\tld\t\(cbank\),a[^\r\n]*\r?\nselme1:.*?"
         rb"(?=^    else\r?\nselmem:\tret)",
         (b"; BEGIN z80ctrl: direct banking",
          b"selmem:\tld\t(cbank),a\t; update current bank",
          b"selme1:\tpush\taf\t\t; preserve logical bank and flags",
          b"\tcp\t15",
          b"\tjp\tnc,selmebad\t; only banks 0-14 are available",
          b"\tor\ta",
          b"\tjp\tz,selme2\t\t; bank 0 uses physical page 0",
          b"\tinc\ta\t\t; banks 1-14 use physical pages 2-15",
          b"selme2:\tor\t10h\t\t; keep physical page 1 in common RAM",
          b"\tout\t(bankport),a",
          b"\tpop\taf",
          b"\tret",
          b"selmebad:\thalt",
          b"\tjp\tselmebad",
          b"; END z80ctrl: direct banking")),
        (rb"(?ms)^    if\tbanked\r?\ndbhex\tmacro.*?"
         rb"(?=^versio:)",
         (b"; BEGIN z80ctrl: direct banking",
          b"; Common RAM and the bank count are fixed by this configuration.",
          b"; END z80ctrl: direct banking")),
        (rb"(?m)^\tdb\t' Banked'\r?\n",
         (b"; BEGIN z80ctrl: identify native banking",
          b"\tdb\t' Banked (z80ctrl banking)'",
          b"; END z80ctrl: identify native banking")),
    )
    for pattern, lines in changes:
        bios, changed = re.subn(pattern, newline.join(lines) + newline, bios)
        require(changed == 1, "Unexpected reference BIOS3.MAC banking code")
    (work / "BIOS3.MAC").write_bytes(bios)


def check_layout(output):
    for module, address in (("BNKBIOS3", "6D00"), ("BNKBDOS3", "3F00")):
        require(re.search(rf"(?i){module}\s+SPR\s+{address}H?\b", output),
                f"Missing {module} at {address}h: {output[-1800:]}")


def build_disk(cpm2, cpm3, runner, work):
    for source, name in ((cpm2, "CPM2.DSK"), (cpm3, "CPM3.DSK")):
        extract_disk(source, name, work / name)
    image = work / "build.img"
    with image.open("wb") as handle:
        handle.truncate(64 * 1024 * 1024)
    mtools("mformat", image, "-F", "::")
    for source in (work / "CPM2.DSK", work / "CPM3.DSK",
                   ROOT / "guest/assets/SIMHBOOT.BIN"):
        mtools("mcopy", image, source, "::" + source.name)

    # Boot CP/M 2.2 to access the original banked disk without booting its
    # incompatible C000h-common system. A: supplies the file transfer tools.
    with GuestConsole(runner, image) as guest:
        guest.boot_cpm2()
        for name in ("DEFSB.LIB", "GENCPMB.DAT", "BIOS3.MAC"):
            response = guest.command("A:W " + name + " T", CPM_B)
            require("written" in response.lower(), f"Export failed: {response}")
        guest.finish()
    for name in ("DEFSB.LIB", "GENCPMB.DAT", "BIOS3.MAC"):
        mtools("mcopy", image, "::" + name, work / name)
        mtools("mdel", image, "::" + name)
    change_config(work)
    change_bios(work)
    for name in ("DEFS.LIB", "GENCPM.DAT"):
        mtools("mcopy", image, work / name, "::" + name)
    mtools("mcopy", image, work / "BIOS3.MAC", "::BIOSNEW.MAC")

    with GuestConsole(runner, image) as guest:
        guest.boot_cpm2()
        for name in ("DEFS.LIB", "GENCPM.DAT", "BIOSNEW.MAC"):
            response = guest.command("A:R " + name, CPM_B)
            require("read" in response.lower(), f"Import failed: {response}")
        guest.command("ERA BIOS3.MAC", CPM_B)
        guest.command("REN BIOS3.MAC=BIOSNEW.MAC", CPM_B)
        for command in ("M80 =SCB/M", "M80 =BIOS3/M"):
            response = guest.command(command, CPM_B)
            require("No Fatal error(s)" in response, f"Assembly failed: {response}")
        guest.command("LINK BNKBIOS3[OS]=BIOS3,SCB", CPM_B)
        response = guest.command("GENCPM AUTO DISPLAY", CPM_B)
        require("CP/M 3.0 SYSTEM GENERATION DONE" in response,
                f"System generation failed: {response[-1800:]}")
        check_layout(response)

        # Preserve the matching banked regeneration files and remove only
        # the temporary files produced by the commands above. The existing
        # loader remains valid and is deliberately preserved.
        for command in ("A:PIP B:DEFSB.LIB=B:DEFS.LIB[OV]",
                        "A:PIP B:GENCPMB.DAT=B:GENCPM.DAT[OV]",
                        "ERA DEFS.LIB", "ERA GENCPM.DAT", "ERA SCB.REL",
                        "ERA BIOS3.REL", "ERA BNKBIOS3.SYM"):
            guest.command(command, CPM_B)
        for name in ("DEFSB.LIB", "GENCPMB.DAT", "BIOS3.MAC"):
            response = guest.command("A:W " + name + " T", CPM_B)
            require("written" in response.lower(), f"Export failed: {response}")
        guest.finish()
    for name, source in (("DEFSB.LIB", "DEFS.LIB"), ("GENCPMB.DAT", "GENCPM.DAT"),
                         ("BIOS3.MAC", "BIOS3.MAC")):
        exported = work / ("CHECK-" + name)
        mtools("mcopy", image, "::" + name, exported)
        require(exported.read_bytes() == (work / source).read_bytes(),
                f"Verification failed for {name}")

    # Boot separately to verify the generated image and its banked layout.
    # PROFILE.SUB runs SETDEF automatically, so wait for that command too.
    with GuestConsole(runner, image) as guest:
        print("boot CPM3.DSK", flush=True)
        guest.send(b"boot CPM3.DSK\r")
        output = guest.expect(rb"Date format used").decode("latin1")
        guest.expect(CPM_A)
        require("BIOS3 Banked (z80ctrl banking)" in output and re.search(r"\b57K TPA\b", output),
                f"Unexpected CP/M 3 boot: {output[-1800:]}")
        check_layout(output)
        listing = guest.command("DIR", CPM_A)
        for name in (r"CPM3\s+SYS", r"DEFSB\s+LIB", r"GENCPMB\s+DAT"):
            require(re.search(name, listing), f"Missing {name}: {listing}")
        guest.finish(second_disk=False)

    generated = work / "GENERATED.DSK"
    mtools("mcopy", image, "::CPM3.DSK", generated)
    require(generated.stat().st_size == DISK_SIZE, "Generated disk size changed")
    return generated


def default_runner():
    build = ROOT / "firmware/.pio/build"
    return build / ("host-win/integration.exe" if os.name == "nt" else "host/integration")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpm2", type=Path, help="Original CP/M 2.2 disk or archive")
    parser.add_argument("cpm3", type=Path, help="Original CP/M 3 disk or archive")
    parser.add_argument("-o", "--output", required=True, type=Path,
                        help="Destination for verified generated disk")
    parser.add_argument("--runner", type=Path, default=default_runner(),
                        help="Native host integration executable")
    args = parser.parse_args()
    try:
        cpm2, cpm3, runner, output = (value.resolve() for value in
                                      (args.cpm2, args.cpm3, args.runner, args.output))
        require(output not in (cpm2, cpm3, runner) and
                not any(output.exists() and output.samefile(source)
                        for source in (cpm2, cpm3, runner)),
                "Output must not replace either input or the runner")
        require(runner.is_file(), f"Host runner missing: {runner}; build 'pio run -e host'")
        missing = missing_mtools()
        require(not missing, f"Missing mtools: {', '.join(missing)}")
        output.parent.mkdir(parents=True, exist_ok=True)
        # Use a temporary directory adjacent to the output so os.replace is
        # atomic. Neither input nor an existing output is changed on failure.
        with TemporaryDirectory(prefix=".cpm3-image-", dir=output.parent) as work:
            generated = build_disk(cpm2, cpm3, runner, Path(work))
            os.replace(generated, output)
        print(f"Verified 57K banked CP/M 3 disk: {output}")
    except (BadZipFile, OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        sys.exit(f"CP/M 3 image build failed: {exc}")


if __name__ == "__main__":
    main()
