"""Exercise the optional SIMH pseudo-device with the prepared CP/M disk."""

import re
import shutil
import tempfile
import time
from pathlib import Path

from integration.fixtures import mtools
from .console import CPM, HALT, MONITOR
from .media import SIZE, WORK, digest, require, test_data


DIRECTORY = "/SIMHTST"
HELLO = "/SHELLO.TXT"
DISK = DIRECTORY + "/CPMTEST.DSK"
RESERVED = {name + suffix for name in (Path(HELLO).name, Path(DIRECTORY).name)
            for suffix in ("", "/")}
# CP/M COM at 0100h: four 65536-iteration CPU loops, then RET.
LOOP_COM = bytes.fromhex("16040100000b78b120fb1520f5c9")
# CP/M COM at 0100h: relocate the tail to " SHELLO.TXT" with bit 7 set,
# attach/rewind/read to EOF, check status and repeated EOF, detach, reset
# FEh, attach using the default tail (SIMHTST/SHT127.TXT), verify 'X', and
# print SIMH PROBE PASS via BDOS function 9. A failed check prints FAIL.
PROBE_COM = bytes.fromhex(
    "3e22d3fe3eb9d3fe3e01d3feafd3fed3fecd6801cd77013e03d3fecd77010610db12fe03c28601db1310f5db12fe"
    "03c28601db13fe1ac28601db12fe02c28601db13b7c286013e05d3fe3e0ed3fecd6801db12fe03c28601db13fe58"
    "c286013e05d3fe11950118253e03d3123e04d3fedbfeb7c28601c9db12fe03c28601db13fe53c28601c93e05d3fe"
    "11a7010e09cd0500c3000053494d482050524f424520504153530d0a2453494d482050524f4245204641494c0d0a"
    "248b205348454c4c4f2e545854"
)

INPUTS = {
    HELLO: b"SIMH round trip\r\n",
    DIRECTORY + "/SHALL.BIN": bytes(range(256)),
    **{DIRECTORY + f"/SHT{n}.TXT": b"X" * n for n in (0, 127, 128, 129)},
    DIRECTORY + "/SRC/A.TXT": b"A" * 127,
    DIRECTORY + "/SRC/B.TXT": b"B" * 129,
    DIRECTORY + "/SRC/CPMTEST.DSK": b"guarded disk" * 10,
    DIRECTORY + "/SHLOOP.COM": LOOP_COM,
    DIRECTORY + "/SHPRB.COM": PROBE_COM,
    DIRECTORY + "/DATA.BIN": test_data(),
}
OUTPUTS = {
    DIRECTORY + "/OUT/" + Path(path).name: data for path, data in INPUTS.items()
    if Path(path).suffix in (".TXT", ".BIN") and data
} | {DIRECTORY + "/BIN/SHELLO.TXT": INPUTS[HELLO]} | {
    DIRECTORY + f"/BIN/SHT{n}.TXT": b"X" * n + b"\x1a" * (-n % 128)
    for n in (127, 128, 129)
}
REFUSED_OUTPUT = b"Z" * 1024


def available(survey):
    """Check whether FEh is enabled and reject an incompatible wait range."""
    if not re.search(r"(?m)^  FE    simh(?: |$)", survey):
        return False
    require("I/O wait: 00-FF" in survey and "  FE    simh\n" in survey
            and "  FE    extern" not in survey, "SIMH needs all I/O wait addresses and free port FEh")
    return True


class SimhWorkload:
    def __init__(self, smoke):
        self.smoke = smoke
        self.c = smoke.c
        self.image = smoke.image
        self.folder = smoke.folder / "simh"
        self.report = smoke.report["simh"] = {"received_sha256": {}, "cpu": {}}
        self.guest_ready = False
        self.mounted = False
        self.created = False

    def stage(self):
        c = self.c
        require(not (RESERVED & c.listing("/")),
                "SIMH scratch destinations in use")
        self.created = True
        c.quiet("mkdir " + DIRECTORY, "mkdir " + DIRECTORY + "/SRC",
                "mkdir " + DIRECTORY + "/OUT", "mkdir " + DIRECTORY + "/BIN")
        for path, data in (INPUTS | {DIRECTORY + "/OUT/SHELLO.TXT": REFUSED_OUTPUT}).items():
            if path == DIRECTORY + "/DATA.BIN":
                c.quiet("copy /" + WORK + "/DATA.BIN " + path)
            elif not data:
                c.quiet("attach 2 w " + path, "attach 2 w none")
            else:
                end = 0x2000 + len(data) - 1
                if len(set(data)) == 1:
                    c.monitor(f"fill 2000 {end:x} {data[0]:02x}")
                else:
                    self.smoke.poke_bytes(0x2000, data)
                c.quiet(f"savebin 2000 {end:x} {path}")
        # The prepared card already contains the system disk and clients.
        # Keep guest writes confined to a fresh copy even on repeated runs.
        command = "copy /TESTS/CPMTEST.DSK " + DISK
        require(not c.monitor(command, timeout=120).strip(), "Failed copying SIMH boot disk")

    def guest(self, command, expected=None, *, failure=False):
        self.guest_ready = False
        self.c.send(command, guest=True)
        out = self.c.expect(CPM, 90)
        elapsed = time.monotonic() - self.c.last_send
        self.guest_ready = True
        if expected is not None:
            require(expected in out, f"{command}: missing {expected!r} in {out[-300:]!r}")
        if not failure:
            require(not re.search(rb"(?im)error|could not|does not exist|BDOS err|not found|\?\s*$", out),
                    f"{command}: {out[-300:]!r}")
        return out, elapsed

    def boot(self):
        self.mounted = True
        self.guest("boot " + DISK, b"CP/M Version 2.2")

    def stop(self):
        if self.guest_ready:
            self.guest_ready = False
            self.c.send(HALT)
            self.c.expect(MONITOR)
        if self.mounted:
            self.c.quiet("unmount A:")
            self.mounted = False

    def readback(self, files, label):
        """Compare closed files independently, using ZMODEM or an image snapshot."""
        received = self.folder / label
        received.mkdir(parents=True)
        if self.image:
            with tempfile.TemporaryDirectory() as scratch:
                snapshot = Path(scratch) / "card.img"
                shutil.copyfile(self.image, snapshot)
                for path in files:
                    target = received / path.lstrip("/")
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(mtools("mtype", snapshot, "::" + path))
        else:
            for parent in sorted({str(Path(path).parent) for path in files}):
                dest = received / parent.lstrip("/")
                dest.mkdir(parents=True, exist_ok=True)
                names = [Path(path).name for path in files if str(Path(path).parent) == parent]
                self.c.quiet("cd " + parent)
                for offset in range(0, len(names), 5):
                    self.c.transfer(dest, names[offset:offset + 5], False)
            self.c.quiet("cd /TESTS")
        require({p.relative_to(received).as_posix() for p in received.rglob("*") if p.is_file()}
                == {path.lstrip("/") for path in files}, "Unexpected SIMH readback names")
        for path, expected in files.items():
            target = received / path.lstrip("/")
            require(target.read_bytes() == expected, f"{path}: SIMH readback mismatch")
            self.report["received_sha256"][label + path] = digest(target)

    def check_routes(self):
        c = self.c
        # A plain boot must allow both directions immediately. Use a different
        # destination so the long file remains available for the refusal test.
        c.monitor("attach", b"acia1 read none write none")
        self.boot()
        out, _ = self.guest("R SHELLO.TXT", b"written")
        self.report["read_version"] = next(line.decode() for line in out.splitlines() if b"READ V-" in line)
        out, _ = self.guest("W SIMHTST/BIN/SHELLO.TXT T", b"written")
        self.report["write_version"] = next(line.decode() for line in out.splitlines() if b"WRITE V-" in line)
        self.stop()
        c.monitor("attach", b"acia1 read none write none")
        c.quiet("attach 1 rw uart1")
        self.boot()
        self.guest("R SHELLO.TXT", b"ACIA1 connected to UART", failure=True)
        self.guest("W SIMHTST/OUT/R.COM B", b"ACIA1 connected to UART", failure=True)
        self.stop()
        c.monitor("attach", b"acia1 read uart1 write uart1")
        require(c.listing(DIRECTORY + "/OUT") == {"SHELLO.TXT"}, "Refused write created a file")
        c.quiet("attach 1 r none")
        self.boot()
        self.guest("R SHELLO.TXT", b"written")
        self.guest("W SIMHTST/OUT/SHELLO.TXT T", b"ACIA1 connected to UART", failure=True)
        self.stop()
        c.monitor("attach", b"acia1 read none write uart1")
        self.readback({DIRECTORY + "/OUT/SHELLO.TXT": REFUSED_OUTPUT}, "refused")
        c.quiet("attach 1 rw none")

    def check_transfers(self):
        self.boot()
        self.guest("R SHELLO.TXT", b"written")
        self.guest("W SIMHTST/OUT/SHELLO.TXT T", b"written")
        self.guest("R SIMHTST/SHALL.BIN", b"written")
        self.guest("W SIMHTST/OUT/SHALL.BIN B", b"written")
        self.guest("R SIMHTST/SHT0.TXT", b"0kB written")
        self.guest("W SIMHTST/OUT/SHT0.TXT T", b"File does not exist", failure=True)
        for n in (127, 128, 129):
            self.guest(f"R SIMHTST/SHT{n}.TXT", b"written")
            self.guest(f"W SIMHTST/OUT/SHT{n}.TXT T", b"written")
            self.guest(f"W SIMHTST/BIN/SHT{n}.TXT B", b"written")
        for command in ("R SIMHTST/SRC/*.TXT", "HDIR SIMHTST/SRC/*.TXT"):
            out, _ = self.guest(command, b"A.TXT")
            require(b"B.TXT" in out, f"{command}: missing second match")
        self.guest("W SIMHTST/OUT/A.TXT T", b"written")
        self.guest("W SIMHTST/OUT/B.TXT T", b"written")
        self.guest("HDIR SIMHTST/SRC/*.BIN", b"No file")
        self.guest("RSETSIMH")
        self.guest("R SIMHTST/SHMISS.TXT", b"File does not exist", failure=True)
        self.guest("R SHELLO.TXT", b"written")
        self.guest("R SIMHTST/SRC/CPMTEST.DSK", b"written")
        self.guest("W SIMHTST/CPMTEST.DSK B", b"access denied", failure=True)
        self.guest("R SIMHTST/SHPRB.COM", b"written")
        self.guest("SHPRB SIMHTST/SHT127.TXT", b"SIMH PROBE PASS")
        self.guest("R SIMHTST/SHLOOP.COM", b"written")
        for command in ("R SIMHTST/DATA.BIN", "W SIMHTST/OUT/DATA.BIN B"):
            _, elapsed = self.guest(command, b"16.25kB written")
            self.smoke.report["command_seconds"][command] = elapsed
            self.report[command] = {"seconds": round(elapsed, 4), "bytes_per_second": round(SIZE / elapsed)}
        self.guest_ready = False
        self.c.send(b"\x03")
        self.c.expect(CPM)
        self.guest_ready = True
        self.guest("R SHELLO.TXT", b"written")
        self.guest("W SIMHTST/OUT/SHELLO.TXT T", b"written")
        self.stop()
        self.c.monitor("attach", b"acia1 read none write none")
        require("SHT0.TXT" not in self.c.listing(DIRECTORY + "/OUT"), "Empty file unexpectedly exported")

    def check_cpu(self):
        self.c.monitor("clkdiv 4", b"clkdiv=4")
        self.boot()
        self.guest("W SIMHTST/OUT/SHELLO.TXT T", b"written")
        times = []
        for setting, khz in (("2", 2000), ("4", 4000), ("M", 10000)):
            self.guest("CPU " + setting, f"{khz} kHz".encode())
            _, elapsed = self.guest("SHLOOP")
            times.append(elapsed)
            self.report["cpu"][str(khz)] = round(elapsed, 4)
        self.guest("CPU Z", b"10000 kHz")
        if not self.image:
            require(times[0] > 1.5 * times[1] and times[1] > 1.5 * times[2],
                    f"Unexpected CPU loop times: {times}")
        self.stop()
        self.c.monitor("clkdiv", b"clkdiv=4")
        self.c.monitor("clkdiv 2", b"clkdiv=2")

    def cleanup(self):
        c = self.c
        self.stop()
        c.quiet("attach 1 rw none", "attach 2 w none")
        c.monitor("clkdiv 2", b"clkdiv=2")
        root = c.listing("/")
        if Path(DIRECTORY).name + "/" in root:
            for subdir in ("OUT", "BIN", "SRC", ""):
                path = DIRECTORY + ("/" + subdir if subdir else "")
                if subdir and subdir + "/" not in c.listing(DIRECTORY):
                    continue
                known = {Path(name).name for name in INPUTS.keys() | OUTPUTS.keys() | {DISK}
                         if str(Path(name).parent) == path}
                if subdir == "OUT":
                    known |= {"R.COM", "SHT0.TXT"}  # unexpected output of a failed test
                names = c.listing(path)
                require(names <= known, f"Unexpected SIMH scratch files in {path}: {names - known}")
                for name in sorted(names):
                    c.quiet("del " + path + "/" + name)
                c.quiet("rmdir " + path)
        if Path(HELLO).name in root:
            c.quiet("del " + HELLO)
        c.quiet("cd /TESTS")
        c.monitor("attach", b"acia1 read none write none")
        c.monitor("mount", b"no disk images mounted")
        require(not (RESERVED & c.listing("/")),
                "SIMH scratch files remain")
        self.created = False

    def run(self):
        try:
            self.stage()
            self.check_routes()
            self.check_transfers()
            self.check_cpu()
            self.readback(INPUTS | OUTPUTS, "roundtrip")
        finally:
            if self.created and (self.c.cwd or self.guest_ready):
                self.cleanup()
