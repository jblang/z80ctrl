"""Rev 6 smoke checks and diagnostic benchmarks."""

from contextlib import contextmanager
from datetime import datetime, timedelta
import re
from pathlib import Path
import shutil
import tempfile
import time

from integration.fixtures import mtools
from integration.guests import ACIATEST, BDOSTEST, BOARD_BENCH_ROWS, GUEST_BENCH_ROWS, Z8CTEST
from .console import CPM, HALT, MENU, MONITOR, identify
from .media import SIZE, WORK, digest, require, test_data
from .simh import SimhWorkload, available as simh_available

CPM_B = rb"(?:^|[\r\n])B[0-9]*>"


BINARY_OUTPUTS = ("COPY.BIN", "RAM.BIN", "NET0.BIN", "NET3.BIN",
                  "RPT0.BIN", "RPT3.BIN", "PIPCOPY.BIN", "ALTCOPY.BIN")
OUTPUTS = ("COPY.BIN", "RAM.BIN", "RAM.HEX", "NET0.BIN", "NET3.BIN",
           "RPT0.BIN", "RPT3.BIN", "PIPCOPY.BIN", "ALTCOPY.BIN")
STANDALONE_TOOLS = ("PIP.COM", "SEQREAD.COM", "ALTCOPY.COM")
STANDALONE_SCRATCH = ("PIPCOPY.BIN", "ALTCOPY.BIN", "SEQREAD.COM", "ALTCOPY.COM")
WIRE = ("WIRE.TXT", "WIRE.BIN")
GREET = b"Hello from my program!"
# CP/M .COM stubs assembled at 0100h using CALL 0005h; RET for safe exit.
SEQREAD_COM = bytes.fromhex(
    "115c000e0fcd05003c2830210000e5115c000e14cd0500e1b720032318f03d201ae5115c000e10cd"
    "0500e13c280d118200b7ed52200511440118031149010e09cd0500c94f4b0d0a244641494c0d0a24"
)
ALTCOPY_COM = bytes.fromhex(
    "216c00110002011000edb0af0614121310fc115c000e0fcd05003c28411100020e16cd05003c2836"
    "115c000e14cd0500b7200d1100020e15cd0500b728ea181e3d201b115c000e10cd05003c28101100"
    "020e10cd05003c28051167011803116c010e09cd0500c94f4b0d0a244641494c0d0a24"
)
FAT_STAT_STUB = bytes.fromhex("3e37d3053e20d3063e21d3063e40d3063e21d306db0632102176")
DEBUG_BENCH_ROWS = {"debug-step": 16, "debug-break": 128, "debug-watch": 16}
MICRO_BENCH_ROWS = dict.fromkeys((
    "empty", "wait", "busack", "busrq", "ioxint", "rd", "wr", "addrlo-read", "addrlo-write",
    "addrhi-read", "addrhi-write", "addr-read", "addr-write", "mreq", "iorq", "mreq-pair",
    "data-turn", "data-write", "wr-pair", "rd-pair", "data-read",
), 128) | {
    "write512": 16, "sync": 16, "write128": 64, "close-dirty": 1, "stat": 8, "open": 8,
    "close-clean": 8, "read128": 64, "read137": 32, "read512-0": 16, "read512-3": 16,
    "back-0": 3, "back-3": 3, "forward-0": 3, "forward-3": 3,
}
BDOS_BENCH_ROWS = dict.fromkeys(f"bdos-{name}" for name in ("open", "close", "search", "read", "write"))
FLOPPY_BENCH_ROWS = dict.fromkeys(f"floppy-{name}" for name in ("read", "write", "control"))
RECORD_BENCH_ROWS = {
    "dma-read": 130, "dma-write": 130, "rpt-dma-read": 130, "rpt-dma-write": 130,
} | dict.fromkeys(
    f"{direction}-{name}" for direction in ("ka", "ak", "rpt-ka", "rpt-ak")
    for name in ("read", "write", "back", "forward", "sync")
)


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


def check_debugger(settings):
    for key in ("break", "watch"):
        enabled = re.findall(r"^\s*(\w+)\s+enabled$", settings[key], re.M)
        require(enabled == (["halt", "reset"] if key == "break" else [])
                and settings[key].count("disabled") == (8 if key == "break" else 10),
                "Start with stock debugger settings")


def benchmark_rows(reply, expected, unit, *, positive=False, allow_zero=False):
    rows = {}
    for line in reply.strip().splitlines():
        match = re.fullmatch(rb"BENCH (cycles|ns) ([a-z0-9-]+) ([0-9]+) ([0-9]+)", line)
        require(match, f"Unexpected benchmark output: {line!r}")
        kind, name = (field.decode() for field in match.groups()[:2])
        count, total = map(int, match.groups()[2:])
        require(kind == unit and name not in rows and name in expected
                and expected[name] in (None, count)
                and (not positive or (count > 0 and total > 0) or (allow_zero and count == total == 0)),
                f"Unexpected benchmark row: {line!r}")
        rows[name] = {"unit": unit, "count": count, "total": total}
    require(rows.keys() == expected.keys(), f"Missing benchmark rows: {expected.keys() - rows.keys()}")
    return rows


def record_rows(reply, unit):
    rows = benchmark_rows(reply, RECORD_BENCH_ROWS, unit, positive=True, allow_zero=True)
    for direction in ("ka", "ak", "rpt-ka", "rpt-ak"):
        read, write, back, forward, sync = (rows[f"{direction}-{name}"]
                                           for name in ("read", "write", "back", "forward", "sync"))
        require(read["count"] > 0 and (direction not in ("ka", "rpt-ka") or write["count"] > 0)
                and sync["count"] == write["count"]
                and back["count"] + forward["count"] <= read["count"] + write["count"]
                and back["total"] + forward["total"] + sync["total"] <= read["total"] + write["total"],
                f"Inconsistent CP/NET benchmark rows for {direction}")
    return rows


def decode_fat_datetime(fdate, ftime):
    """Decode packed DOS/FAT date and time words, returning None if invalid."""
    year = 1980 + ((fdate >> 9) & 0x7f)
    month = (fdate >> 5) & 0x0f
    day = fdate & 0x1f
    hour = (ftime >> 11) & 0x1f
    minute = (ftime >> 5) & 0x3f
    second = (ftime & 0x1f) * 2
    try:
        return datetime(year, month, day, hour, minute, second)
    except ValueError:
        return None


class Benchmark:
    steps = ("preflight", "benchmark", "report")

    def __init__(self, console, report, image):
        self.c = console
        self.report = report
        self.unit = "ns" if image else "cycles"

    def preflight(self):
        c = self.c
        require(c.cwd == "/", "Start at the root monitor prompt")
        settings = self.report["settings"] = {}
        for command, wanted in (("base", b"current base address is 00000"),
                                ("clkdiv", b"(clkdiv=2)"),
                                ("mount", b"no disk images mounted"),
                                ("share", b"no directories shared"),
                                ("break", b"^] (1D)"), ("watch", b"watch status")):
            settings[command] = c.monitor(command, wanted).decode()
        check_debugger(settings)

    def run(self):
        checks = self.report["checks"]
        checks["preflight"] = "failed"
        self.preflight()
        checks["preflight"] = "passed"
        checks["benchmark"] = "failed"
        seconds = self.report["command_seconds"] = {}

        def monitor(command):
            start = time.monotonic()
            try:
                return self.c.monitor(command)
            finally:
                seconds[command] = time.monotonic() - start

        try:
            rows = benchmark_rows(monitor("bench"), BOARD_BENCH_ROWS, self.unit)
            for mode, expected in (("benchio", b"PASS: SELECTOR 4096"),
                                   ("bench", b"PASS: FGETFREE 4096")):
                reply = monitor("/TESTS/Z8CTEST.PRG " + mode)
                require(reply.strip() == expected, f"Unexpected Z8CTEST {mode} results: {reply!r}")
            checks["benchmark"] = "passed"
        finally:
            # The report command disarms measurement even if a guest fails.
            if self.c.cwd == "/":
                checks["report"] = "failed"
                try:
                    guest_rows = benchmark_rows(monitor("bench report"), GUEST_BENCH_ROWS, self.unit)
                    checks["report"] = "passed"
                except Exception as exc:
                    self.report["benchmark_report_error"] = str(exc)
                    if checks["benchmark"] == "passed":
                        raise
            else:
                checks["report"] = "incomplete: no confirmed root monitor prompt"
        require(checks["report"] == "passed", checks["report"])
        self.report["benchmark"] = rows | guest_rows


class Smoke:
    steps = ("clock", "monitor", "files", "memory", "debugger", "guests", "simh", "simh_pseudo",
             "romwbw", "standalone", "md0", "transfer")
    timed_steps = (*steps[:2], "micro", *steps[2:])

    def __init__(self, console, profile, report, folder, image, *, timed=False):
        self.c = console
        self.profile = profile
        self.report = report
        self.folder = folder
        self.image = image
        self.work = "/" + WORK
        self.baseline = {"MARK.TXT", "DATA.BIN"}
        self.ready = False
        self.simh_workload = None
        self.timings = []
        self.repeat_timings = []
        self.romwbw_timings = []
        self.md0_timings = []
        self.marker = profile["marker"].encode()
        self.timed = timed
        report.setdefault("command_seconds", {})
        if timed:
            self.steps = self.timed_steps
            self.unit = "ns" if image else "cycles"
            report["benchmark"] = {}

    def run(self):
        status = self.report["checks"]
        durations = self.report["check_seconds"] = {}
        try:
            for name in self.steps:
                print(f"Checking {name}", flush=True)
                status[name] = "failed"
                start = time.monotonic()
                try:
                    result = getattr(self, name)()
                finally:
                    durations[name] = round(time.monotonic() - start, 3)
                status[name] = "skipped: FEAT_SIMH_PSEUDO=0" if name == "simh_pseudo" and result is False else "passed"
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
        for line, wanted in (("clkdiv", b"clkdiv=2"), ("survey", b"  05-06 z80ctrl"),
                             ("about features", b"simh_hdsk"),
                             ("attach", b"acia0 read uart0 write uart0"), ("base", b"00000"),
                             ("mount", b"no disk images mounted"), ("share", b"no directories shared"),
                             ("break", b"^] (1D)"), ("watch", b"watch status")):
            settings[line] = c.monitor(line, wanted).decode()
        require("acia1 read none write none" in settings["attach"] and
                "banking\n" in settings["about features"] and
                "simh_hdsk\n" in settings["about features"] and
                any(b in settings["survey"] for b in (
                    "Board: z80ctrl REV6 (20 MHz)",
                    "Board: z80ctrl REV4 (20 MHz)",
                )) and
                all(p in settings["survey"] for p in (
                    "I/O wait: ",
                    "Memory: 512K RAM (banked)",
                    "  08-0A floppy", "  10-11 acia0", "  12-13 acia1 (unattached)",
                    "  14-15 acia2 (unattached)", "  16-17 acia3 (unattached)",
                    "  78    512k ram",
                )),
                "Expected stock survey output")
        check_debugger(settings)
        require(c.listing(self.work) == self.baseline, "Unexpected files in " + self.work)
        require(not (c.listing() & {"_BDOSTST/", "_Z8CTST/"}), "Guest scratch directories in use")
        self.ready = True
        c.quiet("base 0", "break halt on", "break reset off")

    def timed_monitor(self, command, *, quiet=False):
        start = time.monotonic()
        try:
            reply = self.c.monitor(command)
        finally:
            self.report["command_seconds"][command] = time.monotonic() - start
        if quiet:
            require(not reply.strip(), f"{command}: {reply!r}")
        return reply

    def micro(self):
        rows = benchmark_rows(self.timed_monitor("bench micro"), MICRO_BENCH_ROWS, self.unit, positive=True)
        require(self.c.listing(self.work) == self.baseline, "Scratch files remain after bench micro")
        self.report["benchmark"].update(rows)

    @contextmanager
    def measure(self, mode, parse, prefix=""):
        c = self.c
        try:
            c.quiet("bench " + mode)
            yield
        except BaseException:
            if c.cwd:
                try:
                    c.monitor("bench report")
                except Exception as exc:
                    self.report["benchmark_report_error"] = str(exc)
            raise
        require(c.cwd, "No confirmed monitor prompt for bench report")
        rows = parse(c.monitor("bench report"), self.unit)
        self.report["benchmark"].update({prefix + name: row for name, row in rows.items()})

    def files(self):
        c = self.c
        c.quiet("cd " + self.work, "mkdir TMP", "copy MARK.TXT TMP", "ren TMP/MARK.TXT TMP/COPY.TXT")
        require(c.listing("TMP") == {"COPY.TXT"}, "Incorrect renamed file")
        c.monitor("type TMP/COPY.TXT", self.marker)
        c.quiet("del TMP/COPY.TXT", "rmdir TMP")
        require(c.listing() == self.baseline, "Directory cleanup failed")
        self.timed_monitor("copy DATA.BIN COPY.BIN", quiet=True)
        require(c.listing() == self.baseline | {"COPY.BIN"}, "Monitor copy output missing")

    def dump(self, address, expected, base=0):
        out = self.c.monitor(f"dump {address:x} {address+15:x}")
        fields = out.splitlines()[-1].split()
        require(int(fields[0], 16) == base + address
                and bytes(int(x, 16) for x in fields[1:1+len(expected)]) == expected,
                f"Incorrect memory dump: {out!r}")

    def dump_bytes(self, address, length):
        out = self.c.monitor(f"dump {address:x} {address + length - 1:x}")
        data = bytearray()
        for line in out.splitlines():
            parts = line.split()
            if parts and re.fullmatch(rb"[0-9a-fA-F]{5}", parts[0]):
                for token in parts[1:]:
                    if not re.fullmatch(rb"[0-9a-fA-F]{2}", token):
                        break
                    data.append(int(token, 16))
        require(len(data) >= length, f"Short memory dump: {out!r}")
        return bytes(data[:length])

    def poke_bytes(self, address, payload):
        for offset in range(0, len(payload), 16):
            chunk = payload[offset:offset + 16]
            values = " ".join(f"{b:02x}" for b in chunk)
            self.c.quiet(f"poke {address + offset:x} {values}")

    def memory(self):
        c = self.c
        self.data = test_data()
        self.timed_monitor("loadbin 2000 DATA.BIN")
        self.dump(0x2000, self.data[:16])
        self.dump(0x60f0, self.data[-16:])
        self.timed_monitor("savehex 2000 60ff RAM.HEX", quiet=True)
        c.quiet("fill 2000 60ff 0")
        self.dump(0x2000, bytes(16))
        reply = self.timed_monitor("loadhex RAM.HEX")
        require(b"loaded 16640 bytes total from 02000-060ff" in reply.lower(), repr(reply))
        self.dump(0x2000, self.data[:16])
        self.dump(0x60f0, self.data[-16:])
        self.timed_monitor("savebin 2000 60ff RAM.BIN", quiet=True)
        c.quiet("base 20000", "poke 2000 aa 55")
        self.dump(0x2000, b"\xaa\x55", 0x20000)
        require(c.monitor("/EXAMPLES/GREET.PRG").strip() == GREET, "Banked GREET failed")
        self.dump(0x2000, b"\xaa\x55", 0x20000)
        c.quiet("base 0")
        self.dump(0x2000, self.data[:16])

    def debugger(self):
        c = self.c
        if self.timed:
            reply = self.timed_monitor("bench debug")
            lines = reply.strip().splitlines()
            for address, line in zip(range(0x1091, 0x10A1), lines[:16]):
                require(line.lower().split() == [f"{address:05x}".encode(), b"00", b".", b"nop"],
                        f"Unexpected debugger benchmark instruction: {line!r}")
            require(len(lines) >= 17 and lines[16].lower() == b"opfetch break at 10a0",
                    f"Unexpected debugger benchmark stop: {reply!r}")
            rows = benchmark_rows(b"\n".join(lines[17:]), DEBUG_BENCH_ROWS, self.unit, positive=True)
            self.report["benchmark"].update(rows)
        c.monitor("loadbin 1000 /EXAMPLES/GREET.PRG 6")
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
        self.debugger_modes()

    def debugger_modes(self):
        c = self.c

        def reset_state():
            c.quiet("break off", "watch off", "break halt on", "break reset on", "base 0")

        prefix_prog = bytes([
            0xdd, 0x21, 0x34, 0x12,
            0xdd, 0xcb, 0x05, 0x46,
            0xfd, 0xcb, 0x80, 0xbc,
            0x01, 0x02, 0x00,
            0x11, 0x00, 0x31,
            0x21, 0x00, 0x32,
            0xed, 0xb0,
            0xdd, 0xdd, 0x00,
            0x76,
        ])
        expected_steps = [
            (0x1004, b"bit 0, (ix+5)"),
            (0x1008, b"ld h, res 7, (iy-128)"),
            (0x100c, b"ld bc, 0002h"),
            (0x100f, b"ld de, 3100h"),
            (0x1012, b"ld hl, 3200h"),
            (0x1015, b"ldir"),
            (0x1015, b"ldir"),
            (0x1017, b"nop"),
        ]
        try:
            reset_state()
            self.poke_bytes(0x1000, prefix_prog)
            c.quiet("watch opfetch 1000 1020", "break opfetch 1000 1020")
            reply = c.monitor("debug 1000")
            require(b"01000 dd 21 34 12" in reply.lower() and b"opfetch break at 1000" in reply.lower(), repr(reply))
            for address, text in expected_steps:
                reply = c.monitor("step")
                lower = reply.lower()
                require(f"{address:05x}".encode() in lower and text in lower
                        and f"opfetch break at {address:04x}".encode() in lower, repr(reply))

            reset_state()
            c.quiet("break memrd 1001", "watch memrd 1001")
            reply = c.monitor("debug 1000")
            require(b"1001 21" in reply.lower() and b"memrd break at 1001" in reply.lower(), repr(reply))
            c.quiet("break off", "watch off", "break opfetch 1000 1020", "watch opfetch 1000 1020")
            reply = c.monitor("step")
            require(b"opfetch break at 1004" in reply.lower(), repr(reply))

            reset_state()
            c.monitor("fill 1000 1110 00")
            c.quiet("poke 1111 76", "break opfetch 10f8 1104", "watch opfetch 10f8 1104")
            reply = c.monitor("debug 1000")
            require(b"opfetch break at 10f8" in reply.lower(), repr(reply))
            reply = c.monitor("step 12")
            require(b"opfetch break at 1104" in reply.lower(), repr(reply))

            reset_state()
            self.poke_bytes(0x1000, bytes([0x3e, 0x5a, 0xd3, 0x00, 0xdb, 0x00, 0x76]))
            c.quiet("break iowr 0", "watch iowr 0")
            reply = c.monitor("debug 1000")
            require(b"5a00 5a" in reply.lower() and b"iowr break at 5a00" in reply.lower(), repr(reply))
            c.quiet("break off", "watch off", "break iord 0", "watch iord 0")
            reply = c.monitor("step")
            lower = reply.lower()
            require(b"5a00 " in lower and b"iorq  rd" in lower and b"iord break at 5a00" in lower, repr(reply))

            reset_state()
            c.monitor("fill 1000 10ff 00")
            c.quiet("poke 1100 76", "break halt on", "watch halt on")
            reply = c.monitor("debug 1000")
            require(b"breaking due to halt signal" in reply.lower(), repr(reply))
        finally:
            reset_state()

    def guests(self):
        c = self.c
        c.quiet("cd /TESTS", "mount 4 BLKTEST.IMG")
        c.monitor("mount", b"E: BLKTEST.IMG")
        check_suite(c.monitor("z8ctest block 4"), Z8CTEST)
        c.quiet("unmount 4")
        c.quiet("attach 1 rw uart1")
        check_suite(c.monitor("aciatest", b"[ACIA0 TX OK]"), ACIATEST, ("acia_loopback",))
        c.quiet("attach 1 rw none")
        c.monitor("cpmtest", b"CP/M BDOS is ready.")
        c.quiet("mkdir /_BDOSTST")
        c.monitor("share B /_BDOSTST", b"mounted B:")
        if self.timed:
            def parse(reply, unit):
                return benchmark_rows(reply, BDOS_BENCH_ROWS, unit, positive=True)

            with self.measure("bdos", parse):
                check_suite(self.timed_monitor("bdostest"), BDOSTEST)
        else:
            check_suite(self.timed_monitor("bdostest"), BDOSTEST)
        c.monitor("unshare B", b"unmounted B:")
        c.quiet("rmdir /_BDOSTST")

    def leave(self):
        self.c.send(HALT)
        self.c.expect(MONITOR)
        require(self.c.cwd == "/TESTS", "Unexpected return from guest")

    def simh(self):
        c = self.c
        require({"CPMTEST.DSK", "SECOND.DSK"} <= c.listing(), "Missing SIMH images")
        c.quiet("mount B: SECOND.DSK")
        if self.timed:
            def parse(reply, unit):
                return benchmark_rows(reply, FLOPPY_BENCH_ROWS, unit, positive=True)

            with self.measure("floppy", parse):
                source = self.simh_copy()
        else:
            source = self.simh_copy()
        c.quiet("unmount B:", "unmount A:", "mount B: SECOND.DSK")
        c.guest("boot CPMTEST.DSK", b"CP/M Version 2.2")
        reply, type_elapsed = c.guest("TYPE B:CHECK.TXT")
        self.report["command_seconds"]["TYPE B:CHECK.TXT"] = type_elapsed
        require(reply.partition(b"\n")[2].strip() == source, "Second disk text mismatch")
        c.guest("DIR A:CHECK.TXT", b"No file")
        c.guest("ERA B:CHECK.TXT")
        c.guest("DIR B:CHECK.TXT", b"No file")
        self.leave()
        c.quiet("unmount B:", "unmount A:")

    def simh_pseudo(self):
        if not simh_available(self.report["settings"]["survey"]):
            print("Skipping SIMH pseudo-device (FEAT_SIMH_PSEUDO=0)", flush=True)
            return False
        self.simh_workload = SimhWorkload(self)
        self.simh_workload.run()
        return True

    def simh_copy(self):
        c = self.c
        _, boot_elapsed = c.guest("boot CPMTEST.DSK", b"CP/M Version 2.2")
        self.report["command_seconds"]["boot CPMTEST.DSK"] = boot_elapsed
        c.guest("DIR B:CHECK.TXT", b"No file")
        reply, _ = c.guest("TYPE A:EX.SUB", b"EX8080")
        command = "PIP B:CHECK.TXT=A:EX.SUB"
        _, elapsed = c.guest(command)
        self.report["command_seconds"][command] = elapsed
        self.leave()
        return reply.partition(b"\n")[2].strip()

    def boot_romwbw(self, n):
        """Boot RomWBW slice n to its CP/M prompt and return elapsed setup timings."""
        c = self.c
        start = time.monotonic()
        menu, menu_elapsed = c.guest("romwbw", b"RomWBW HBIOS", MENU)
        units = re.findall(rb"Disk\s+(\d+)\s+(?:Z8CDSK0|HDSK0):", menu)
        require(len(units) == 1, f"Missing combo disk: {menu[-400:]!r}")
        time.sleep(0.2)
        c.guest(f"{units[0].decode()}.{n}", b"CP/M v3.0 [BANKED]" if n else b"CP/M-80 v2.2")
        return start, menu_elapsed, time.monotonic() - start

    def romwbw(self):
        c = self.c
        c.monitor("share C " + self.work, b"mounted C:")
        c.monitor("share", b"C: \\TESTS\\WORK (R/W)")
        for n, loader, message in [(0, "CPNETLDR", b"loading complete"), (3, "NDOS3", b"NDOS3 Started")]:
            if self.timed:
                with self.measure("records", record_rows, prefix=f"slice-{n}-"):
                    self.romwbw_slice(n, loader, message)
            else:
                self.romwbw_slice(n, loader, message)
        c.quiet("reset", "unmount 0")
        c.monitor("unshare C", b"unmounted C:")
        self.report["romwbw"] = self.romwbw_timings
        self.report["repeat_copies"] = self.repeat_timings

    def romwbw_slice(self, n, loader, message):
        c = self.c
        start, menu_elapsed, prompt_elapsed = self.boot_romwbw(n)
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
            self.report["command_seconds"][f"slice-{n} {command}"] = elapsed
        session_elapsed = time.monotonic() - start
        self.romwbw_timings.append({
            "slice": n,
            "menu_seconds": round(menu_elapsed, 4),
            "prompt_seconds": round(prompt_elapsed, 4),
            "session_seconds": round(session_elapsed, 4),
        })
        c.guest("ERA A:LOCAL.BIN")
        self.no_local()
        for command, direction, key in (
            ("PIP A:LOCAL.BIN=K:DATA.BIN[O]", "K to A", f"slice-{n} repeat PIP A:LOCAL.BIN=K:DATA.BIN[O]"),
            (f"PIP K:RPT{n}.BIN=A:LOCAL.BIN[O]", "A to K", f"slice-{n} PIP K:RPT{n}.BIN=A:LOCAL.BIN[O]"),
        ):
            _, elapsed = c.guest(command)
            self.repeat_timings.append({"slice": n, "direction": direction, "seconds": round(elapsed, 4),
                                        "bytes_per_second": round(SIZE / elapsed)})
            self.report["command_seconds"][key] = elapsed
        c.guest("ERA A:LOCAL.BIN")
        self.no_local()
        if n == 0:
            c.guest("PIP K:PIP.COM=A:PIP.COM[O]")
        self.leave()

    def stat_file_fat(self, name):
        c = self.c
        c.quiet("base 0")
        path_bytes = name.encode("ascii") + b"\0"
        self.poke_bytes(0x2120, path_bytes)
        self.poke_bytes(0x2000, FAT_STAT_STUB)
        c.monitor("run 2000")
        status_bytes = self.dump_bytes(0x2110, 1)
        require(status_bytes[0] == 0, f"FAT_CMD_STAT failed for {name}: status={status_bytes[0]}")
        stat = self.dump_bytes(0x2140, 22)
        fsize = int.from_bytes(stat[0:4], "little")
        fdate = int.from_bytes(stat[4:6], "little")
        ftime = int.from_bytes(stat[6:8], "little")
        return fsize, fdate, ftime

    def standalone(self):
        c = self.c
        c.quiet("cd " + self.work)
        present = c.listing()
        require("PIP.COM" in present, "PIP.COM missing from " + self.work)
        require(not (present & set(STANDALONE_SCRATCH)), "Standalone scratch files already exist")
        c.quiet("base 0")
        for name, payload in (("SEQREAD.COM", SEQREAD_COM), ("ALTCOPY.COM", ALTCOPY_COM)):
            self.poke_bytes(0x0100, payload)
            c.quiet(f"savebin 100 {0x0100 + len(payload) - 1:x} {name}")

        def parse_bdos(reply, unit):
            return benchmark_rows(reply, BDOS_BENCH_ROWS, unit, positive=True, allow_zero=True)

        def run_bdos(command, prefix):
            if self.timed:
                with self.measure("bdos", parse_bdos, prefix=prefix):
                    return self.timed_monitor(command)
            return self.timed_monitor(command)

        reply = run_bdos("seqread.com DATA.BIN", "seqread-")
        require(b"OK" in reply and b"FAIL" not in reply, f"SEQREAD failed: {reply!r}")

        rtc_before = date_value(c.monitor("date"))
        require(rtc_before, "Invalid RTC timestamp before standalone PIP")
        pc_before = datetime.now()
        run_bdos("pip.com PIPCOPY.BIN=DATA.BIN[O]", "pip-")
        pc_after = datetime.now()
        rtc_after = date_value(c.monitor("date"))
        require(rtc_after, "Invalid RTC timestamp after standalone PIP")

        fsize, fdate, ftime = self.stat_file_fat("PIPCOPY.BIN")
        fat_dt = decode_fat_datetime(fdate, ftime)
        require(fsize == SIZE, f"PIPCOPY.BIN size mismatch: {fsize}")
        require(fat_dt is not None, f"Invalid FAT timestamp words: date={fdate} time={ftime}")
        self.report["standalone_stat"] = {
            "fsize": fsize,
            "fdate": fdate,
            "ftime": ftime,
            "fat_modified": str(fat_dt),
            "rtc_before": str(rtc_before),
            "rtc_after": str(rtc_after),
            "pc_before": str(pc_before),
            "pc_after": str(pc_after),
        }
        if not self.image:
            slack = timedelta(seconds=4)
            require(rtc_before - slack <= fat_dt <= rtc_after + slack,
                    f"FAT timestamp {fat_dt} outside RTC window [{rtc_before}, {rtc_after}]")
            require(pc_before - slack <= fat_dt <= pc_after + slack,
                    f"FAT timestamp {fat_dt} outside PC window [{pc_before}, {pc_after}]")

        reply = run_bdos("altcopy.com DATA.BIN ALTCOPY.BIN", "altcopy-")
        require(b"OK" in reply and b"FAIL" not in reply, f"ALTCOPY failed: {reply!r}")
        c.quiet("cd /TESTS")

    def md0(self):
        """Time SD-free 464-record PIP copies inside RomWBW RAM disk MD0: (B: -> B:)."""
        for n in (0, 3):
            self.md0_slice(n)
        self.c.quiet("reset", "unmount 0")
        self.report["md0"] = self.md0_timings
        for item in self.md0_timings:
            print("MD0 slice {slice} {direction}: {seconds} s".format(**item))

    def md0_slice(self, n):
        c = self.c
        self.boot_romwbw(n)
        c.send("B:CLRDIR B:", guest=True)
        c.expect(rb"CAPITAL Y to proceed", 15)
        c.send(b"Y")
        reply = c.expect(CPM, 15)
        require(b"Directory cleared" in reply, f"CLRDIR failed: {reply!r}")
        c.guest("PIP B:PIP.COM=A:PIP.COM[O]")
        c.guest("B:", prompt=CPM_B)
        c.guest("PIP D1.BIN=PIP.COM[O],PIP.COM[O],PIP.COM[O],PIP.COM[O]", prompt=CPM_B)
        c.guest("PIP SRC.BIN=D1.BIN[O],D1.BIN[O]", prompt=CPM_B)
        c.guest("ERA D1.BIN", prompt=CPM_B)
        command = "PIP COPY.BIN=SRC.BIN[O]"
        _, elapsed = c.guest(command, prompt=CPM_B)
        c.guest("DIR COPY.BIN", b"COPY", prompt=CPM_B)
        c.guest("ERA COPY.BIN", prompt=CPM_B)
        c.guest("ERA SRC.BIN", prompt=CPM_B)
        self.leave()
        self.md0_timings.append({"slice": n, "direction": "B to B", "seconds": round(elapsed, 4)})
        self.report["command_seconds"][f"md0 slice-{n} {command}"] = elapsed

    def no_local(self):
        reply, _ = self.c.guest("DIR A:LOCAL.BIN")
        require(b"no file" in reply.lower(), f"Unexpected LOCAL.BIN: {reply!r}")

    def transfer(self):
        c = self.c
        c.quiet("cd " + self.work)
        expected_work = self.baseline.union(OUTPUTS, STANDALONE_TOOLS)
        require(c.listing() == expected_work, "Unexpected files before transfer")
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
            require(c.listing() == expected_work.union(WIRE), "Incorrect upload names")
            c.transfer(received, WIRE + OUTPUTS[:5], False)
            c.transfer(received, OUTPUTS[5:], False)
            for name in WIRE:
                require((received / name).read_bytes() == (sent / name).read_bytes(), f"{name} mismatch")
        require({p.name for p in received.iterdir()} == set(OUTPUTS if self.image else WIRE + OUTPUTS),
                "Unexpected download filenames")
        self.report["received_sha256"] = {p.name: digest(p) for p in received.iterdir()}
        for name in BINARY_OUTPUTS:
            require((received / name).read_bytes() == self.data, f"{name} mismatch")
        check_hex((received / "RAM.HEX").read_bytes(), self.data)
        require(len(self.timings) == 4, "Missing copy timings")
        self.report["copies"] = self.timings
        for item in self.timings:
            print("Slice {slice} {direction}: {seconds} s ({bytes_per_second} B/s)".format(**item))
        for item in self.repeat_timings:
            print("Repeat slice {slice} {direction}: {seconds} s ({bytes_per_second} B/s)".format(**item))

    def cleanup(self):
        c = self.c
        identify(c, self.profile["marker"])
        if self.simh_workload and self.simh_workload.created:
            self.simh_workload.cleanup()
        c.quiet("reset", "attach 1 rw none", "break off", "watch off", "break reset on", "base 0", "cd /")
        mounts = c.monitor("mount")
        for name, filename in (("A", "HD0.IMG"), ("A", "CPMTEST.DSK"), ("B", "SECOND.DSK"),
                               ("E", "BLKTEST.IMG")):
            if f"{name}: {filename} ".encode() in mounts:
                c.quiet("unmount " + name)
        shares = c.monitor("share")
        for name, path in (("B", "\\_BDOSTST"), ("C", self.work.replace("/", "\\"))):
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
        outputs = [name for name in WIRE + OUTPUTS + STANDALONE_TOOLS if name in current]
        for i in range(0, len(outputs), 4):
            c.quiet("del " + " ".join(outputs[i:i + 4]))
        require(c.listing() == self.baseline, "Scratch files remain")
        c.quiet("cd /")
        c.monitor("mount", b"no disk images mounted")
        c.monitor("share", b"no directories shared")
        require(not (c.listing() & {"_BDOSTST/", "_Z8CTST/"}), "Guest scratch directories remain")
