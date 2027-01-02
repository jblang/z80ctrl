"""Build pinned upstream releases with the PlatformIO host compiler."""

from hashlib import sha256
from http.client import HTTPException
from io import BytesIO
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
from urllib.request import urlopen

from SCons.Errors import UserError


Z80ASM = (
    "https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz",
    "67fba9940582cddfa70113235818fb52d81e5be3db483dfb0816acb330515f64",
)
MTOOLS = (
    "https://ftp.gnu.org/gnu/mtools/mtools-4.0.50.tar.gz",
    "7f078accae7551c6b3a316ccd8296357329f7bbbc09583dcd1a2bbaeb081a7a4",
)
ZXCC_SOURCES = (
    "zxcc", "cpmdrv", "cpmglob", "cpmparse", "cpmredir", "drdos",
    "util", "xlt", "zxbdos", "zxcbdos", "zxdbdos", "z80", "track",
)


def unpack(release, firmware, build):
    """Share downloads across environments, with private sources in each build."""
    url, digest = release
    archive = firmware / ".pio/downloads" / url.rsplit("/", 1)[1]
    source = build / archive.name.removesuffix(".tar.gz")
    try:
        cached = archive.is_file()
        if cached:
            data = archive.read_bytes()
        else:
            print(f"Downloading {url}")
            with urlopen(url, timeout=60) as response:
                data = response.read()
        if sha256(data).hexdigest() != digest:
            location = archive if cached else url
            hint = " Remove the file and retry." if cached else ""
            raise UserError(f"SHA-256 mismatch for {location}. Expected {digest}.{hint}")
        if not cached:
            archive.parent.mkdir(parents=True, exist_ok=True)
            with TemporaryDirectory(dir=archive.parent) as tmp:
                download = Path(tmp) / archive.name
                download.write_bytes(data)
                download.replace(archive)
        if not source.is_dir():
            build.mkdir(parents=True, exist_ok=True)
            with TemporaryDirectory(dir=build) as tmp:
                with tarfile.open(fileobj=BytesIO(data), mode="r:gz") as package:
                    if hasattr(tarfile, "data_filter"):
                        package.extraction_filter = tarfile.data_filter
                    package.extractall(tmp)
                (Path(tmp) / source.name).rename(source)
    except (OSError, HTTPException, tarfile.TarError) as error:
        raise UserError(f"Cannot prepare {url} ({error}). "
                        f"Download it to {archive} for offline builds.") from error
    return source


def z80asm(env, firmware, build):
    source = unpack(Z80ASM, firmware, build)
    output = build / "z80asm"
    version = (source / "VERSION").read_text().strip()
    tool = env.Clone()
    tool.Replace(CCFLAGS=["-O0"], CPPPATH=[str(source / "gnulib")],
                 CPPDEFINES=[("VERSION", rf'\"{version}\"')])
    objects = []
    for name in ("z80asm", "expressions", "gnulib/getopt", "gnulib/getopt1"):
        objects.extend(tool.Object(str(output / name), str(source / (name + ".c"))))
    return tool.Program(str(output / "z80asm"), objects)[0]


def configure_mtools(target, source, env):
    directory = Path(target[0].get_abspath()).parent
    configure = os.path.relpath(source[0].get_abspath(), directory)
    return subprocess.run(["sh", configure, "--quiet", "--without-x", "--disable-floppyd",
                           "--disable-xdf"], cwd=directory,
                          env=dict(os.environ, CC=env.subst("$CC"))).returncode


def mtools(env, firmware, build):
    source = unpack(MTOOLS, firmware, build)
    output = build / "mtools"
    tool = env.Clone()
    tool.Replace(CCFLAGS=["-O2", "-std=gnu11"],
                 CPPDEFINES=["HAVE_CONFIG_H", ("SYSCONFDIR", r'\"/usr/local/etc\"')])
    windows = env["PIOPLATFORM"] == "windows_x86"
    if windows:
        # The pinned MinGW target has a fixed ABI. No shell or configure on Windows.
        tool.Append(CPPDEFINES=["OS_mingw32"], CPPPATH=[str(firmware / "scripts/mingw")])
    else:
        config = tool.Command(str(output / "config.h"),
                              [str(source / name) for name in ("configure", "config.h.in")],
                              tool.Action(configure_mtools, "Configure GNU mtools ($CC)"))
        tool.Append(CPPPATH=[str(output)])
        if sys.platform == "darwin":
            tool.Append(LIBS=["iconv"])
        elif sys.platform.startswith("linux"):
            tool.Append(CPPDEFINES=["OS_linux_gnu"])

    # Follow the release's object list, excluding optional XDF and floppyd drivers.
    makefile = (source / "Makefile.in").read_text()
    names = makefile.split("OBJS_MTOOLS = ", 1)[1].split("\n\n", 1)[0].split()
    objects = []
    for name in names:
        if name.endswith(".o"):
            objects.extend(tool.Object(str(output / name), str(source / Path(name).with_suffix(".c"))))
    if not windows:
        tool.Depends(objects, config)
    return tool.Program(str(output / "mtools"), objects)[0]


def copy_tool_file(target, source, env):
    destination = Path(target[0].get_abspath())
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source[0].get_abspath(), destination)


def zxcc(env, firmware, build):
    """Build or select RomWBW's zxcc CP/M emulator for SLR Z80ASM/SLRNK."""
    romwbw_tools = firmware.parent / "guest/RomWBW/Tools"
    if env["PIOPLATFORM"] == "windows_x86":
        return env.fs.File(str(romwbw_tools / "zxcc/zxcc.exe"))

    source = romwbw_tools / "unix/zxcc"
    output = build / "zxcc"
    suffix = "darwin" if sys.platform == "darwin" else "linux"
    tool = env.Clone()
    # Do not add source to CPPPATH: unix/zxcc/dirent.h is a Windows-only shim
    # that includes <io.h> and would shadow the system <dirent.h>.
    tool.Replace(CCFLAGS=["-O2"], CPPPATH=[str(output)], CPPDEFINES=[])
    copy_action = tool.Action(copy_tool_file, "Copy $TARGET")
    config = tool.Command(str(output / "config.h"), str(source / f"config.h.{suffix}"), copy_action)
    bios = tool.Command(str(output / "bios.bin"), str(source / "cpm/bios.bin"), copy_action)
    objects = []
    for name in ZXCC_SOURCES:
        objects.extend(tool.Object(str(output / name), str(source / (name + ".c"))))
    tool.Depends(objects, config)
    program = tool.Program(str(output / "zxcc"), objects)[0]
    tool.Depends(program, bios)
    return program
