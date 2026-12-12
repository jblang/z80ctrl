"""Build and stage z80ctrl guests with z80asm."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


EXAMPLES = ("greet.prg", "args.prg", "cat.prg", "ticks.prg", "clock.prg", "iox.prg")
TESTS = ("z8ctest.prg", "bdostest.com", "cpntest.prg", "dsktest.prg", "aciatest.prg", "cpmtest.com")
RUNTIME = "zsdos.bin"
PROGRAMS = (*EXAMPLES, *TESTS, RUNTIME)
INCLUDE = re.compile(r'^\s*include\s+"([^"]+)"', re.I | re.M)


def assemble(target, source, env):
    output = Path(target[0].get_abspath())
    program = Path(source[0].get_abspath())
    assembler = source[1].get_abspath()
    output.parent.mkdir(parents=True, exist_ok=True)
    # Publish only complete binaries, even on a failed incremental build.
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        binary = Path(scratch) / output.name
        result = subprocess.run([assembler, "-I", ".", "-o", str(binary), program.name],
                                cwd=program.parent,
                                env={**os.environ, **env["ENV"]})
        if result.returncode == 0:
            binary.replace(output)
        return result.returncode


def copy_file(target, source, env):
    output = Path(target[0].get_abspath())
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source[0].get_abspath(), output)


def register(env, firmware, assembler, card):
    """Register the host assembler, guest binaries and SD-card files."""
    from SCons.Action import Action

    guest = firmware.parent / "guest"
    romwbw = guest / "RomWBW"
    output = guest / "build/platformio"

    def includes(node, env, path):
        if not node.name.endswith(".asm"):
            return []
        return [node.dir.File(name) for name in INCLUDE.findall(node.get_text_contents())]

    scanner = env.Scanner(function=includes, skeys=[".asm"], recursive=True)
    assemble_action = Action(assemble, "Assemble $TARGET")
    binaries = {}
    for program in PROGRAMS:
        main = (guest / program).with_suffix(".asm")
        binaries[program] = env.Command(str(output / program), [str(main), assembler],
                                        assemble_action, source_scanner=scanner)[0]

    copy = Action(copy_file, "Stage $TARGET")
    staging = [(f"examples/{name}", binaries[name]) for name in EXAMPLES]
    staging.extend((f"tests/{name}", binaries[name]) for name in TESTS)
    staging.extend((
        (RUNTIME, binaries[RUNTIME]),
        ("FONT.BIN", str(guest / "assets/FONT.BIN")),
        ("SIMHBOOT.BIN", str(guest / "assets/SIMHBOOT.BIN")),
        ("SIMHBOOT.TXT", str(guest / "assets/SIMHBOOT.TXT")),
        ("ZSDOS/SOURCE/ZSDOS.ASM", str(guest / "zsdos.asm")),
        ("ZSDOS/SOURCE/LICENSE.TXT", str(romwbw / "Source/ZSDOS/license.txt")),
    ))
    card_nodes = []
    for relative, source in staging:
        card_nodes.extend(env.Command(str(card / relative), source, copy))
    return list(binaries.values()), card_nodes
