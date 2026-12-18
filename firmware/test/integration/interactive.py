"""Run the monitor with the terminal attached directly to the host executable."""

from contextlib import contextmanager
import os
import subprocess
import sys

from .fixtures import mtools


def seed(card, image):
    files = sorted(card.iterdir())
    if not files:
        raise RuntimeError(f"Empty card directory: {card}")
    # Keep other monitors out until mtools finishes. On Windows the open
    # writer already excludes the runner's _SH_DENYWR mount.
    sectors = 131072  # 64 MiB, including room for the packaged combo disk.
    disk = image.open("xb")
    try:
        with disk:
            if os.name == "posix":
                import fcntl
                fcntl.flock(disk, fcntl.LOCK_EX)
            disk.truncate(sectors * 512)
            mtools("mformat", image, "-T", str(sectors), "::")
            mtools("mcopy", image, "-s", *files, "::/")
    except BaseException:
        image.unlink()
        raise


@contextmanager
def terminal():
    # PlatformIO may pipe stdout through its build log. Reopen the input
    # terminal for output and restore its mode even if the C runner aborts.
    if not sys.stdin.isatty():
        yield None
    elif os.name == "nt":
        import ctypes
        from ctypes.wintypes import DWORD, HANDLE
        import msvcrt

        handle = HANDLE(msvcrt.get_osfhandle(sys.stdin.fileno()))
        kernel = ctypes.windll.kernel32
        mode = DWORD()
        if not kernel.GetConsoleMode(handle, ctypes.byref(mode)):
            raise ctypes.WinError()
        # Disable processed input (Ctrl+C), line buffering and echo.
        with open("CONOUT$", "wb", buffering=0) as output:
            try:
                if not kernel.SetConsoleMode(handle, mode.value & ~0x07):
                    raise ctypes.WinError()
                yield output
            finally:
                if not kernel.SetConsoleMode(handle, mode):
                    raise ctypes.WinError()
    else:
        import signal
        import termios

        def terminate(signum, frame):
            # Unwind subprocess.run and the terminal and image cleanup blocks.
            raise SystemExit(128 + signum)

        fd = sys.stdin.fileno()
        saved = termios.tcgetattr(fd)
        mode = termios.tcgetattr(fd)
        mode[0] &= ~(termios.IXON | termios.ICRNL | termios.INLCR | termios.IGNCR)
        mode[3] &= ~(termios.ICANON | termios.ECHO | termios.ISIG | termios.IEXTEN)
        mode[6][termios.VMIN] = 1
        mode[6][termios.VTIME] = 0
        with os.fdopen(os.open(os.ttyname(fd), os.O_WRONLY | os.O_NOCTTY), "wb", buffering=0) as output:
            previous = {sig: signal.signal(sig, terminate)
                        for sig in (signal.SIGINT, signal.SIGTERM)}
            try:
                termios.tcsetattr(fd, termios.TCSANOW, mode)
                yield output
            finally:
                try:
                    termios.tcsetattr(fd, termios.TCSANOW, saved)
                finally:
                    for sig, handler in previous.items():
                        signal.signal(sig, handler)


def run(runner, card, image):
    card = card.resolve()
    image = image.resolve()
    if card in image.parents:
        raise RuntimeError("Choose a session image outside the source card.")
    if not image.exists():
        seed(card, image)
    if not image.is_file():
        raise RuntimeError(f"Expected a regular image file: {image}")
    with terminal() as output:
        return subprocess.run([runner, image, "interactive"], stdout=output).returncode
