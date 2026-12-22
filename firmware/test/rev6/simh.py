"""Exercise the SIMH pseudo-device with the prepared CP/M disk."""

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

# COM probe: stopwatch latch, nested elapsed timers and interface reset.
# Check the ZSDOS month, CP/M day count and both BCD seconds before and
# after reset. Only host integration tests set the RTC to test dates.
CLOCK_COM = bytes.fromhex(
    "3e3132f1013e00d3fe3e19d3fecda601cdaf017cb5ca950122f2013e1ad3fedbfe32f4010604c5cda601c110f9dbfe32"
    "f5012af401ed5bf201b7ed527cb7c295017dfe40d29501cdaf01ed5bf401b7ed527cb7ca95013e01d3fecda6013e01d3"
    "fecda6013e0fd3fe3e02d3fe3e0fd3fe060a3e01d3fe10fa3e3232f101cdba013e3332f1013e0ed3fe3e02d3fecdba01"
    "11f60118093af1013218021108020e09cd0500c300000100000b78b120fbc93e1ad3fedbfe6fdbfe67c93e07d3fedbfe"
    "dbfeb7ca9501dbfecdd8013e09d3fedbfe47dbfeb0ca9501dbfedbfedbfefe60d29501e60ffe0ad29501dbfeb7c29501"
    "c9000000000053494d4820434c4f434b20504153530d0a2453494d4820434c4f434b204641494c203f0d0a24"
)
# Native probe at C100h: write and verify all 15 private banks using
# port 78h, preserving common RAM at 8000h and restoring bank zero.
BANK_PROBE = bytes.fromhex(
    "f33100ff3e5a32008032ffbf0600cd63c1cd6dc178c6313234122f32ff7f0478fe0f20ea060f05cd63c1cd6dc178c6314f3a"
    "3412b92012792f4f3aff7fb9200978b720e2217cc118032192c10600cd63c17eb7280d47db10cb4f28fa78d3112318ef7678"
    "b728013cf610d378c93a0080fe5a20d53affbffe5a20cec94e41544956452031352042414e4b20504153530d0a004e415449"
    "56452031352042414e4b204641494c0d0a00"
)
# Native probe at 2000h: IM1 and IM2 software and periodic IRQs.
# The two sparse IM2 table entries are installed separately below.
IRQ_PROBE = bytes.fromhex(
    "f331d021ed57328a21213800118b21010300edb03ec3323800214421223900ed563e16d3feaf3288213e313287213e21"
    "d3fe3e05d3fe3e44d3fe3a8821b7c2e420fb2188211601cd2021c2e420f33e32328721cd0a21af3288213e15d3fefb21"
    "88211602cd2021c2e420f33e16d3feaf328821fbcd3621c2e420f33e333287213e24ed47ed5eaf3289213e21d3fe3e1f"
    "d3fe3e42d3fe3e21d3fe3e01d3fe3e40d3fe3a8921b7c2e420fb2189211602cd2021c2e420f33e34328721af3288213e"
    "15d3fefb2188211602cd2021c2e420f33e16d3feaf328821fbcd3621c2e420218e211809219e213a872132ac21f33e16"
    "d3fee5218b21113800010300edb03a8a21ed47ed46e1cd6e21763e17d3fe3e14d3feafd3fe3e18d3fe4ad3fe4ad3fec9"
    "01ffff7efeff2808ba30090b78b120f33e01b7c9afc901ffff3a8821b7c00b78b120f6c9f53a88213c328821f1fbed4d"
    "f53a8921b7200e3c180df53a8921fe0120033c18023eff328921f1fbed4d7eb7c85701ffffdb10e60220060b78b120f5"
    "c97ad3112318e70000000000000053494d482049525120504153530d0a0053494d4820495251204641494c203f0d0a00"
    "0000000000000000000000000000000000000000000000000000000000000000"
)
# IM2 software vector table at 2440h.
IRQ_VECTORS = bytes.fromhex(
    "50215a21"
)
# IM2 periodic vector at 24FFh.
IRQ_TIMER_VECTOR = bytes.fromhex(
    "4421"
)
# Native PRG: exclusive FAT create, seek to 8 MiB minus one, write a byte,
# fill the default HDSK directory (32 KiB at 6000h) with E5h and close.
HDSK_CREATOR = bytes.fromhex(
    "a510000100003100ffcddb01c2820121a5013e06cde903c282017832a201117f0021ffffcd8901205921a4011101003aa201cd230420"
    "4b210100b7ed422043110000210060cd8901203821006036e511016001ff01edb03e4032a301210060110002cda7033aa201"
    "0e44cdbd03201321a3013520f03aa201cd0a04200b21b70118093aa201cd0a0421c901cd4f0276d5e53aa201cd2b04c1d1c0"
    "cd2c02b7ed42c0cd2c02b7ed52c90000002f53494d485453542f4844534b2e494d47004844534b20494d4147452050415353"
    "0d0a004844534b20494d414745204641494c0d0a003e01d305db05fe35c0db06fe5ac0db06fe38c0db06fe01c9cddb01c821"
    "0102cd4f02cd5802767a38306374726c20636f6e74726f6c207265766973696f6e2031207265717569726564007dd3067cd3"
    "06c9db066fdb0667c9db06b7c9db10e601c9cd370228fbdb11c9f5db10cb4f28faf1d311c97eb7c8cd44022318f7f53e0dcd"
    "44023e0acd4402f1c9ed790ced780dc9ed590ced790dc93e1bd305cd2502e5ebcd2502d1db06f5db0647cd2c02f1b7c9ebaf"
    "be2320fcebc93e06d3fe01fe08edb2c93e06d3fe21af020608dbfebec02310f9c953494d48303033003e00c36b033e01c36b"
    "033e02c36b033e0fc36b033e03c36b033e04c356033e05c36b033e10c356033e11c36b033e07060618043e090605d3fe0efe"
    "edb2c93e08c365033e0ac365033e0ec36b033e15c36b033e16c36b033e17c365033e19c36b033e1ac35c033e1bc36b033e1c"
    "d3fedbfec93e1dd3fedbfeb7f57723b72804dbfe18f7f1c93e1fc35c033e20c365033e21c365033e22cd6503afd3fec36b03"
    "d3fedbfeb7c9d3fedbfe6fdbfe67c9d3fe7dd3fe7cd3fec9c506203e01d3fd10fcc1c9f53e021803f53e03d3fdf1d3fd79d3"
    "fd7bd3fd7ad3fd7dd3fd7cd3fddbfdb7c9f53e04d3fdf1d3fd01fd13edb2c93e32d305cd25023e33d305ebcd2502ebc9f5cd"
    "a703f1fe04d2e20381d305db06b72003424bc9f5cd2c02444df1fefdcae003fefecae003b7c9afc90100003e09b7c9f53e30"
    "d305cd2502f1d306cdf803c9db06feff2002b7c9cb7f200347afc9e67fc9feff280afe04d2e203c648c31a043e31d305c333"
    "020e4018950e4418910e401892f53e34d305f1d306cd2502ebcd2502c333023e3718393e38d305cd2502ebcd2502c3f803fe"
    "02d2e203c64ccd1a04fefdcae003b7c9fe02d2e203c64ec31a043e3b18023e3cd305cd2502c333023e3dd305cd2502ebcd25"
    "02c333023e3fd305cd25027bd306c333023e3ad305db06f5cd2c02e5cd2c02ebcd2c02444de1f1b7c9fe1438023e1411bd04"
    "b7c847cd8c0210fbc94f4b006469736b206572726f7200696e7465726e616c206572726f72006472697665206e6f74207265"
    "6164790066696c65206e6f7420666f756e640070617468206e6f7420666f756e6400696e76616c69642070617468206e616d"
    "65006163636573732064656e6965640066696c6520616c72656164792065786973747300696e76616c6964206f626a656374"
    "0077726974652070726f74656374656400696e76616c6964206472697665206e756d626572006472697665206e6f74206d6f"
    "756e74656400696e76616c69642066696c6573797374656d006d6b66732061626f727465640074696d656f75740066696c65"
    "206c6f636b6564006f7574206f66206d656d6f727900746f6f206d616e79206f70656e2066696c657300696e76616c696420"
    "706172616d6574657200756e6b6e6f776e206572726f7200"
)

HDSK = DIRECTORY + "/HDSK.IMG"
CREATOR = DIRECTORY + "/CREATE.PRG"
HDSK_OUTPUTS = {DIRECTORY + "/OUT/" + name for name in ("HDSKBACK.COM", "R.COM")}

INPUTS = {
    HELLO: b"SIMH round trip\r\n",
    DIRECTORY + "/SHALL.BIN": bytes(range(256)),
    **{DIRECTORY + f"/SHT{n}.TXT": b"X" * n for n in (0, 127, 128, 129)},
    DIRECTORY + "/SRC/A.TXT": b"A" * 127,
    DIRECTORY + "/SRC/B.TXT": b"B" * 129,
    DIRECTORY + "/SRC/CPMTEST.DSK": b"guarded disk" * 10,
    DIRECTORY + "/SHLOOP.COM": LOOP_COM,
    DIRECTORY + "/SHPRB.COM": PROBE_COM,
    DIRECTORY + "/SHCLOCK.COM": CLOCK_COM,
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
        self.hdsk_mounted = False
        settings = smoke.report.get("settings", {})
        self.hdsk = "  FD    hdsk\n" in settings.get("survey", "")
        self.native_fat = "native_fat" in settings.get("about features", "").splitlines()

    def stage(self):
        c = self.c
        require(not (RESERVED & c.listing("/")),
                "SIMH scratch destinations in use")
        self.created = True
        c.quiet("mkdir " + DIRECTORY, "mkdir " + DIRECTORY + "/SRC",
                "mkdir " + DIRECTORY + "/OUT", "mkdir " + DIRECTORY + "/BIN")
        inputs = INPUTS | ({CREATOR: HDSK_CREATOR} if self.hdsk and self.native_fat else {})
        for path, data in (inputs | {DIRECTORY + "/OUT/SHELLO.TXT": REFUSED_OUTPUT}).items():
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
            self.c.monitor("reset")
        if self.mounted:
            self.c.quiet("unmount A:")
            self.mounted = False
        if self.hdsk_mounted:
            self.c.quiet("unmount B:")
            self.hdsk_mounted = False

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
            if expected is not None:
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
        self.guest("R SIMHTST/SHCLOCK.COM", b"written")
        out, _ = self.guest("SHCLOCK", b"SIMH CLOCK PASS")
        require(out.count(b"Elapsed time in milliseconds") == 3
                and b"Timer stack overflow" in out and b"No timer active" in out,
                f"Unexpected timer diagnostics: {out!r}")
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

    def check_native(self):
        self.smoke.poke_bytes(0xc100, BANK_PROBE)
        self.c.monitor("run c100", b"NATIVE 15 BANK PASS", timeout=90)
        self.smoke.poke_bytes(0x2000, IRQ_PROBE)
        self.smoke.poke_bytes(0x2440, IRQ_VECTORS)
        self.smoke.poke_bytes(0x24ff, IRQ_TIMER_VECTOR)
        self.c.monitor("run 2000", b"SIMH IRQ PASS", timeout=30)

    def check_hdsk(self):
        if not self.native_fat:
            self.report["hdsk"] = "skipped: native FAT image creator unavailable"
            return
        self.c.monitor(CREATOR, b"HDSK IMAGE PASS", timeout=180)
        self.c.quiet("mount 1 " + HDSK + " simh")
        self.hdsk_mounted = True
        mounts = self.c.monitor("mount").splitlines()
        require(b"B: HDSK.IMG (R/W) HDSK SIMH" in mounts, f"Unexpected HDSK mount: {mounts!r}")
        self.boot()
        self.guest("DIR I:", b"No file", failure=True)
        self.guest("PIP I:HDSKTST.COM=A:R.COM[O]")
        self.guest("PIP A:HDSKBACK.COM=I:HDSKTST.COM[O]")
        for name in ("R.COM", "HDSKBACK.COM"):
            self.guest("W SIMHTST/OUT/" + name + " B", b"written")
        self.stop()
        self.readback(dict.fromkeys(HDSK_OUTPUTS), "hdsk")
        received = self.folder / "hdsk" / "SIMHTST" / "OUT"
        original = (received / "R.COM").read_bytes()
        require(original and original == (received / "HDSKBACK.COM").read_bytes(),
                "HDSK copy differs from original")
        self.report["hdsk_bytes"] = len(original)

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
                known = {Path(name).name for name in INPUTS.keys() | OUTPUTS.keys() | {DISK, CREATOR, HDSK} | HDSK_OUTPUTS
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
            self.check_native()
            if self.hdsk:
                self.check_hdsk()
            self.readback(INPUTS | OUTPUTS, "roundtrip")
        finally:
            if self.created and (self.c.cwd or self.guest_ready):
                self.cleanup()
