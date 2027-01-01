"""Delegate the optional ROM and disk build to the pinned RomWBW checkout."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROM = "RCZ80_z80ctrl_ram"
SIMH_ROM = "SBC_simh_z80ctrl"
DISK = "hd1k_combo.img"


def build_unix(root):
    make = "gmake" if sys.platform == "darwin" and shutil.which("gmake") else "make"
    for directory, *args in (("Tools",), ("Source", "shared"),
                             ("Source/HBIOS", f"ROM={ROM}"),
                             ("Source/HBIOS", f"ROM={SIMH_ROM}"),
                             ("Source/Images",)):
        subprocess.run([make, "-C", directory, *args], cwd=root, check=True)


def build_windows(root, launcher):
    # BuildShared runs CP/NET's python3 command without CALL. A .cmd shim
    # would skip all remaining archive steps when control transfers to it.
    process = dict(os.environ, COPYCMD="/Y", Z80CTRL_PYTHON=sys.executable)
    process["PATH"] = str(launcher.parent) + os.pathsep + process["PATH"]
    shell = process.get("COMSPEC", "cmd.exe")
    outputs = [root / "Binary" / name for name in (f"{ROM}.rom", f"{SIMH_ROM}.rom", DISK)]
    previous = {path: path.stat().st_mtime_ns for path in outputs if path.exists()}
    for command in (["BuildShared.cmd"],
                    ["BuildROM.cmd", "RCZ80", "z80ctrl_ram", ROM],
                    ["BuildROM.cmd", "SBC", "simh_z80ctrl", SIMH_ROM],
                    ["BuildImages.cmd"]):
        subprocess.run([shell, "/d", "/c", "call", *command], cwd=root / "Source",
                       stdin=subprocess.DEVNULL, env=process, check=True)
    # BuildDsk.ps1 exits successfully even when its final COPY fails.
    for path in outputs:
        if path.stat().st_mtime_ns == previous.get(path):
            raise RuntimeError(f"RomWBW did not update {path}")


def stage(root, destination):
    binary = root / "Binary"
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
    files = {
        "romwbw.rom": binary / f"{ROM}.rom",
        "simh.rom": binary / f"{SIMH_ROM}.rom",
        "hd0.img": binary / DISK,
        "license.txt": root / "LICENSE",
        "gpl3.txt": binary / "GPL-3.0.txt",
    }
    slices = (root / "Source/Images/combo.def").read_text().splitlines()
    count = sum(bool(line.strip()) and not line.lstrip().startswith("#") for line in slices)
    expected = (binary / "hd1k_prefix.dat").stat().st_size + count * 8 * 1024 * 1024
    if (files["hd0.img"].stat().st_size != expected
            or not files["romwbw.rom"].stat().st_size
            or not files["simh.rom"].stat().st_size):
        raise RuntimeError("Incomplete RomWBW ROM or combo disk")

    # Prepare all six files before replacing any staged copy. Leave other
    # files in the destination alone, including extra user disk images.
    destination.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination) as tmp:
        for name, path in files.items():
            shutil.copyfile(path, Path(tmp) / name)
        manifest = f"RomWBW source and build files\nhttps://github.com/jblang/RomWBW/tree/{revision}\n"
        (Path(tmp) / "source.txt").write_bytes(manifest.encode("ascii"))
        for name in (*files, "source.txt"):
            (Path(tmp) / name).replace(destination / name)


def register(env, host, firmware, build, card):
    root = firmware.parent / "guest/RomWBW"
    dependencies = []
    if sys.platform == "win32":
        folder = build / "romwbw"
        obj = host.Object(str(folder / "python3"), str(firmware / "scripts/python3.c"))
        dependencies = host.Program(str(folder / "python3"), obj)

    def run(target, source, env):
        try:
            for config in (ROM, SIMH_ROM):
                if not (root / f"Source/HBIOS/Config/{config}.asm").is_file():
                    raise RuntimeError("Initialize RomWBW with 'git submodule update --init guest/RomWBW'")
            if sys.platform == "win32":
                build_windows(root, Path(source[0].get_abspath()))
            else:
                build_unix(root)
            stage(root, card / "romwbw")
        except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
            print(f"RomWBW build failed. {error}", file=sys.stderr)
            return 1
        return 0

    title = "Build and stage RomWBW"
    return env.AddCustomTarget("romwbw", dependencies, env.Action(run, title), title=title)
