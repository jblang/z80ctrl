"""Drive the interactive launcher through a POSIX pseudoterminal."""

from contextlib import contextmanager
import errno
import faulthandler
import hashlib
import os
from pathlib import Path
import pty
import re
import select
import shutil
import signal
import subprocess
import sys
import termios
import time

from .fixtures import require


PROMPT = b"Z:\\>"
LAUNCHER = Path(__file__).resolve().parents[1] / "run_integration.py"


def open_pty():
    if hasattr(os, "posix_openpt") and hasattr(os, "ptsname"):
        master = os.posix_openpt(os.O_RDWR | os.O_NOCTTY)
        try:
            os.grantpt(master)
            os.unlockpt(master)
            slave = os.open(os.ptsname(master), os.O_RDWR | os.O_NOCTTY)
        except BaseException:
            os.close(master)
            raise
    else:
        master, slave = pty.openpty()
    os.set_blocking(master, False)
    return master, slave


def terminal_mode(fd):
    mode = termios.tcgetattr(fd)
    # macOS/BSD sets the transient kernel state bit PENDIN when returning to ICANON.
    mode[3] &= ~getattr(termios, "PENDIN", 0)
    return mode


class Console:
    def __init__(self, master, log):
        self.master = master
        self.log = log
        self.pending = b""

    def expect(self, marker, keys=b""):
        deadline = time.monotonic() + 30
        pending_write = memoryview(keys)
        while pending_write:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([], [self.master], [], remaining)[1]:
                raise RuntimeError(f"Timed out writing {keys!r} to PTY")
            try:
                written = os.write(self.master, pending_write)
            except BlockingIOError:
                time.sleep(0.01)
                continue
            pending_write = pending_write[written:]
        while marker not in self.pending:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([self.master], [], [], remaining)[0]:
                raise RuntimeError(f"Waiting for {marker!r} in {self.pending[-1000:]!r}")
            try:
                chunk = os.read(self.master, 4096)
            except BlockingIOError:
                time.sleep(0.01)
                continue
            except OSError as error:
                if error.errno == errno.EIO:
                    chunk = b""
                else:
                    raise
            if not chunk:
                time.sleep(0.01)
                continue
            self.log.write(chunk)
            self.pending += chunk.replace(b"\r", b"")
        output, _, self.pending = self.pending.partition(marker)
        return output

    def command(self, line):
        output = self.expect(PROMPT, line + b"\r")
        echo, _, reply = output.partition(b"\n")
        require(echo == line, Path(self.log.name), f"single echo of {line!r}", output)
        return reply


@contextmanager
def session(runner, card, name, image=None, interrupt=None, failure=False):
    print("Running", name, flush=True)
    log = card.parent / (name + ".log")
    command = [sys.executable, LAUNCHER, "--interactive", "--runner", runner, "--card", card]
    if image:
        command.extend(["--image", image])
    scratch = card.parent / "launcher-tmp"
    scratch.mkdir(exist_ok=True)
    master, slave = open_pty()
    faulthandler.dump_traceback_later(180, exit=True)
    try:
        saved = terminal_mode(slave)
        with log.open("wb") as output, subprocess.Popen(
                command, stdin=slave, stdout=slave, stderr=slave, start_new_session=True,
                env=dict(os.environ, TMPDIR=str(scratch))) as process:
            try:
                console = Console(master, output)
                yield console
                if interrupt:
                    # Interrupt both the launcher and the CPU loop, as a shell would.
                    os.killpg(process.pid, interrupt)
                elif not failure:
                    console.expect(b"QuIt\n", b"QuIt\r")
                result = process.wait(timeout=10)
            finally:
                if process.poll() is None:
                    try:
                        os.killpg(process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
        expected = (-interrupt, 128 + interrupt) if interrupt else (int(failure),)
        require(result in expected, log, f"launcher exit in {expected}", result)
        actual = terminal_mode(slave)
        require(actual == saved, log, f"restored terminal mode {saved}", (actual, log.read_bytes()[-500:]))
        require(not any(scratch.iterdir()), log, "temporary image removed", list(scratch.iterdir()))
    finally:
        faulthandler.cancel_dump_traceback_later()
        os.close(master)
        os.close(slave)


def check_greet(console, image, program):
    console.command(b"loadbin 1000 /examples/greet.prg 6")
    console.command(b"break opfetch 1000")
    reply = console.command(b"debug 1000")
    require(not reply, image, "silent breakpoint with watches off", reply)
    console.command(b"break opfetch")
    console.command(b"watch opfetch")
    reply = console.command(b"step")
    require(b"01003 21 " in reply and b"opfetch break at 1003" in reply, image, "one step", reply)
    reply = console.command(b"run")
    require(reply.count(b"Hello from my program!") == 1, image, "one greeting", reply)

    # The library's entry addresses change when its routines change.
    code = program.read_bytes()
    require(code[12] == 0xcd, image, "GREET calls the console routine", code[:16])
    target = f"{int.from_bytes(code[13:15], 'little'):04x}".encode()
    for pc in (b"0000", b"1000", b"1003", b"1006", target):
        reply = console.command(b"debug 1000" if pc == b"0000" else b"c")
        require(reply.endswith(b"opfetch break at " + pc + b"\n"), image, f"stop at {pc!r}", reply)

    console.command(b"break off")
    console.command(b"watch off")
    console.command(b"watch iord")
    console.command(b"watch iowr")
    console.command(b"watch opfetch 1009")
    console.command(b"watch halt on")
    reply = console.command(b"debug 1000")
    expected = []
    for byte in b"Hello from my program!\r\n":
        expected.extend([(f"{byte:02x}10", "02", "rd"), (f"{byte:02x}11", f"{byte:02x}", "wr")])
    samples = re.findall(r"\t(\w{4}) (\w{2}) .*iorq\s+(rd|wr)\s+wait", reply.decode())
    require(samples == expected, image, "one ACIA status read per greeting byte", reply)
    require(b"01009 76 " in reply and reply.endswith(b"halt\nbreaking due to halt signal\n"),
            image, "GREET halted at 1009h", reply)
    console.command(b"watch off")


def check_boots(console, image):
    page = b"Press RETURN to Continue"
    try:
        idle = float(os.environ.get("Z80CTRL_BOOT_IDLE", "0.2"))
        if not 0 <= idle < float("inf"):
            raise ValueError
    except ValueError:
        raise RuntimeError("Z80CTRL_BOOT_IDLE must be a nonnegative number of seconds.") from None
    for selection, version in ((b"1.0", b"CP/M-80 v2.2"), (b"1.3", b"CP/M v3.0 [BANKED]")):
        console.expect(b"Boot [H=Help]:", b"romwbw\r")
        # Leave the guest polling with no keys queued before choosing a disk.
        time.sleep(idle if selection == b"1.0" else 0.2)
        boot = console.expect(b"A>", selection + b"\r")
        require(version in boot, image, version, boot)
        reply = console.expect(b"A>", b"\x03")
        require(b"^C" in reply, image, "guest Ctrl+C", reply)
        directory = console.expect(b"A>" if selection == b"1.0" else page, b"DIR\r")
        require(b"A: " in directory and b" COM" in directory, image, "CP/M directory", directory)
        if selection == b"1.3":
            console.expect(b"A>", b"\r")
        console.expect(PROMPT, b"\x1d")
        listing = console.command(b"ls")
        require(b"ROMWBW/" in listing, image, "monitor after halt", listing)

    console.command(b"break key ^E")
    console.expect(b"run\n", b"run\r")
    console.expect(page, b"DIR\r")
    console.expect(PROMPT, b"\x05")
    console.command(b"ls")


def run(workdir, runner, card, packaged):
    source = workdir / "terminal-card"
    source.mkdir()
    (source / "SOURCE.TXT").write_bytes(b"saved contents\r\n")
    image = workdir / "session.img"
    for name, sig in (("terminal-interrupt", signal.SIGINT), ("terminal-terminate", signal.SIGTERM)):
        with session(runner, source, name, interrupt=sig) as console:
            console.expect(PROMPT)
            console.command(b"poke 0 3e 4b d3 11 18 fe")
            console.expect(b"run 0\nK", b"run 0\r")

    bad = workdir / "invalid.img"
    bad.write_bytes(b"invalid disk")
    with session(runner, source, "terminal-mount", bad, failure=True) as console:
        console.expect(b"Cannot mount FAT image")

    if card:
        (source / "examples").mkdir()
        shutil.copyfile(card / "examples/greet.prg", source / "examples/GREET.PRG")
        shutil.copyfile(card / "tests/z8ctest.prg", source / "Z8CTEST.PRG")
        (source / "AUTOEXEC.Z8C").write_bytes(b"/examples/greet.prg\n")
    if packaged:
        (source / "romwbw").mkdir()
        for name in ("romwbw.rom", "hd0.img"):
            shutil.copyfile(card / "romwbw" / name, source / "romwbw" / name)

    def contents():
        return {path: hashlib.sha256(path.read_bytes()).digest()
                for path in source.rglob("*") if path.is_file()}

    original = contents()
    with session(runner, source, "terminal", image) as console:
        startup = console.expect(PROMPT)
        # A second FatFs mount would cache the same directory and allocation
        # table. Check that it is refused before it can write to the image.
        other = subprocess.run([runner, image, "interactive"], input=b"quit\r",
                               capture_output=True, timeout=10)
        require(other.returncode == 1 and b"Cannot lock FAT image" in other.stderr and not other.stdout,
                image, "exclusive image access", other)
        if card:
            require(b"Hello from my program!" in startup and b"autoexec.z8c>" not in startup,
                    image, "startup greeting", startup)
        listing = console.expect(PROMPT, b"lx\x7fs\r")
        require(listing.startswith(b"lx\b \bs\n") and b"SOURCE.TXT" in listing, image, "Backspace", listing)
        help_text = console.command(b"help")
        require(b"quit\tclose the disk image" in help_text, image, "host quit help", help_text)
        reply = console.command(b"help copy")
        require(reply == b"copy [/s] [/y] <from> <to>\ncopy files or directories (alias cp)\n",
                image, "help copy", reply)
        reply = console.command(b"help quit")
        require(reply == b"quit\nclose the disk image and exit the host monitor\n",
                image, "help quit", reply)
        reply = console.command(b"help bogus")
        require(reply == b"unknown command: bogus\n", image, "help bogus", reply)
        reply = console.command(b"quit now")
        require(b"usage: quit" in reply, image, "reject extra quit arguments", reply)
        console.command(b"copy SOURCE.TXT SAVED.TXT")
        console.command(b"poke 0 db 10 e6 01 28 fa db 11 d3 11 18 f4")
        console.expect(b"run 0\n\x03\x1c", b"run 0\r\x03\x1c")
        console.expect(PROMPT, b"\x1d")
        if card:
            check_greet(console, image, source / "examples/GREET.PRG")
            for _ in range(2):
                reply = console.command(b"z8ctest")
                require(b"PASS: iox_selectors" in reply and b", 0 failed," in reply, image,
                        "repeat FAT, SIMH and byte-port checks in one session", reply)
        if packaged:
            check_boots(console, image)

    with session(runner, source, "terminal-reopen", image) as console:
        console.expect(PROMPT)
        reply = console.command(b"type SAVED.TXT")
        require(reply == b"saved contents\n", image, "copy persisted in the image", reply)
    require(contents() == original, image, "unchanged source card", source)
