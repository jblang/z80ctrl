"""Attribute linked AVR bytes to the source files that define the symbols."""

import argparse
from collections import Counter, defaultdict
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[2]
SHARED = "[shared or ambiguous]"
UNKNOWN = "[unattributed]"
# GCC clones and renames functions during LTO. Keep numeric suffixes on
# function-local data such as __c.1234, which identify distinct objects.
CLONE = re.compile(r"(?:\.(?:lto_priv|isra|constprop|part)\.\d+)+$")


def tool(name, *args):
    home = Path(os.getenv("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    binary = home / "packages/toolchain-atmelavr/bin" / f"avr-{name}"
    return subprocess.check_output([str(binary), *args], text=True).splitlines()


def definitions(build):
    """Use fat objects only for names. Their code sizes precede the LTO link."""
    objects = sorted(build.glob("src/*.o")) + sorted(build.glob("lib*/**/*.o"))
    if not objects:
        raise ValueError("No AVR object files in " + str(build))
    owners = defaultdict(set)
    for line in tool("nm", "-A", "-S", "--size-sort", "--defined-only", *objects):
        path, symbol = line.rsplit(":", 1)
        _, _, kind, name = symbol.split()
        if kind not in "TtRrDdBbC":
            continue
        source = Path(path).relative_to(build).with_suffix(".c")
        if source.parts[0] != "src":
            source = Path("lib", *source.parts[1:])
        owners[CLONE.sub("", name)].add(source.as_posix())
    if not owners:
        raise ValueError("No module definitions found in AVR objects")
    return owners


def linked_sizes(sections, symbols, owners, verbose=False):
    """Assign each linked range once, including merged aliases and gaps."""
    ranges = defaultdict(set)
    for line in symbols:
        address, size, kind, name = line.split()
        section = {"T": ".text", "D": ".data", "B": ".bss"}.get(kind.upper())
        if section:
            ranges[section, int(address, 16), int(size, 16)].add(name)

    totals = defaultdict(Counter)
    ends = {section: start for section, (start, size) in sections.items()}
    for (section, address, size), names in sorted(ranges.items()):
        start, length = sections[section]
        if address + size > start + length:
            raise ValueError(f"Overlapping or out-of-range symbol at {address:#x} in {section}")
        if address < ends[section]:
            # Linker SHF_MERGE string suffix folding can place a shorter literal
            # completely inside a longer string already accounted for.
            if address + size <= ends[section]:
                continue
            raise ValueError(f"Overlapping or out-of-range symbol at {address:#x} in {section}")
        ends[section] = address + size
        sources = set()
        for name in names:
            sources.update(owners.get(CLONE.sub("", name), {UNKNOWN}))
        module = sources.pop() if len(sources) == 1 else SHARED
        totals[module][section] += size
        if verbose:
            print(f"{section:6} {address:08x} {size:6} {module} {', '.join(sorted(names))}")
    for section, (_, length) in sections.items():
        # Vectors, alignment and some runtime code have no sized symbol.
        totals[UNKNOWN][section] += length - sum(row[section] for row in totals.values())
    return {name: (row[".text"] + row[".data"], row[".data"] + row[".bss"])
            for name, row in totals.items()}


def print_rows(rows, flash, ram):
    """Keep library and unassigned bytes out of the candidate ranking."""
    def excluded(name):
        return name.startswith("lib/fatfs/") or name in (SHARED, UNKNOWN)

    print("   Flash    SRAM  Module (bytes)")
    ranked = True
    for name in sorted(rows, key=lambda name: (excluded(name), -rows[name][0], name)):
        if ranked and excluded(name):
            print("                  Excluded from optimization, included in totals")
            ranked = False
        code, static = rows[name]
        print(f"{code:8} {static:7}  {name}")
    print(f"{flash:8} {ram:7}  Total")


def report(stock, fat, verbose):
    if (stock / "firmware.hex").read_bytes() != (fat / "firmware.hex").read_bytes():
        raise ValueError("The attribution build changed the firmware HEX")
    elf = stock / "firmware.elf"
    sections = {}
    for line in tool("size", "-A", elf):
        fields = line.split()
        if fields and fields[0] in (".text", ".data", ".bss"):
            sections[fields[0]] = int(fields[2]), int(fields[1])
    rows = linked_sizes(sections, tool("nm", "-S", "--size-sort", elf), definitions(fat), verbose)
    flash, ram = map(sum, zip(*rows.values()))
    text, data, bss = map(int, tool("size", elf)[1].split()[:3])
    if (flash, ram) != (text + data, data + bss):
        raise ValueError("Module totals disagree with avr-size")
    print_rows(rows, flash, ram)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("environment", help="PlatformIO AVR environment")
    parser.add_argument("--symbols", action="store_true", help="also list individual linked ranges")
    args = parser.parse_args()
    command = ["pio", "run", "-s", "-e", args.environment]
    build = Path(os.getenv("PLATFORMIO_BUILD_DIR", ROOT / "firmware/.pio/build"))
    subprocess.run(command, cwd=ROOT, check=True)
    with TemporaryDirectory() as tmp:
        flags = os.getenv("PLATFORMIO_BUILD_FLAGS", "") + " -ffat-lto-objects"
        env = dict(os.environ, PLATFORMIO_BUILD_DIR=tmp, PLATFORMIO_BUILD_FLAGS=flags)
        subprocess.run(command, cwd=ROOT, env=env, check=True)
        report(ROOT / build / args.environment, Path(tmp) / args.environment, args.symbols)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Size report failed: {error}")
