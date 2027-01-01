"""Replay the Rev 6 boot sequences with a packaged ROM and combo disk."""

import os
import random
import re
import select
import shutil
import subprocess
import time

from .fixtures import mtools, require


def _check_simh_rom(workdir, runner, simh_rom, disk):
    import pty
    import tty

    image = workdir / "simh-rom.img"
    print("Running simh-rom", flush=True)
    mtools("mformat", image, "-C", "-T", "131072", "::")
    mtools("mmd", image, "::/ROMWBW")
    mtools("mcopy", image, simh_rom, "::/ROMWBW/SIMH.ROM")
    mtools("mcopy", image, disk, "::/ROMWBW/HD0.IMG")

    master, slave = pty.openpty()
    tty.setraw(slave)
    proc = subprocess.Popen([str(runner), str(image), "interactive"],
                            stdin=slave, stdout=slave, stderr=subprocess.PIPE)
    os.close(slave)
    buf = b""

    def wait_for(marker, timeout=10.0):
        nonlocal buf
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if marker in buf:
                return True
            ready, _, _ = select.select([master], [], [], 0.05)
            if ready:
                try:
                    chunk = os.read(master, 4096)
                    if not chunk:
                        break
                    buf += chunk
                except OSError:
                    break
        return marker in buf

    try:
        require(wait_for(b"z80ctrl:\\>", 8.0), image, "initial monitor prompt",
                buf.decode("latin1", errors="replace"))
        buf = b""
        os.write(master, b"romwbw /romwbw/simh.rom\r")
        found = wait_for(b"Boot [H=Help]: ", 10.0)
        boot_out = buf.decode("latin1", errors="replace")
        require(found and "[SBC_simh_z80ctrl]" in boot_out and "HDSK0: IO=0xFD" in boot_out,
                image, "SBC_simh_z80ctrl boot loader and HDSK0", boot_out)
        # HBIOS polled serial drops the first character if sent before the prompt loop reads.
        time.sleep(0.1)
        buf = b""
        os.write(master, b"1.0\r")
        found = wait_for(b"A>", 10.0)
        cpm_out = buf.decode("latin1", errors="replace")
        require(found and "A:=HDSK0:0" in cpm_out and "CP/M-80 v2.2" in cpm_out,
                image, "SBC_simh_z80ctrl CP/M 2.2 boot from HDSK0", cpm_out)
    finally:
        try:
            os.write(master, b"\x1dquit\r")
            proc.wait(timeout=3)
        except Exception:
            proc.kill()
            proc.wait()
        os.close(master)


def run(workdir, execute, card, seed, runner=None):
    directory = card / "romwbw"
    rom = directory / "romwbw.rom"
    simh_rom = directory / "simh.rom"
    disk = directory / "hd0.img"
    if not rom.is_file() or not simh_rom.is_file() or not disk.is_file():
        raise RuntimeError(f"Missing {rom}, {simh_rom}, or {disk}. Build the romwbw target or supply --card.")
    require(rom.read_bytes()[0xFB:0x100] == b"Z8CI\x02", rom,
            "RomWBW control interface marker", str(rom))
    simh_data = simh_rom.read_bytes()
    require(len(simh_data) == 384 * 1024 and simh_data[0x70:0x72] == b"\x76\xb5",
            simh_rom, "SBC_simh_z80ctrl size and signature", f"len={len(simh_data)}")
    simh_name = simh_data[0x80:0xFB].split(b"\x00", 1)[0]
    require(simh_name.startswith(b"ROMWBW ") and b"simh_z80ctrl" in simh_name,
            simh_rom, "SBC_simh_z80ctrl header name", repr(simh_name))
    template = workdir / "romwbw.img"
    mtools("mformat", template, "-C", "-T", "131072", "::")
    mtools("mmd", template, "::/ROMWBW")
    mtools("mcopy", template, rom, disk, "::/ROMWBW/")
    shared = workdir / "HELLO.TXT"
    shared.write_bytes(b"Hello from the SD card.\r\n\x1a")

    image = workdir / "old-rom.img"
    shutil.copyfile(template, image)
    old_rom = workdir / "OLD.ROM"
    data = bytearray(rom.read_bytes())
    data[0xFB:0x100] = b"\xFF" * 5
    old_rom.write_bytes(data)
    mtools("mcopy", image, old_rom, "::/")
    altair = workdir / "ALTAIR.DSK"
    with altair.open("wb") as stream:
        stream.truncate(8 * 1024 * 1024)
    mtools("mcopy", image, altair, "::/")
    output = execute(image, "monitor", "mount I: ALTAIR.DSK",
                     "romwbw OLD.ROM", "mount")
    require("OLD.ROM requires control interface revision 2" in output and
            "I: ALTAIR.DSK (R/W) HDSK SIMH" in output and
            "RomWBW HBIOS" not in output and "HD0.IMG" not in output.upper(),
            image, "reject an old ROM before replacing manual or automatic mounts", output)

    high_disk = workdir / "HD7.IMG"
    high_disk.write_bytes(bytes(512 * 32))
    floppy = workdir / "FLOPPY.DSK"
    floppy.write_bytes(b"\xe5\xe5\xe5" + bytes(77 * 32 * 137 - 3))

    # All controls use the same prompt response time. Change only one
    # initial condition per launch, and keep the previous guest's RAM on relaunch.
    rng = random.Random(seed)
    delay = rng.randrange(10000, 100001)
    banks = rng.randrange(256)
    print(f"RomWBW seed {seed}, response delay {delay} cycles, alternate mapper {banks:02x}")
    for scenario in ("bare", "acia", "sparse", "aux", "ls", "pending", "banks",
                     "cpm22", "cpm3", "mounts", "debug-halt", "clock", "zsdos-clock",
                     "share22", "share3", "iowait-00-3f"):
        # AUX is a reserved device name on Windows, even with an extension.
        image = workdir / ("uart-aux.img" if scenario == "aux" else f"{scenario}.img")
        shutil.copyfile(template, image)
        if scenario in ("sparse", "mounts"):
            mtools("mcopy", image, high_disk, "::/ROMWBW/")
        if scenario == "sparse":
            mtools("mattrib", image, "+r", "::/ROMWBW/HD7.IMG")
        if scenario == "mounts":
            mtools("mcopy", image, floppy, altair, "::/")
        if scenario.startswith("share") or scenario == "iowait-00-3f":
            mtools("mmd", image, "::/SHARE")
            mtools("mcopy", image, shared, "::/SHARE/")
        output = execute(image, "romwbw", scenario, str(delay), str(banks))
        boots = 2 if scenario.startswith("cpm") or scenario == "mounts" else 1
        trace = image.with_suffix(".trace").read_text()
        resets = re.findall(r"^at reset (.*) watch=", trace, re.M)
        fetches = re.findall(r"^first fetch (.*) watch=", trace, re.M)
        if scenario == "mounts":
            # The final explicit reset releases the inventory. Both halt
            # keys must have arrived before that reset, with no reset on resume.
            halt_cycles = re.findall(r"^cycle .* UART0 RX=1d watch=1$", trace, re.M)
            require(len(halt_cycles) == 2 and trace.index(halt_cycles[1]) <
                    trace.rindex("at reset "), image, "resume without reset", trace)
        require(len(resets) == boots and resets == fetches and
                all(line.startswith("banks=10 vector=") for line in resets),
                image, "each reset and first fetch in the boot bank", trace)
        if scenario == "mounts":
            require(output.count("RomWBW HBIOS v") == 1 and
                    output.count("Boot [H=Help]:") == 2 and
                    "incompatible geometry" not in output and
                    "Z8CDSK0: IO=" not in output and
                    "Z8CDSK7: IO=0x05 BLOCKS=0x00000020" in output and
                    "Disk 1      Z8CDSK7:" in output and
                    output.count("reset before changing RomWBW mounts") == 3 and
                    output.count("A: FLOPPY.DSK (R/W)") == 2 and
                    output.count("I: ALTAIR.DSK (R/W) HDSK SIMH") == 3 and
                    "A: HD0.IMG (R/W)" in output,
                    image, "preserved manual geometry, mount lock, resume and reset", output)
            continue
        for marker in ("RomWBW HBIOS v", "[RCZ80_z80ctrl_ram] Z80 @ 10.000MHz",
                       "MD0: TYPE=RAM", "Disk 1      Z8CDSK0:", "Boot [H=Help]:"):
            require(output.count(marker) == boots, image, f"{boots} x {marker}", output)
        blocks = disk.stat().st_size // 512
        require(output.count(f"Z8CDSK0: IO=0x05 BLOCKS=0x{blocks:08X}") == boots and
                not re.search(r"^Z8CDSK[1-6]: IO=", output, re.M),
                image, "actual disk capacity and no phantom hard disks", output)
        if scenario == "sparse":
            require("Z8CDSK7: IO=0x05 READ ONLY BLOCKS=0x00000020" in output and
                    re.search(r"^Disk 2\s+Z8CDSK7:.*LBA,R/O", output, re.M),
                    image, "read-only physical unit 7 registered and listed across empty slots", output)
        else:
            require("Z8CDSK7: IO=" not in output, image, "no phantom Z8CDSK7", output)
        if scenario == "debug-halt":
            require(output.count("breaking due to halt signal") == 1, image,
                    "debugger HALT ends the RomWBW mount lock", output)
        else:
            require("breaking due to" not in output, image, "silent return on the halt key", output)
        # Newer RomWBW builds include the unit number in the serial banner.
        consoles = re.findall(r"^SSER0?: IO=0x10\b", output, re.M)
        require(len(consoles) == boots, image, "console ACIA", output)
        if scenario == "ls":
            require("ROMWBW/" in output, image, "ROMWBW in the root listing", output)
        if scenario == "cpm22":
            require("CP/M-80 v2.2" in output, image, "CP/M 2.2 prompt", output)
        if scenario == "cpm3":
            require("CP/M v3.0 [BANKED]" in output, image, "banked CP/M 3 prompt", output)
        if scenario == "clock":
            require("INT MODE " not in output, image, "polled HBIOS timer", output)
            speeds = re.findall(r"CPU speed is ([^\r\n]+)", output)
            require(speeds == ["10.000 MHz"],
                    image, "fixed HBIOS CPU speed", output)
            times = [(int(t), float(s)) for t, s in re.findall(r"(\d+) Ticks\s+([\d.]+) Seconds", output)]
            require(len(times) == 3 and 0 < times[0][0] < times[1][0] < times[2][0] and
                    times[0][1] < times[1][1] and times[2][1] < times[1][1],
                    image, "advancing ticks and seconds, TIMER /Z resets only seconds", output)
        if scenario == "zsdos-clock":
            require("RomWBW HBIOS Clock Driver ...loaded at" in output and
                    "Clock is : RomWBW HBIOS Clock" in output and
                    "Clock not working" not in output,
                    image, "ZSDOS detects a ticking RTC and installs its clock driver", output)
        if scenario.startswith("share"):
            loader = "CP/NET 1.2 loading complete." if scenario == "share22" else "NDOS3 Started."
            require(loader in output, image, loader, output)
            require("Hello from the SD card." in output.splitlines(), image,
                    "CP/NET read from K:HELLO.TXT", output)
        if scenario == "iowait-00-3f":
            require("Z8CDSK0: IO=0x05" in output and
                    "CP/NET 1.2 loading complete." in output and
                    "Hello from the SD card." in output.splitlines() and
                    "Z8CRTC: Thu 2026-12-10 20:30:" in output and "Ticks" in output,
                    image, "RomWBW Z8CDSK, Z8CRTC, timer and CP/NET under J4 00-3F", output)

    # Run each installed requester with a malformed discovery count or
    # control revision reply. The adapter verifies that it reaches the
    # failure and does not send subsequent BDOS commands.
    for version in (22, 3):
        for field in ("count", "revision"):
            scenario = f"bad-{field}-{version}"
            image = workdir / f"{scenario}.img"
            shutil.copyfile(template, image)
            mtools("mmd", image, "::/SHARE")
            output = execute(image, "romwbw", scenario, str(delay), str(banks))
            require("RomWBW HBIOS v" in output, image, "booted the packaged requester", output)

    if runner is not None and os.name == "posix":
        _check_simh_rom(workdir, runner, simh_rom, disk)
