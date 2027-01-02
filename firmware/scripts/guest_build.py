"""Build and stage z80ctrl guests with z80asm."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


import sd_catalog


EXAMPLES = ("greet.prg", "args.prg", "cat.prg", "ticks.prg", "clock.prg", "iox.prg")
TESTS = ("z8ctest.prg", "bdostest.com", "cpntest.prg", "dsktest.prg", "aciatest.prg", "cpmtest.com")
RUNTIME = "zsdos.bin"
SIMH_DISKS = ("cpm2.dsk", "app.dsk", "cpm3.dsk")
EMPTY_HARD_DISKS = sd_catalog.EMPTY_HARD_DISKS
PROGRAMS = (*EXAMPLES, *TESTS, RUNTIME)
PROGRAM_SOURCES = {
    **{name: Path("examples") / Path(name).with_suffix(".asm") for name in EXAMPLES},
    **{name: Path("test") / Path(name).with_suffix(".asm") for name in TESTS},
    RUNTIME: Path("zsdos.asm"),
}
INCLUDE = re.compile(r'^\s*include\s+"([^"]+)"', re.I | re.M)


def assemble(target, source, env):
    output = Path(target[0].get_abspath())
    program = Path(source[0].get_abspath())
    assembler = source[1].get_abspath()
    guest_lib = Path(env.subst("$PROJECT_TEST_DIR")).parents[1] / "guest/lib"
    output.parent.mkdir(parents=True, exist_ok=True)
    # Publish only complete binaries, even on a failed incremental build.
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        binary = Path(scratch) / output.name
        result = subprocess.run([assembler, "-I", ".", "-I", str(guest_lib), "-o", str(binary), program.name],
                                cwd=program.parent,
                                env={**os.environ, **env["ENV"]})
        if result.returncode == 0:
            binary.replace(output)
        return result.returncode


def copy_file(target, source, env):
    sd_catalog.copy_with_eol(source[0].get_abspath(), target[0].get_abspath(), crlf=False)


def copy_text_crlf(target, source, env):
    sd_catalog.copy_with_eol(source[0].get_abspath(), target[0].get_abspath(), crlf=True)


def copy_z80asm_source(target, source, env):
    sd_catalog.copy_with_eol(source[0].get_abspath(), target[0].get_abspath(),
                             crlf=True, unquote_include=True)


def make_extract_archive(card_dir, members, expected_sha256):
    def extract(target, source, env):
        sd_catalog.extract_archive(source[0].get_abspath(), card_dir, members, expected_sha256)
    return extract


def write_licenses(target, source, env):
    output = Path(target[0].get_abspath())
    output.parent.mkdir(parents=True, exist_ok=True)
    manifest = sd_catalog.load_manifest(source[0].get_abspath())
    sd_catalog.prune_inactive(output.parents[1], manifest)
    output.write_text(sd_catalog.render_licenses(manifest), encoding="utf-8")


def create_hard_disk(target, source, env):
    """Stage an empty AltairZ80 disk without replacing a user's files."""
    sd_catalog.create_empty_hard_disk(target[0].get_abspath())


def compare(target, source, env):
    """Check the same guest sources with an independently installed SjASMPlus."""
    from SCons.Errors import UserError

    assembler = shutil.which("sjasmplus")
    if not assembler:
        raise UserError("Install sjasmplus on PATH for the optional guest comparison")
    guest = Path(env.subst("$PROJECT_TEST_DIR")).parents[1] / "guest"
    with tempfile.TemporaryDirectory() as scratch:
        for node in source:
            binary = Path(node.get_abspath())
            program = guest / PROGRAM_SOURCES[binary.name]
            other = Path(scratch) / binary.name
            result = subprocess.run([assembler, "--nologo", "-I", ".", "-I", str(guest / "lib"),
                                     f"--raw={other}", program.name], cwd=program.parent)
            if result.returncode:
                return result.returncode
            if other.read_bytes() != binary.read_bytes():
                raise UserError(f"SjASMPlus and z80asm disagree on {binary.name}")
    print(f"All {len(source)} guest binaries match.")
    return 0


def register(env, firmware, assembler, card, stage_card=True):
    """Register the host assembler, guest binaries and SD-card files."""
    from SCons.Action import Action

    guest = firmware.parent / "guest"
    romwbw = guest / "RomWBW"
    output = guest / "build/platformio"

    guest_lib = guest / "lib"

    def includes(node, env, path):
        if not node.name.endswith(".asm"):
            return []
        found = []
        for name in INCLUDE.findall(node.get_text_contents()):
            local = Path(node.dir.get_abspath()) / name
            shared = guest_lib / name
            if local.is_file():
                found.append(node.dir.File(name))
            elif shared.is_file():
                found.append(env.fs.File(str(shared)))
            else:
                found.append(node.dir.File(name))
        return found

    scanner = env.Scanner(function=includes, skeys=[".asm"], recursive=True)
    assemble_action = Action(assemble, "Assemble $TARGET")
    binaries = {}
    for program in PROGRAMS:
        main = guest / PROGRAM_SOURCES[program]
        binaries[program] = env.Command(str(output / program), [str(main), assembler],
                                        assemble_action, source_scanner=scanner)[0]
    if not stage_card:
        return list(binaries.values()), []

    copy = Action(copy_file, "Stage $TARGET")
    staging = [(f"examples/{name}", binaries[name]) for name in EXAMPLES]
    staging.extend((f"tests/{name}", binaries[name]) for name in TESTS)
    staging.extend((
        (RUNTIME, binaries[RUNTIME]),
        ("font.bin", str(guest / "assets/FONT.BIN")),
        ("simhboot.bin", str(guest / "assets/SIMHBOOT.BIN")),
        ("simh/simhboot.txt", str(guest / "assets/SIMHBOOT.TXT")),
        ("docs/zsdos/zsdos.asm", str(guest / "zsdos.asm")),
        ("docs/zsdos/license.txt", str(romwbw / "Source/ZSDOS/license.txt")),
    ))
    staging.extend((f"simh/{name}", str(guest / "assets" / name.upper())) for name in SIMH_DISKS)
    disk_action = Action(create_hard_disk, "Create $TARGET")
    card_nodes = []
    for disk in EMPTY_HARD_DISKS:
        node = env.Command(str(card / "simh" / disk), [], disk_action)
        env.Precious(node)
        card_nodes.extend(node)
    for relative, source in staging:
        card_nodes.extend(env.Command(str(card / relative), source, copy))

    manifest = sd_catalog.load_manifest()
    copy_crlf = Action(copy_text_crlf, "Stage $TARGET")
    copy_z80asm = Action(copy_z80asm_source, "Stage $TARGET")
    actions = {"binary": copy, "crlf": copy_crlf, "z80asm": copy_z80asm}
    for relative, source, mode in sd_catalog.iter_staged_entries(manifest, firmware.parent, romwbw):
        # Use fs.File so SCons does not expand '$' in filenames like $exec.com.
        card_nodes.extend(env.Command(env.fs.File(str(card / relative)),
                                      env.fs.File(str(source)),
                                      actions[mode]))
    for src, members, expected_sha in sd_catalog.iter_staged_archives(manifest, firmware.parent):
        targets = [env.fs.File(str(card / dest)) for dest, _ in members]
        card_nodes.extend(env.Command(
            targets,
            [env.fs.File(str(src))],
            Action(make_extract_archive(card, members, expected_sha), f"Extract {src.name}"),
        ))
    card_nodes.extend(env.Command(
        str(card / "docs/licenses.txt"),
        [str(sd_catalog.DEFAULT_MANIFEST), str(Path(sd_catalog.__file__).resolve())],
        Action(write_licenses, "Generate $TARGET"),
    ))
    return list(binaries.values()), card_nodes
