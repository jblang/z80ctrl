"""Prompt-driven Rev 6 console with exclusive UART ownership and bounded waits."""

from contextlib import contextmanager
import os
from pathlib import Path
import re
import select
import subprocess
import sys
import termios
import time

from .media import MARK, require


MONITOR = rb"(?:^|(?<=[\r\n]))Z:(\\[^\r\n>]*)>"
MENU = rb"Boot \[H=Help\]:"
CPM = rb"(?:^|[\r\n])A[0-9]*>"
HALT = b"\x1d"


class Console:
    def __init__(self, reader, writer, log, trace, serial=False):
        self.reader = reader
        self.writer = writer
        self.log = log
        self.trace = trace
        self.serial = serial
        self.pending = b""
        self.cwd = None
        self.started = time.monotonic()
        self.last_send = self.started

    def note(self, text):
        print(f"{time.monotonic()-self.started:9.3f} {text}", file=self.trace, flush=True)

    def send(self, line, guest=False):
        self.cwd = None
        self.note(f"> {line!r}")
        if isinstance(line, str):
            data = line.encode("ascii")
            require(len(data) <= 79, "Command too long")
            if guest and self.serial:
                # The polled guest console can drop a pasted line at 115200 baud.
                for c in data:
                    self.writer.write(bytes([c]))
                    time.sleep(0.012)
            else:
                self.writer.write(data)
            line = b"\r"
        self.last_send = time.monotonic()
        self.writer.write(line)
        self.writer.flush()

    def expect(self, pattern, timeout=15):
        deadline = time.monotonic() + timeout
        while True:
            match = re.search(pattern, self.pending)
            if match:
                reply = self.pending[:match.start()]
                self.pending = self.pending[match.end():]
                if pattern == MONITOR:
                    self.cwd = match[1].decode("ascii").replace("\\", "/")
                self.note(f"< {match[0]!r}")
                return reply.replace(b"\r", b"")
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([self.reader], [], [], left)[0]:
                raise TimeoutError(f"Waiting for {pattern!r}, received {self.pending[-300:]!r}")
            chunk = os.read(self.reader.fileno(), 4096)
            require(chunk, "Console disconnected")
            self.log.write(chunk)
            self.pending += chunk
            require(len(self.pending) < 1024 * 1024, "Excessive output waiting for prompt")

    def monitor(self, line, expected=None, timeout=15):
        require(self.cwd, f"Cannot send {line!r} outside the monitor")
        before = self.cwd
        self.send(line)
        out = self.expect(MONITOR, timeout)
        echo, _, reply = out.partition(b"\n")
        wanted = line[3:] if line.startswith("cd ") else before
        require(echo == line.encode() and self.cwd == wanted, f"{line}: {out!r} at {self.cwd}")
        if (line in ("dir", "ls") or line.startswith(("dir ", "ls "))) and reply.strip() == b"file not found":
            return b""
        require(not re.search(rb"(?im)^(?:error|invalid|unknown|failed|fail:|file not found)(?:[ :]|$)", reply),
                f"{line}: {reply!r}")
        if expected is not None:
            require(expected in reply, f"{line}: missing {expected!r} in {reply!r}")
        return reply

    def quiet(self, *lines):
        for line in lines:
            reply = self.monitor(line)
            require(not reply.strip(), f"{line}: {reply!r}")

    def listing(self, path=""):
        listing = self.monitor(("ls " + path).strip())
        if not listing:
            return set()
        names, count = listing.rstrip().rsplit(b"\n", 1)
        # Wide ls prints 13-byte columns. A full 8.3 directory name and
        # its backslash leave no space before the next entry.
        files = {row[i:i+13].rstrip().decode("cp437").upper().replace("\\", "/")
                 for row in names.splitlines() for i in range(0, len(row), 13)}
        require(count == f"{len(files)} item(s)".encode(), f"Invalid listing {listing!r}")
        return files

    def guest(self, line, expected=None, prompt=CPM):
        self.send(line, guest=True)
        out = self.expect(prompt, 40)
        elapsed = time.monotonic() - self.last_send
        require(not re.search(rb"(?im)error|(?:BDOS|NDOS) err|invalid (?:drive|disk)|"
                              rb"not found|already exists|\?\s*$", out), f"{line}: {out[-240:]!r}")
        if expected:
            require(expected in out, f"{line}: missing {expected!r} in {out[-250:]!r}")
        return out, elapsed

    def transfer(self, directory, names, upload, timeout=60):
        """Pass the open TTY to lrzsz. Keep its diagnostics separate from UART data."""
        require(self.serial and self.cwd and not self.pending, "Console not ready for ZMODEM")
        cwd = self.cwd
        self.cwd = None
        if upload:
            args = ["sz", "-b", "-w", "1024", *names]
        else:
            args = ["rz", "-b", "-u", "--restricted"]
            self.send("sz " + " ".join(names))
        self.note(f"ZMODEM {args}")
        settings = termios.tcgetattr(self.reader)
        fd = self.reader.fileno()
        blocking = os.get_blocking(fd)
        try:
            # pySerial does its own select() and opens the tty nonblocking.
            # lrzsz interprets a short-lived EAGAIN as a protocol timeout.
            os.set_blocking(fd, True)
            result = subprocess.run(args, cwd=directory, stdin=self.reader, stdout=self.writer,
                                    stderr=self.trace, timeout=timeout)
        finally:
            os.set_blocking(fd, blocking)
            termios.tcsetattr(self.reader, termios.TCSANOW, settings)
        tail = self.expect(MONITOR, 8)
        require(result.returncode == 0 and self.cwd == cwd and
                not re.search(rb"failed|skipped|warning|error|ZMODEM needs", tail, re.I),
                f"{args[0]} returned {result.returncode}: {tail!r}")


@contextmanager
def uart(port, log, trace, wait, marker):
    import serial

    deadline = time.monotonic() + wait
    while not Path(port).exists() and time.monotonic() < deadline:
        time.sleep(0.25)
    device = serial.Serial(None, baudrate=115200, exclusive=True, write_timeout=5)
    device.dtr = device.rts = False
    device.port = port
    with device:
        console = Console(device, device, log, trace, True)
        if wait:
            banner = console.expect(MONITOR, wait)
            require(b"J.B. Langston" in banner, "Missing startup banner")
            require(marker.encode() in banner, "Missing startup marker")
        else:
            # Allow an adapter reset to finish before probing an existing prompt.
            if not select.select([device], [], [], 1.5)[0]:
                console.send(b"\r")
            console.expect(MONITOR)
        yield console


def identify(console, marker):
    require(console.monitor("type /" + MARK).strip() == marker.encode(),
            f"Wrong card or guest version, expected {marker}")


@contextmanager
def connect(args, profile, folder, image, index):
    with (folder / "uart.log").open("wb", buffering=0) as log, (folder / "events.log").open("w") as trace:
        if image:
            with subprocess.Popen([args.runner, image, "interactive"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0) as process:
                try:
                    console = Console(process.stdout, process.stdin, log, trace)
                    banner = console.expect(MONITOR)
                    require(profile["marker"].encode() in banner, "Missing startup marker")
                    identify(console, profile["marker"])
                    yield console
                    console.send("quit")
                    require(process.wait(timeout=5) == 0, "Host monitor exited with an error")
                finally:
                    if process.poll() is None:
                        process.kill()
            return

        port = args.port or profile["port"]
        wait = 300 if args.volume and index == 0 else 0
        if args.upload and index == 0:
            with uart(port, log, trace, wait, profile["marker"]) as console:
                identify(console, profile["marker"])
            command = [sys.executable, "-m", "platformio", "run", "-e", "rev6",
                       "-t", "upload", "--upload-port", port]
            with (folder / "upload.log").open("wb") as upload:
                subprocess.run(command, cwd=Path(__file__).resolve().parents[3],
                               stdout=upload, stderr=subprocess.STDOUT, check=True, timeout=180)
            wait = 0
        with uart(port, log, trace, wait, profile["marker"]) as console:
            identify(console, profile["marker"])
            yield console
