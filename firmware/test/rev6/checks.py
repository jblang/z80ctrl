"""The stock Rev 6 smoke sequence. Host rehearsals never count as board runs."""

from datetime import datetime
import re
from pathlib import Path
import shutil
import tempfile
import time

from integration.fixtures import mtools
from integration.guests import ACIATEST, BDOSTEST, Z8CTEST
from .console import HALT, MENU, MONITOR, identify
from .media import SIZE, WORK, digest, require, test_data


OUTPUTS = ("RAM.BIN", "RAM.HEX", "NET0.BIN", "NET3.BIN")
WIRE = ("WIRE.TXT", "WIRE.BIN")
GREET = b"Hello from my program!"


def check_hex(contents, expected):
    """Verify the monitor's 16-bit data records independently of loadhex."""
    lines = contents.splitlines()
    require(lines and lines.pop() == b":00000001FF", "Missing Intel HEX EOF")
    data = bytearray()
    for line in lines:
        require(re.fullmatch(rb":[0-9a-fA-F]+", line), f"Bad HEX syntax: {line!r}")
        record = bytes.fromhex(line[1:].decode())
        require(len(record) >= 5 and record[0] == len(record) - 5 and record[3] == 0
                and sum(record) % 256 == 0, f"Bad HEX record: {line!r}")
        require(int.from_bytes(record[1:3], "big") == 0x2000 + len(data), "Unexpected HEX address")
        data.extend(record[4:-1])
    require(data == expected, "HEX data mismatch")


def date_value(response):
    match = re.search(rb"The time is (\w+):(\w+):(\w+) on (\w+)/(\w+)/(\w+)", response)
    require(match, f"Missing clock response: {response!r}")
    try:
        hour, minute, second, month, day, year = map(int, match.groups())
        return datetime(2000 + year, month, day, hour, minute, second)
    except ValueError:
        return None


def read_clock(console, report):
    value = date_value(console.monitor("date"))
    now = datetime.now()
    report["rtc"].append({"board": str(value), "local": str(now)})
    return value, now, time.monotonic()


def check_clock(console, report, rehearsal=False):
    """Verify local time and progression before the board can timestamp a file."""
    report["rtc"] = []
    for attempt in range(2):
        first, local, start = read_clock(console, report)
        if rehearsal:
            require(first, "Invalid host clock")
            return
        if first and abs((first - local).total_seconds()) <= 2:
            time.sleep(3.1)
            value, now, finish = read_clock(console, report)
            if (value and abs((value - now).total_seconds()) <= 2 and
                    abs((value - first).total_seconds() - (finish - start)) <= 1):
                return
        require(not attempt, "RTC did not advance correctly after setting it")
        now = datetime.now()
        weekday = now.isoweekday() % 7 + 1
        report["rtc_set"] = str(now)
        console.quiet(now.strftime(f"date %y %m %d {weekday} %H %M %S"))


def check_suite(reply, names, skip=()):
    results = re.findall(rb"^(PASS|SKIP|FAIL): ([a-z0-9_]+)", reply, re.M)
    expected = [(b"SKIP" if name in skip else b"PASS", name.encode()) for name in names]
    require(results == expected and b"0 failed" in reply, f"Unexpected guest results: {reply!r}")


class Smoke:
    steps = ("clock", "monitor", "files", "memory", "debugger", "guests", "simh", "romwbw", "transfer")

    def __init__(self, console, profile, report, folder, image):
        self.c = console
        self.profile = profile
        self.report = report
        self.folder = folder
        self.image = image
        self.work = "/" + WORK
        self.baseline = {"MARK.TXT", "DATA.BIN"}
        self.ready = False
        self.timings = []
        self.marker = profile["marker"].encode()

    def run(self):
        status = self.report["checks"]
        durations = self.report["check_seconds"] = {}
        try:
            for name in self.steps:
                print(f"Checking {name}", flush=True)
                status[name] = "failed"
                start = time.monotonic()
                try:
                    getattr(self, name)()
                finally:
                    durations[name] = round(time.monotonic() - start, 3)
                status[name] = "passed"
                if self.image and name == "clock":
                    status[name] = "simulated read only"
                if self.image and name == "transfer":
                    status[name] = "image readback only"
        finally:
            if self.ready and self.c.cwd:
                try:
                    self.cleanup()
                    status["cleanup"] = "passed"
                except Exception as exc:
                    status["cleanup"] = str(exc)
                    if "failed" not in status.values():
                        raise
            elif self.ready:
                status["cleanup"] = "incomplete: no confirmed monitor prompt"
        require(status["cleanup"] == "passed", "Incomplete cleanup")

    def clock(self):
        require(self.c.cwd == "/", "Start at the root monitor prompt")
        check_clock(self.c, self.report, rehearsal=bool(self.image))

    def monitor(self):
        c = self.c
        about = c.monitor("about", b"by J.B. Langston")
        self.report["firmware_banner"] = next(line.decode().strip() for line in about.splitlines()
                                              if b"by J.B. Langston" in line)
        self.report["settings"] = settings = {}
        for line, wanted in (("clkdiv", b"clkdiv=2"), ("assign", b"05-07 z80ctrl"),
                             ("attach", b"acia0 read uart0 write uart0"), ("base", b"00000"),
                             ("mount", b"no disk images mounted"), ("share", b"no directories shared"),
                             ("break", b"^] (1D)"), ("watch", b"watch status")):
            settings[line] = c.monitor(line, wanted).decode()
        require("acia1 read uart1 write uart1" in settings["attach"] and
                all(p in settings["assign"] for p in ("08-0A floppy", "10-11 acia0", "12-13 acia1")),
                "Expected stock ACIA and floppy assignments")
        for key in ("break", "watch"):
            enabled = re.findall(r"^\s*(\w+)\s+enabled$", settings[key], re.M)
            require(enabled == (["halt", "reset"] if key == "break" else [])
                    and settings[key].count("disabled") == (8 if key == "break" else 10),
                    "Start with stock debugger settings")
        require(c.listing(self.work) == self.baseline, "Unexpected files in " + self.work)
        require(not (c.listing() & {"_BDOSTST/", "_Z8CTST/"}), "Guest scratch directories in use")
        self.ready = True
        c.quiet("base 0", "break halt on", "break reset off")

    def files(self):
        c = self.c
        c.quiet("cd " + self.work, "mkdir TMP", "copy MARK.TXT TMP", "ren TMP/MARK.TXT TMP/COPY.TXT")
        require(c.listing("TMP") == {"COPY.TXT"}, "Incorrect renamed file")
        c.monitor("type TMP/COPY.TXT", self.marker)
        c.quiet("del TMP/COPY.TXT", "rmdir TMP")
        require(c.listing() == self.baseline, "Directory cleanup failed")

    def dump(self, address, expected, base=0):
        out = self.c.monitor(f"dump {address:x} {address+15:x}")
        fields = out.splitlines()[-1].split()
        require(int(fields[0], 16) == base + address
                and bytes(int(x, 16) for x in fields[1:1+len(expected)]) == expected,
                f"Incorrect memory dump: {out!r}")

    def memory(self):
        c = self.c
        self.data = test_data()
        c.monitor("loadbin 2000 DATA.BIN")
        self.dump(0x2000, self.data[:16])
        self.dump(0x60f0, self.data[-16:])
        c.quiet("savehex 2000 60ff RAM.HEX", "fill 2000 60ff 0")
        self.dump(0x2000, bytes(16))
        reply = c.monitor("loadhex RAM.HEX")
        require(b"loaded 16640 bytes total from 02000-060ff" in reply.lower(), repr(reply))
        self.dump(0x2000, self.data[:16])
        self.dump(0x60f0, self.data[-16:])
        c.quiet("savebin 2000 60ff RAM.BIN", "base 20000", "poke 2000 aa 55")
        self.dump(0x2000, b"\xaa\x55", 0x20000)
        require(c.monitor("/EXAMPLES/GREET.PRG").strip() == GREET, "Banked GREET failed")
        c.quiet("base 0")
        self.dump(0x2000, self.data[:16])

    def debugger(self):
        c = self.c
        c.monitor("loadbin 1000 /EXAMPLES/GREET.PRG 2")
        listing = c.monitor("disasm 1000 1005").splitlines()
        require(len(listing) == 2 and listing[0].startswith(b"01000 31 ")
                and listing[1].startswith(b"01003 21 "), repr(listing))
        c.quiet("break opfetch 1000", "watch opfetch 1000 1005")
        for line, pc, instruction in zip(("debug 1000", "step"), (1000, 1003), listing):
            reply = c.monitor(line, f"opfetch break at {pc}".encode())
            require(instruction in reply and GREET not in reply, repr(reply))
            if pc == 1000:
                c.quiet("break opfetch")
        c.quiet("break off", "watch off")
        require(c.monitor("run").strip() == GREET, "GREET resume failed")

    def guests(self):
        c = self.c
        c.quiet("cd /TESTS", "mount 4 BLKTEST.IMG")
        c.monitor("mount", b"E: BLKTEST.IMG")
        check_suite(c.monitor("z8ctest block 4"), Z8CTEST)
        c.quiet("unmount 4")
        check_suite(c.monitor("aciatest", b"[ACIA0 TX OK]"), ACIATEST, ("acia_loopback",))
        c.monitor("cpmtest", b"CP/M BDOS is ready.")
        c.quiet("mkdir /_BDOSTST")
        c.monitor("share B /_BDOSTST", b"mounted B:")
        check_suite(c.monitor("bdostest"), BDOSTEST)
        c.monitor("unshare B", b"unmounted B:")
        c.quiet("rmdir /_BDOSTST")

    def leave(self):
        self.c.send(HALT)
        self.c.expect(MONITOR)
        require(self.c.cwd == "/TESTS", "Unexpected return from guest")

    def simh(self):
        c = self.c
        require({"CPMTEST.DSK", "SECOND.DSK"} <= c.listing(), "Missing SIMH images")
        for reading in (False, True):
            c.quiet("mount B: SECOND.DSK")
            c.guest("boot CPMTEST.DSK", b"CP/M Version 2.2")
            if reading:
                reply, _ = c.guest("TYPE B:CHECK.TXT")
                require(reply.partition(b"\n")[2].strip() == source, "Second disk text mismatch")
                c.guest("DIR A:CHECK.TXT", b"No file")
                c.guest("ERA B:CHECK.TXT")
                c.guest("DIR B:CHECK.TXT", b"No file")
            else:
                c.guest("DIR B:CHECK.TXT", b"No file")
                reply, _ = c.guest("TYPE A:EX.SUB", b"EX8080")
                source = reply.partition(b"\n")[2].strip()
                c.guest("PIP B:CHECK.TXT=A:EX.SUB")
            self.leave()
            c.quiet("unmount B:", "unmount A:")

    def romwbw(self):
        c = self.c
        c.monitor("share C " + self.work, b"mounted C:")
        c.monitor("share", b"C: /TESTS/WORK (R/W)")
        for n, loader, message in [(0, "CPNETLDR", b"loading complete"), (3, "NDOS3", b"NDOS3 Started")]:
            menu, _ = c.guest("romwbw", b"RomWBW HBIOS", MENU)
            units = re.findall(rb"Disk\s+(\d+)\s+Z8CDSK0:", menu)
            require(len(units) == 1, f"Missing combo disk: {menu[-400:]!r}")
            time.sleep(0.2)
            c.guest(f"{units[0].decode()}.{n}", b"CP/M v3.0 [BANKED]" if n else b"CP/M-80 v2.2")
            c.guest("DIR PIP.COM", b"PIP ")
            self.no_local()
            c.guest(loader, message)
            c.guest("NETWORK K:=C:[0]")
            c.guest("TYPE K:MARK.TXT", self.marker)
            for command, direction in (("PIP A:LOCAL.BIN=K:DATA.BIN[O]", "K to A"),
                                       (f"PIP K:NET{n}.BIN=A:LOCAL.BIN[O]", "A to K")):
                _, elapsed = c.guest(command)
                self.timings.append({"slice": n, "direction": direction, "seconds": round(elapsed, 4),
                                     "bytes_per_second": round(SIZE / elapsed)})
            c.guest("ERA A:LOCAL.BIN")
            self.no_local()
            self.leave()
        c.quiet("unmount 0")
        c.monitor("unshare C", b"unmounted C:")

    def no_local(self):
        reply, _ = self.c.guest("DIR A:LOCAL.BIN")
        require(b"no file" in reply.lower(), f"Unexpected LOCAL.BIN: {reply!r}")

    def transfer(self):
        c = self.c
        c.quiet("cd " + self.work)
        require(c.listing() == self.baseline.union(OUTPUTS), "Unexpected files before transfer")
        received = self.folder / "received"
        received.mkdir()
        if self.image:
            # Snapshot only after all images and file handles are closed.
            with tempfile.TemporaryDirectory() as scratch:
                snapshot = Path(scratch) / "card.img"
                shutil.copyfile(self.image, snapshot)
                for name in OUTPUTS:
                    (received / name).write_bytes(mtools("mtype", snapshot, "::" + self.work + "/" + name))
        else:
            sent = self.folder / "sent"
            sent.mkdir()
            (sent / "WIRE.TXT").write_bytes(self.marker + b"\r\n")
            (sent / "WIRE.BIN").write_bytes(self.data)
            c.transfer(sent, WIRE, True)
            require(c.listing() == self.baseline.union(OUTPUTS, WIRE), "Incorrect upload names")
            c.transfer(received, WIRE + OUTPUTS, False)
            for name in WIRE:
                require((received / name).read_bytes() == (sent / name).read_bytes(), f"{name} mismatch")
        require({p.name for p in received.iterdir()} == set(OUTPUTS if self.image else WIRE + OUTPUTS),
                "Unexpected download filenames")
        self.report["received_sha256"] = {p.name: digest(p) for p in received.iterdir()}
        for name in ("RAM.BIN", "NET0.BIN", "NET3.BIN"):
            require((received / name).read_bytes() == self.data, f"{name} mismatch")
        check_hex((received / "RAM.HEX").read_bytes(), self.data)
        require(len(self.timings) == 4, "Missing copy timings")
        self.report["copies"] = self.timings
        for item in self.timings:
            print("Slice {slice} {direction}: {seconds} s ({bytes_per_second} B/s)".format(**item))

    def cleanup(self):
        c = self.c
        identify(c, self.profile["marker"])
        c.quiet("break off", "watch off", "break reset on", "base 0", "cd /")
        mounts = c.monitor("mount")
        for name, filename in (("A", "HD0.IMG"), ("A", "CPMTEST.DSK"), ("B", "SECOND.DSK"),
                               ("E", "BLKTEST.IMG")):
            if f"{name}: {filename} ".encode() in mounts:
                c.quiet("unmount " + name)
        shares = c.monitor("share")
        for name, path in (("B", "/_BDOSTST"), ("C", self.work)):
            if f"{name}: {path} ".encode() in shares:
                c.monitor("unshare " + name)
        if "_BDOSTST/" in c.listing():
            c.quiet("rmdir /_BDOSTST")
        c.quiet("cd " + self.work)
        current = c.listing()
        if "TMP/" in current:
            tmp = c.listing("TMP")
            require(tmp <= {"MARK.TXT", "COPY.TXT"}, "Unexpected contents of TMP")
            for name in tmp:
                require(c.monitor("type TMP/" + name).strip() == self.marker, "Unexpected " + name)
                c.quiet("del TMP/" + name)
            c.quiet("rmdir TMP")
        outputs = [name for name in WIRE + OUTPUTS if name in current]
        if outputs:
            c.quiet("del " + " ".join(outputs))
        require(c.listing() == self.baseline, "Scratch files remain")
        c.quiet("cd /")
        c.monitor("mount", b"no disk images mounted")
        c.monitor("share", b"no directories shared")
        require(not (c.listing() & {"_BDOSTST/", "_Z8CTST/"}), "Guest scratch directories remain")
