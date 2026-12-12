"""Create and inspect disposable images independently of FatFs."""

import os
import subprocess


def mtools(command, image, *args, missing=False):
    argv = [command, "-i", str(image), *map(str, args)]
    result = subprocess.run(argv, capture_output=True, timeout=20, env={**os.environ, "LC_ALL": "C"})
    if missing and result.returncode == 1 and b"not found" in result.stderr.lower():
        return
    if missing or result.returncode != 0:
        detail = (result.stdout + result.stderr).decode(errors="replace")
        expected = "missing path" if missing else "success"
        raise RuntimeError(f"{' '.join(argv)} expected {expected}, got {result.returncode}\n{detail}")
    return result.stdout


def require(condition, image, expected, output):
    if not condition:
        raise RuntimeError(f"{image.stem}: expected {expected}\n{output}")
