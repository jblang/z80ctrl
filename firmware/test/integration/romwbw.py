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

    # All controls use the same prompt response time. Change only one
    # initial condition per launch, and keep the previous guest's RAM on relaunch.
    rng = random.Random(seed)
    delay = rng.randrange(10000, 100001)
    banks = rng.randrange(256)
    print(f"RomWBW seed {seed}, response delay {delay} cycles, alternate mapper {banks:02x}")
    for scenario in ("bare", "acia", "sparse", "aux", "ls", "pending", "banks", "cpm22", "cpm3", "share22", "share3"):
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
        for marker in ("RomWBW HBIOS", "[RCZ80_z80ctrl_ram] Z80 @ 10.000MHz",
                       "MD0: TYPE=RAM", "Disk 1      Z8CDSK0:", "Boot [H=Help]:"):
            require(output.count(marker) == boots, image, f"{boots} x {marker}", output)
        require("breaking due to" not in output, image, "silent return on the halt key", output)
        ports = {"acia": (16, 18, 20, 22), "sparse": (16, 22), "aux": (16, 18)}.get(scenario, (16,))
        require(output.count("\nZ8CSER") == boots * len(ports), image, "attached ACIA count", output)
        for unit, port in enumerate(ports):
            marker = f"Z8CSER{unit}: IO=0x{port:02X}"
            require(output.count(marker) == boots, image, f"{boots} x {marker}", output)
        if scenario == "ls":
            require("ROMWBW/" in output, image, "ROMWBW in the root listing", output)
        if scenario == "cpm22":
            require("CP/M-80 v2.2" in output, image, "CP/M 2.2 prompt", output)
        if scenario == "cpm3":
            require("CP/M v3.0 [BANKED]" in output, image, "banked CP/M 3 prompt", output)
        if scenario.startswith("share"):
            loader = "CP/NET 1.2 loading complete." if scenario == "share22" else "NDOS3 Started."
            require(loader in output, image, loader, output)
            require("Hello from the SD card." in output.splitlines(), image,
                    "CP/NET read from K:HELLO.TXT", output)
