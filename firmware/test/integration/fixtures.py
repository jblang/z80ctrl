"""Create and inspect disposable images independently of FatFs."""

import os
from pathlib import Path, PurePath
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


MTOOLS_COMMANDS = ("mformat", "mmd", "mcopy", "mdir", "mtype")
MTOOLS = os.environ.get("Z80CTRL_MTOOLS") or shutil.which("mtools")


def missing_mtools():
    """Return the missing executables needed for the FAT fixtures."""
    if MTOOLS:
        return [] if Path(MTOOLS).is_file() else [MTOOLS]
    return [name for name in MTOOLS_COMMANDS if not shutil.which(name)]


def mtools(command, image, *args, missing=False):
    """Pass host files as Path objects and mtools options and image paths as strings."""
    windows_tool = MTOOLS and sys.platform == "win32"
    if windows_tool and command == "mtype":
        # Reading a copied file avoids CRT newline translation on stdout.
        with TemporaryDirectory(prefix="z80ctrl-mtype-") as scratch:
            payload = Path(scratch) / "payload.bin"
            mtools("mcopy", image, *args, payload, missing=missing)
            return None if missing else payload.read_bytes()

    prefix = [MTOOLS, "-c", command] if MTOOLS else [command]
    cwd = None
    if windows_tool and command == "mcopy":
        # Hide Windows drive letters from mcopy. Windows also considers
        # "::/NAME" absolute, so only relativize the host file operands.
        cwd = next((arg.parent for arg in args if isinstance(arg, PurePath)), None)
        args = [arg.relative_to(cwd) if isinstance(arg, PurePath) else arg for arg in args]
    argv = [*prefix, "-i", str(image), *map(str, args)]
    result = subprocess.run(argv, cwd=cwd, capture_output=True, timeout=20, env={**os.environ, "LC_ALL": "C"})
    output = result.stdout + result.stderr
    if missing and result.returncode == 1 and b"not found" in output.lower():
        return
    if missing or result.returncode != 0:
        detail = output.decode(errors="replace")
        expected = "missing path" if missing else "success"
        raise RuntimeError(f"{' '.join(argv)} expected {expected}, got {result.returncode}\n{detail}")
    return result.stdout


def require(condition, image, expected, output):
    if not condition:
        raise RuntimeError(f"{image.stem}: expected {expected}\n{output}")
