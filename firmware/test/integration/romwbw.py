"""Replay the Rev 6 boot sequences with a packaged ROM and combo disk."""

import random
import re
import shutil

from .fixtures import mtools, require


def run(workdir, execute, card, seed):
    directory = card / "romwbw"
    rom = directory / "romwbw.rom"
    disk = directory / "hd0.img"
    if not rom.is_file() or not disk.is_file():
        raise RuntimeError(f"Missing {rom} or {disk}. Build the romwbw target or supply --card.")
    template = workdir / "romwbw.img"
    mtools("mformat", template, "-C", "-T", "131072", "::")
    mtools("mmd", template, "::/ROMWBW")
    mtools("mcopy", template, rom, disk, "::/ROMWBW/")
    shared = workdir / "HELLO.TXT"
    shared.write_bytes(b"Hello from the SD card.\r\n\x1a")

    image = workdir / "incompatible.img"
    shutil.copyfile(template, image)
    altair = workdir / "ALTAIR.DSK"
    with altair.open("wb") as stream:
        stream.truncate(8 * 1024 * 1024)
    mtools("mcopy", image, altair, "::/")
    output = execute(image, "monitor", "mount B: ALTAIR.DSK simh", "romwbw", "mount")
    require("512-byte hard disk or an empty slot at B:" in output and
            "B: ALTAIR.DSK (R/W) HDSK SIMH" in output and "RomWBW HBIOS" not in output,
            image, "reject a 128-byte mount without replacing it", output)

    # All controls use the same prompt response time. Change only one
    # initial condition per launch, and keep the previous guest's RAM on relaunch.
    rng = random.Random(seed)
    delay = rng.randrange(10000, 100001)
    banks = rng.randrange(256)
    print(f"RomWBW seed {seed}, response delay {delay} cycles, alternate mapper {banks:02x}")
    for scenario in ("bare", "acia", "sparse", "aux", "ls", "pending", "banks",
                     "cpm22", "cpm3", "clock", "zsdos-clock", "share22", "share3"):
        # AUX is a reserved device name on Windows, even with an extension.
        image = workdir / ("uart-aux.img" if scenario == "aux" else f"{scenario}.img")
        shutil.copyfile(template, image)
        if scenario.startswith("share"):
            mtools("mmd", image, "::/SHARE")
            mtools("mcopy", image, shared, "::/SHARE/")
        output = execute(image, "romwbw", scenario, str(delay), str(banks))
        boots = 2 if scenario.startswith("cpm") else 1
        trace = image.with_suffix(".trace").read_text()
        resets = re.findall(r"^at reset (.*) watch=", trace, re.M)
        fetches = re.findall(r"^first fetch (.*) watch=", trace, re.M)
        require(len(resets) == boots and resets == fetches and
                all(line.startswith("banks=10 vector=") for line in resets),
                image, "each reset and first fetch in the boot bank", trace)
        for marker in ("RomWBW HBIOS v", "[RCZ80_z80ctrl_ram] Z80 @ 10.000MHz",
                       "MD0: TYPE=RAM", "Disk 1      HDSK0:", "Boot [H=Help]:"):
            require(output.count(marker) == boots, image, f"{boots} x {marker}", output)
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
