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

# COM probe: stopwatch latch, nested elapsed timers, independent RTC offsets,
# invalid dates and interface reset. Prints SIMH CLOCK PASS or a failure stage.
CLOCK_COM = bytes.fromhex(
    "3e31325a023e00d3fe3e19d3fecd1d02cd26027cb5ca0c02225b023e1ad3fedbfe325d020604c5cd1d02c110f9dbfe32"
    "5e022a5d02ed5b5b02b7ed527cb7c20c027dfe40d20c02cd2602ed5b5d02b7ed527cb7ca0c023e01d3fecd1d023e01d3"
    "fecd1d023e0fd3fe3e02d3fe3e0fd3fe060a3e01d3fe10fa3e32325a023e0a216b02cd31023e08215f02cd31023e0921"
    "6b020604cd3a023e07215f020605cd3a023e0a217002cd31023e07215f020605cd3a023e092170020604cd3a023e3332"
    "5a023e08216502cd31023e0a217502cd31023e07215f020605cd3a023e092170020604cd3a023e34325a023e0ed3fe3e"
    "02d3fe3e07215f020605cd3a023e092170020604cd3a02117a0218093a5a02329c02118c020e09cd0500c30000010000"
    "0b78b120fbc93e1ad3fedbfe6fdbfe67c9d3fe7dd3fe7cd3fec9d3fedbfebec20c022310f7dbfefe60d20c02e60ffe0a"
    "d20c02dbfeb7c20c02c90000000000240229123400240230123400641f0910003930102000000010200053494d482043"
    "4c4f434b20504153530d0a2453494d4820434c4f434b204641494c203f0d0a24"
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
    "000131f0fec3b40421f0fee5060caf772310fce1c9db07fea5c9cd1301c8212601cd7d01cd8601767a38306374726c20"
    "444d41206e6f7420617661696c61626c6500ed57f33e1ad3077dd3077cd307e0fbc9d307c9d30721f0fe7eb7c9d30721"
    "f0fe3af1feb7c9db10e601c9cd650128fbdb11c9f5db10cb4f28faf1d311c97eb7c8cd72012318f7f53e0dcd72013e0a"
    "cd7201f1c9ed790ced780dc9ed590ced790dc9cd06013e10c35301f5cd0601f132f2fe3e11c35301f5c5cd0601c1f132"
    "f2fe7832f1fe3e12c35301e5d5cd0601d1c1ed43f2feed53f4fe3e13cd5301ed5bf2fef53af1fe47f1c9ebafbe2320fc"
    "ebc9cd06013e16c353013e17c35301cd06013e20c353013e21c35301f5cd0601f132f1fe3e22cd5301f53af2fe473af3"
    "fe4ff1c9f5d5cd0601d1f132f1fe7b32f2fe3e23c3530132f0fe3eff32f1fe22f2feed43f4fe7a32f6fe3e26c35b01cd"
    "06013e00cd5b01f53afbfe47f1c90e0118020e04f5cd0601f132f0fe79c35b013e02c35b013e03c35b01c35301c5e5cd"
    "0601d1ed53f4fec179c35301c5f5e5d5cd0601d1e122f4feed53f6fef132f1fec179cd5301ed4bf6fec9f5e5cd0601d1"
    "ed53f4fef132f2fe3e30cd5301f53af1fe47f1c9f5cd0601f132f1fe3e31c353010e3218b70e3318b3f5d5e5cd0601d1"
    "ed53f8fed1ed53fafef132f1fe3e34c35301e5d5cd0601d1c1ed43f4feed53f6fe3e37c353010e38cd7b02f53af1fe47"
    "f1c9f5e5cd0601d1ed53f4fef132f1fe3e39c35301f5cd0601f132f1fe3e3ac353010e3bc37b020e3cc37b02e5d5cd06"
    "01d1c1ed43f4feed53f6fe3e3dc35301e5d5cd0601d1c1ed43f4feed53f6fe3e3fc353010e41c37b02fe1438023e1411"
    "7903b7c847cde80110fbc94f4b006469736b206572726f7200696e7465726e616c206572726f72006472697665206e6f"
    "742072656164790066696c65206e6f7420666f756e640070617468206e6f7420666f756e6400696e76616c6964207061"
    "7468206e616d65006163636573732064656e6965640066696c6520616c72656164792065786973747300696e76616c69"
    "64206f626a6563740077726974652070726f74656374656400696e76616c6964206472697665206e756d626572006472"
    "697665206e6f74206d6f756e74656400696e76616c69642066696c6573797374656d006d6b66732061626f7274656400"
    "74696d656f75740066696c65206c6f636b6564006f7574206f66206d656d6f727900746f6f206d616e79206f70656e20"
    "66696c657300696e76616c696420706172616d6574657200756e6b6e6f776e206572726f7200cd1301c275052182053e"
    "06cda802c2750578327f05117f0021ffffcd4d05c269053a7f05218105110100cdd302c26905210100b7ed42c269052a"
    "f8fe7cb5c269052afafe118000b7ed52c26905210060110000cd4d05c2690521b80536e511b90501ff01edb03e403280"
    "0521b8051100023a7f05cdd302203c210002b7ed4220342180053520e43a7f05cdc202202c219405cd7d0176c34a05d5"
    "e53a7f05cdd702e1d1c0ed4bf8feb7ed42c0ebed4bfafeb7ed42c93a7f05cdc202218205cd350321a605cd7d0176c37c"
    "05ff00002f53494d485453542f4844534b2e494d47004844534b20494d41474520504153530d0a004844534b20494d41"
    "4745204641494c0d0a00"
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
        self.hdsk_altair = "simh_hdsk_altair" in settings.get("about features", "").splitlines()

    def stage(self):
        c = self.c
        require(not (RESERVED & c.listing("/")),
                "SIMH scratch destinations in use")
        self.created = True
        c.quiet("mkdir " + DIRECTORY, "mkdir " + DIRECTORY + "/SRC",
                "mkdir " + DIRECTORY + "/OUT", "mkdir " + DIRECTORY + "/BIN")
        inputs = INPUTS | ({CREATOR: HDSK_CREATOR} if self.hdsk and self.hdsk_altair else {})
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
        if not self.hdsk_altair:
            self.report["hdsk"] = "skipped: 128-byte sectors unavailable"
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
