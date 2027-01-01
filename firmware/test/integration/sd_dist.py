"""Smoke-test the staged standalone SD card distribution under zsdos.bin."""

import hashlib
import os
from pathlib import Path
import select
import shutil
import subprocess
import time

from .fixtures import mtools, require


PROMPT = b"z80ctrl:"


def _run_raw_pty(runner, image, steps, default_timeout=12.0):
    import pty
    import tty

    master, slave = pty.openpty()
    tty.setraw(slave)
    proc = subprocess.Popen([str(runner), str(image), "interactive"],
                            stdin=slave, stdout=slave, stderr=subprocess.PIPE)
    os.close(slave)
    buf = b""

    def wait_for(marker, timeout):
        nonlocal buf
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if marker in buf:
                return True
            ready, _, _ = select.select([master], [], [], 0.05)
            if ready:
                try:
                    chunk = os.read(master, 4096)
                    if not chunk:
                        break
                    buf += chunk
                except OSError:
                    break
        return marker in buf

    results = []
    try:
        ready = wait_for(b"z80ctrl:\\>", 8.0)
        require(ready, image, "initial monitor prompt from AUTOEXEC.Z8C",
                buf.decode("latin1", errors="replace"))
        buf = b""
        for step in steps:
            if len(step) == 2:
                keys, marker = step
                timeout = default_timeout
            else:
                keys, marker, timeout = step
            os.write(master, keys)
            found = wait_for(marker, timeout)
            text = buf.decode("latin1", errors="replace")
            buf = b""
            results.append((found, text))
            require(found, image, f"marker {marker!r} after {keys!r}", text)
    finally:
        try:
            os.write(master, b"\x1dquit\r")
            proc.wait(timeout=3)
        except Exception:
            proc.kill()
            proc.wait()
        os.close(master)
    return results


def _sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def run(workdir, runner, card):
    card = Path(card)
    require(not (card / "dev/bbcbasic").exists(), card, "deferred dev/bbcbasic absent", str(card))
    require(not (card / "dev/fortran").exists(), card, "deferred dev/fortran absent", str(card))
    require(not (card / "dev/asm").exists(), card, "removed dev/asm absent", str(card))
    require(not (card / "dev/z80asm/hello.asm").exists(), card, "removed dev/z80asm/hello.asm absent", str(card))
    require(not (card / "zsdos").exists(), card, "moved zsdos/ absent", str(card))
    require(not (card / "simhboot.txt").exists(), card, "moved root simhboot.txt absent", str(card))
    require(not (card / "tools/z80asm.com").exists(), card, "moved tools/z80asm.com absent", str(card))
    require(not (card / "tools/mac.com").exists(), card, "moved tools/mac.com absent", str(card))
    for dropped in ("tools/ed.com", "tools/zxd.com", "tools/pip.com",
                    "tools/nulu.com", "tools/crunch.com", "tools/lbrext36.cfg"):
        require(not (card / dropped).exists(), card, f"dropped {dropped} absent", str(card))
    require(not (card / "games").exists(), card, "deferred games absent", str(card))
    for rel in (
        "autoexec.z8c",
        "readme.txt",
        "tools/readme.txt",
        "dev/readme.txt",
        "dev/z80asm/readme.txt",
        "dev/drasm/readme.txt",
        "dev/hitechc/readme.txt",
        "dev/tpascal/readme.txt",
        "dev/bascom/readme.txt",
        "docs/readme.txt",
        "docs/licenses.txt",
        "simh/readme.txt",
        "simh/simhboot.txt",
        "docs/zsdos/readme.txt",
        "docs/zsdos/zsdos.asm",
        "docs/zsdos/license.txt",
        "examples/readme.txt",
        "tests/readme.txt",
        "romwbw/readme.txt",
    ):
        path = card / rel
        require(path.is_file() and path.stat().st_size > 0, path, f"staged {rel}", str(card))
    require("path /tools" in (card / "autoexec.z8c").read_text(encoding="ascii"),
            card / "autoexec.z8c", "default /tools path in autoexec.z8c", "")

    if os.name != "posix":
        return

    template = workdir / "sd-dist.img"
    print("Running sd-dist", flush=True)
    mtools("mformat", template, "-C", "-T", "32768", "::")
    mtools("mcopy", template, card / "zsdos.bin", "::/zsdos.bin")
    mtools("mcopy", template, card / "autoexec.z8c", "::/autoexec.z8c")
    for directory in ("tools", "dev", "docs"):
        mtools("mcopy", template, "-s", card / directory, "::/")
    mtools("mmd", template, "::/work")
    sample_a = workdir / "a.txt"
    sample_b = workdir / "b.txt"
    big = workdir / "big.txt"
    sample_a.write_bytes(b"hello world\r\nsecond line\r\n")
    sample_b.write_bytes(b"hello world\r\nsecond line\r\n")
    big.write_bytes(b"hello world from z80ctrl\r\n" * 40)
    mtools("mcopy", template, sample_a, sample_b, big, "::/work/")

    # 1. First milestone: edit, assemble, and run hello.asm via /tools.
    milestone_img = workdir / "sd-dist-milestone.img"
    shutil.copyfile(template, milestone_img)
    res = _run_raw_pty(runner, milestone_img, [
        (b"path\r", PROMPT),
        (b"cd /dev/drasm\r", PROMPT),
        (b"asm hello\r", PROMPT),
        (b"load hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"zde hello.asm\r", b"END     START"),
        (b"\x11A", b"Find"),
        (b"World\r", b"Change to:"),
        (b"z80ctrl\r", b"Chg?"),
        (b"Y", b"Hello z80ctrl"),
        (b"\x0bX", PROMPT),
        (b"asm hello\r", PROMPT),
        (b"load hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
    ])
    require("\\tools" in res[0][1].lower(), milestone_img, "autoexec path \\tools", res[0][1])
    require("Hello World from CP/M!" in res[4][1], milestone_img, "first hello.com output", res[4][1])
    require("Hello z80ctrl from CP/M!" in res[13][1], milestone_img, "edited hello.com output", res[13][1])
    require(b"Hello z80ctrl from CP/M!" in mtools("mtype", milestone_img, "::/dev/drasm/hello.asm"),
            milestone_img, "saved ZDE edit in hello.asm", "")
    for artifact in ("hello.hex", "hello.prn", "hello.com"):
        data = mtools("mtype", milestone_img, f"::/dev/drasm/{artifact}")
        require(len(data) > 0, milestone_img, f"generated {artifact}", "")
    for tool in ("zde.com", "asm.com", "load.com"):
        orig = _sha256_bytes((card / "tools" / tool).read_bytes())
        after = _sha256_bytes(mtools("mtype", milestone_img, f"::/tools/{tool}"))
        require(after == orig, milestone_img, f"unchanged /tools/{tool} digest", f"{after} != {orig}")

    # 2. Core /tools/ and assembler directory smoke tests.
    tools_img = workdir / "sd-dist-tools.img"
    shutil.copyfile(template, tools_img)
    res = _run_raw_pty(runner, tools_img, [
        (b"cd /dev/z80asm\r", PROMPT),
        (b"z80asm hello/r\r", PROMPT),
        (b"slrnk /p:100,hello,hello/n/e\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"cd /dev/drasm\r", PROMPT),
        (b"mac hello\r", PROMPT),
        (b"rmac hello\r", PROMPT),
        (b"link hello\r", PROMPT),
        (b"m80 =hello.asm\r", PROMPT),
        (b"l80 hello,hello/n/e\r", PROMPT),
        (b"cd /work\r", PROMPT),
        (b"lbrext\r", PROMPT),
        (b"uncr\r", PROMPT),
        (b"unarc\r", PROMPT),
        (b"unzip\r", PROMPT),
        (b"mbasic\r", b"Ok\r\n"),
        (b"PRINT 6*7\r", b"42"),
        (b"SYSTEM\r", PROMPT),
        (b"ddt\r", b"-"),
        (b"G0\r", PROMPT),
        (b"zsid\r", b"#"),
        (b"G0\r", PROMPT),
    ])
    require("Hello from Z80ASM!" in res[3][1], tools_img, "z80asm+slrnk output", res[3][1])

    # 3. /dev/ compiler smoke tests.
    dev_img = workdir / "sd-dist-dev.img"
    shutil.copyfile(template, dev_img)
    res = _run_raw_pty(runner, dev_img, [
        (b"cd /dev/hitechc\r", PROMPT),
        (b"c.com -v hello.c\r", PROMPT, 45.0),
        (b"hello.com\r", PROMPT),
        (b"cd /dev/tpascal\r", PROMPT),
        (b"turbo\r", b"(Y/N)?"),
        (b"N", b">"),
        (b"W", b"file name:"),
        (b"hello.pas\r", b">"),
        (b"R", b"Line 10"),
        (b"Q", PROMPT),
        (b"cd /dev/bascom\r", PROMPT),
        (b"bascom =HELLO\r", PROMPT),
        (b"l80 hello,baslib/s,hello/n/e\r", PROMPT),
        (b"hello.com\r", PROMPT),
    ])
    require("HiTech C line 10" in res[2][1], dev_img, "HI-TECH C output", res[2][1])
    require("Hello World from BASIC, line 10" in res[13][1], dev_img, "BASCOM output", res[13][1])
