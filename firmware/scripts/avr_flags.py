"""Build and compare Rev 6 AVR compiler and linker flag candidates."""

import argparse
import csv
from dataclasses import dataclass
import hashlib
from itertools import combinations
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
from tempfile import TemporaryDirectory
from typing import Optional


ROOT = Path(__file__).resolve().parents[2]
HOT_MODULES = ("bus/io", "bus/memory", "bus/z80", "emulation/dma", "util/disasm")
SIZE_FLAGS = {
    "strict-x": "-mstrict-X",
    "partition-1to1": "-flto-partition=1to1",
    "no-loop-invariants": "-fno-move-loop-invariants",
}
COMPILE_FLAGS = frozenset("""
    -std=gnu11 -fno-fat-lto-objects -mmcu=atmega1284p -Os -O2 -Wall
    -ffunction-sections -fdata-sections -flto -Werror=return-type
    -Werror=uninitialized -Werror=maybe-uninitialized
    -Werror=incompatible-pointer-types -mcall-prologues -mrelax
""".split())
LINK_FLAGS = frozenset("""
    -mmcu=atmega1284p -Os -Wl,--gc-sections -flto -fuse-linker-plugin
    -Wl,--relax -Wl,--start-group -Wl,--end-group -lm
""".split())
TOOLS = {"avr-gcc", "avr-gcc-ar", "avr-gcc-ranlib", "avr-objcopy"}


@dataclass(frozen=True)
class Candidate:
    flags: tuple = ()
    remove: tuple = ()
    optimization: Optional[str] = "-Os"
    modules: tuple = ()


def candidates(extended=False):
    # Preserve PlatformIO's per-file choices only for the stock replay.
    matrix = {"stock": Candidate(optimization=None), "Os": Candidate()}
    for count in range(1, len(SIZE_FLAGS) + 1):
        for names in combinations(SIZE_FLAGS, count):
            matrix["+".join(names)] = Candidate(flags=tuple(SIZE_FLAGS[name] for name in names))
    for level in ("O2", "O3"):
        matrix[level] = Candidate(optimization="-" + level)
        matrix[level + "-hot"] = Candidate(optimization="-" + level, modules=HOT_MODULES)
        for module in HOT_MODULES:
            matrix[level + "-" + module.replace("/", "-")] = Candidate(
                optimization="-" + level, modules=(module,)
            )
    for base in ("strict-x", "strict-x+no-loop-invariants",
                 "strict-x+partition-1to1", "strict-x+partition-1to1+no-loop-invariants"):
        matrix[base + "+O2-bus-io"] = Candidate(
            flags=matrix[base].flags, optimization="-O2", modules=("bus/io",)
        )
    for base in ("O2-bus-io", "strict-x+O2-bus-io", "strict-x+no-loop-invariants+O2-bus-io"):
        matrix[base + "+O2-bus-z80"] = Candidate(
            flags=matrix[base].flags, optimization="-O2", modules=("bus/io", "bus/z80")
        )
    matrix["no-prologues"] = Candidate(remove=("-mcall-prologues",))
    matrix["no-relax"] = Candidate(remove=("-mrelax", "-Wl,--relax"))
    matrix["no-prologues-no-relax"] = Candidate(
        remove=("-mcall-prologues", "-mrelax", "-Wl,--relax")
    )
    if extended:
        matrix.update(extra_candidates())
    return matrix


def extra_candidates():
    """Repeat the broader screen without adding its build time to the shortlist."""
    yield "O1", Candidate(optimization="-O1")
    yield "no-lto", Candidate(flags=("-fno-lto",), remove=(
        "-flto", "-fuse-linker-plugin", "-fno-fat-lto-objects",
    ))
    yield "sort-section", Candidate(flags=("-Wl,--sort-section=name",))
    for option in ("one", "none"):
        partition = f"-flto-partition={option}"
        for prefix in ((), ("strict-x",), ("no-loop-invariants",),
                       ("strict-x", "no-loop-invariants")):
            name = "+".join((*prefix, f"partition-{option}"))
            yield name, Candidate(flags=tuple(SIZE_FLAGS[key] for key in prefix) + (partition,))
    for flag in """
        -maccumulate-args -mbranch-cost=1 -mbranch-cost=2
        -finline-limit=20 -finline-limit=60 -finline-limit=120 -fipa-cp-clone -fipa-pta
    """.split():
        yield flag[1:].replace("=", "-"), Candidate(flags=(flag,))
    for name in """
        caller-saves code-hoisting crossjumping early-inlining gcse guess-branch-probability
        inline inline-atomics inline-functions inline-functions-called-once inline-small-functions
        ipa-cp ipa-icf ipa-ra ipa-sra jump-tables partial-inlining reorder-blocks
        schedule-insns schedule-insns2 split-wide-types tree-bit-ccp tree-copy-prop
        tree-dominator-opts tree-forwprop tree-fre tree-loop-distribute-patterns
        tree-loop-distribution tree-loop-if-convert tree-loop-im tree-loop-ivcanon
        tree-loop-optimize tree-pre tree-scev-cprop tree-sra tree-switch-conversion
        tree-tail-merge tree-ter tree-vrp
    """.split():
        yield "no-" + name, Candidate(flags=("-fno-" + name,))


def build_path(argument, build, suffix):
    path = Path(argument)
    return (
        path.is_relative_to(build)
        and ".." not in path.parts
        and path.suffix in suffix
    )


def firmware_path(argument, kind):
    path = Path(argument)
    return (
        not path.is_absolute()
        and path.is_relative_to("firmware")
        and (ROOT / path).resolve().is_relative_to(ROOT / "firmware")
        and kind(ROOT / path)
    )


def validate_command(command, build):
    tool, *args = command

    def artifact(path, *suffix):
        return build_path(path, build, suffix)

    if tool == "avr-gcc" and args[:1] == ["-o"] and len(args) >= 4:
        output, first, *rest = args[1:]
        if first == "-c":
            *flags, source = rest
            return (
                artifact(output, ".o")
                and Path(source).suffix == ".c"
                and firmware_path(source, Path.is_file)
                and flags.count("-Os") + flags.count("-O2") == 1
                and all(
                    flag in COMPILE_FLAGS
                    or re.fullmatch(r"-D[A-Za-z_]\w*(?:=[\w.,+-]+)?", flag, re.ASCII)
                    or (flag.startswith("-I") and firmware_path(flag[2:], Path.is_dir))
                    for flag in flags
                )
            )
        return (
            output == str(build / "firmware.elf")
            and "-Os" in args
            and all(
                flag in LINK_FLAGS or flag == "-L" + str(build) or artifact(flag, ".o", ".a")
                for flag in args[2:]
            )
        )
    if tool == "avr-gcc-ar":
        return (
            len(args) >= 3 and args[0] == "rc" and artifact(args[1], ".a")
            and all(artifact(path, ".o") for path in args[2:])
        )
    if tool == "avr-gcc-ranlib":
        return len(args) == 1 and artifact(args[0], ".a")
    return tool == "avr-objcopy" and args == [
        "-O", "ihex", "-R", ".eeprom",
        str(build / "firmware.elf"), str(build / "firmware.hex"),
    ]


def read_commands(log, build):
    commands = []
    for line in log.splitlines():
        if not line.startswith("avr-"):
            continue
        command = shlex.split(line)
        if command[0] == "avr-size":
            continue
        if command[0] not in TOOLS or not validate_command(command, build):
            raise ValueError(f"Unexpected Rev 6 build command: {line}")
        commands.append(command)

    sources = {command[-1] for command in commands if command[3:4] == ["-c"]}
    if not {f"firmware/lib/{module}.c" for module in HOT_MODULES} <= sources:
        raise ValueError("Rev 6 build log is missing hot module compile commands")
    if len(commands) < 2 or commands[-2][:3] != [
        "avr-gcc", "-o", str(build / "firmware.elf")
    ] or commands[-1][0] != "avr-objcopy":
        raise ValueError("Rev 6 build log is missing the firmware link or HEX conversion")
    return commands


def candidate_command(command, stock, output, candidate, benchmark):
    stock_path = str(stock)
    args = []
    for arg in command:
        if arg in candidate.remove:
            continue
        if arg.startswith(stock_path + os.sep):
            arg = str(output) + arg[len(stock_path):]
        elif arg == "-L" + stock_path:
            arg = "-L" + str(output)
        args.append(arg)

    if command[0] == "avr-gcc":
        compile_source = command[3:4] == ["-c"]
        selected_source = command[-1] in {
            f"firmware/lib/{module}.c" for module in candidate.modules
        }
        if candidate.optimization:
            level = candidate.optimization if not candidate.modules or selected_source else "-Os"
            args[args.index("-O2" if "-O2" in args else "-Os")] = level
        args.extend(flag for flag in candidate.flags if not compile_source or not flag.startswith("-Wl,"))
        if compile_source and benchmark:
            args.append("-DFEAT_BENCHMARK=1")
    return args


def replay(commands, stock, output, candidate, benchmark, toolchain):
    output.mkdir()
    with (output / "commands.log").open("w") as log:
        for command in commands:
            args = candidate_command(command, stock, output, candidate, benchmark)
            args[0] = str(toolchain / args[0])
            if args[1:2] == ["-o"]:
                Path(args[2]).parent.mkdir(parents=True, exist_ok=True)
            print(shlex.join(args), file=log, flush=True)
            subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)


def measurement(output, toolchain):
    elf = output / "firmware.elf"
    hex_file = output / "firmware.hex"
    size = subprocess.check_output([toolchain / "avr-size", elf], text=True, cwd=ROOT)
    text, data, bss = map(int, size.splitlines()[1].split()[:3])
    return text + data, data + bss, hashlib.sha256(hex_file.read_bytes()).hexdigest()


def screen(output, names, matrix, benchmark, temporary):
    core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio")).resolve()
    packages = Path(os.environ.get("PLATFORMIO_PACKAGES_DIR", core / "packages")).resolve()
    toolchain = packages / "toolchain-atmelavr/bin"
    env = os.environ.copy()
    env.update(PLATFORMIO_BUILD_DIR=str(temporary), LC_ALL="C")
    # Use the same packaged compiler as the stock PlatformIO build.
    output.mkdir()
    log_file = output / "platformio.log"
    with log_file.open("w") as log:
        subprocess.run(
            ["pio", "run", "-e", "rev6", "-v"], cwd=ROOT, env=env,
            stdout=log, stderr=subprocess.STDOUT, check=True,
        )
    stock = temporary / "rev6"
    commands = read_commands(log_file.read_text(), stock)
    with (output / "toolchain.txt").open("w") as log:
        subprocess.run([toolchain / "avr-gcc", "--version"], cwd=ROOT, stdout=log, check=True)
    stock_measurement = baseline = measurement(stock, toolchain)
    seen = {}
    with (output / "results.csv").open("w", newline="") as report:
        writer = csv.writer(report)
        writer.writerow([
            "candidate", "flash", "flash_delta", "sram", "sram_delta", "hex_sha256", "duplicate_of",
        ])
        for name in names:
            dest = output / name
            print(f"Building {name}", flush=True)
            replay(commands, stock, dest, matrix[name], benchmark, toolchain)
            flash, sram, checksum = measurement(dest, toolchain)
            if name == "stock":
                baseline = flash, sram, checksum
                if not benchmark and baseline != stock_measurement:
                    raise ValueError("Stock replay differs from the PlatformIO Rev 6 image")
            writer.writerow([
                name, flash, f"{flash - baseline[0]:+}", sram, f"{sram - baseline[1]:+}",
                checksum, seen.get(checksum, ""),
            ])
            report.flush()
            seen.setdefault(checksum, name)


def main():
    matrix = candidates(extended=True)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--list", action="store_true", help="list candidate names")
    parser.add_argument("--output", type=Path, help="new directory for images, logs and results.csv")
    parser.add_argument("--extended", action="store_true", help="include individual optimizer passes and LTO variants")
    parser.add_argument(
        "--candidate", choices=matrix, action="append",
        help="build only this candidate and stock (repeatable)",
    )
    parser.add_argument("--benchmark", action="store_true", help="define FEAT_BENCHMARK=1 for all candidates")
    args = parser.parse_args()
    if args.candidate and args.extended:
        parser.error("choose --extended or individual candidates")
    names = dict.fromkeys(["stock", *(args.candidate or candidates(args.extended))])
    if args.list:
        print(*names, sep="\n")
        return 0
    if args.output is None:
        parser.error("--output is required for a build")
    output = args.output.resolve()
    try:
        with TemporaryDirectory(prefix="z80ctrl-avr-flags-") as temporary:
            screen(output, names, matrix, args.benchmark, Path(temporary))
    except subprocess.CalledProcessError as error:
        print(f"{Path(error.cmd[0]).name} exited with status {error.returncode}. "
              f"See build logs in {output}", file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f"{error}. See build logs in {output}", file=sys.stderr)
        return 1
    print(output / "results.csv")
    return 0


if __name__ == "__main__":
    sys.exit(main())
