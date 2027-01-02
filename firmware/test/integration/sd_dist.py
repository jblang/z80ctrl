"""Smoke-test the staged standalone SD card distribution under zsdos.bin."""

import hashlib
import os
from pathlib import Path
import re
import select
import shutil
import subprocess
import time

from .fixtures import mtools, require


PROMPT = b"Z:\\"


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
        ready = wait_for(b"Z:\\>", 8.0)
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
    require(not (card / "dev/fortran").exists(), card, "deferred dev/fortran absent", str(card))
    require(not (card / "dev/asm").exists(), card, "removed dev/asm absent", str(card))
    require(not (card / "dev/bbcbasic/bbcbasic.com").exists(), card, "no bbcbasic.com staged", str(card))
    require(not (card / "dev/bbcbasic/bbctube.com").exists(), card, "no bbctube.com staged", str(card))
    require(not (card / "dev/z80asm/hello.asm").exists(), card, "removed dev/z80asm/hello.asm absent", str(card))
    require(not (card / "dev/z80asm/greet.prg").exists(), card, "moved dev/z80asm/greet.prg absent", str(card))
    require(not (card / "dev/z80asm/greet.z80").exists(), card, "moved dev/z80asm/greet.z80 absent", str(card))
    require(not (card / "dev/z80asm/z80ctrl.asm").exists(), card, "moved dev/z80asm/z80ctrl.asm absent", str(card))
    require(not (card / "zsdos").exists(), card, "moved zsdos/ absent", str(card))
    require(not (card / "simhboot.txt").exists(), card, "moved root simhboot.txt absent", str(card))
    require(not (card / "tools/z80asm.com").exists(), card, "moved tools/z80asm.com absent", str(card))
    require(not (card / "tools/mac.com").exists(), card, "moved tools/mac.com absent", str(card))
    for dropped in ("tools/m80.com", "tools/l80.com", "tools/lib80.com", "tools/cref80.com",
                    "tools/asm.com", "tools/load.com",
                    "tools/ed.com", "tools/zxd.com", "tools/pip.com",
                    "tools/nulu.com", "tools/crunch.com", "tools/lbrext36.cfg"):
        require(not (card / dropped).exists(), card, f"dropped {dropped} absent", str(card))
    require(not (card / "games/adv").exists(), card, "deferred games/adv absent", str(card))
    require(not (card / "games/arcade").exists(), card, "deferred games/arcade absent", str(card))
    require(not (card / "games/ccgames/disk1").exists(), card, "flattened games/ccgames/disk1 absent", str(card))
    require(not (card / "games/ccgames/disk2").exists(), card, "flattened games/ccgames/disk2 absent", str(card))
    for rel in (
        "autoexec.z8c",
        "readme.txt",
        "tools/readme.txt",
        "dev/readme.txt",
        "dev/z80asm/readme.txt",
        "dev/m80/readme.txt",
        "dev/m80/hello.mac",
        "dev/m80/m80.com",
        "dev/m80/l80.com",
        "dev/drasm/asm.com",
        "dev/drasm/load.com",
        "dev/drasm/readme.txt",
        "dev/hitechc/readme.txt",
        "dev/tpascal/readme.txt",
        "dev/bascom/readme.txt",
        "dev/bbcbasic/readme.txt",
        "dev/bbcbasic/bbcbasic.prg",
        "dev/bbcbasic/licence.txt",
        "dev/bbcbasic/whatsnew.txt",
        "dev/bbcbasic/byreftst.bbc",
        "dev/bbcbasic/filetest.bbc",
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
        "examples/z80ctrl.asm",
        "examples/greet.z80",
        "examples/args.z80",
        "examples/cat.z80",
        "examples/ticks.z80",
        "examples/clock.z80",
        "examples/iox.z80",
        "examples/greet.prg",
        "examples/args.prg",
        "examples/cat.prg",
        "examples/ticks.prg",
        "examples/clock.prg",
        "examples/iox.prg",
        "examples/prgmake.z8c",
        "dev/z80asm/z80make.z8c",
        "dev/m80/m80make.z8c",
        "dev/drasm/asmmake.z8c",
        "dev/drasm/macmake.z8c",
        "dev/drasm/rmacmake.z8c",
        "dev/bascom/basmake.z8c",
        "dev/hitechc/cmake.z8c",
        "dev/hitechc/z8clib.z8c",
        "dev/hitechc/z80ctrl.h",
        "dev/hitechc/z80ctrl.c",
        "dev/hitechc/sysinfo.c",
        "dev/hitechc/libz8c.lib",
        "dev/tpascal/z80ctrl.inc",
        "dev/z80asm/z80ctrl.inc",
        "dev/z80asm/clock.z80",
        "dev/m80/z80ctrl.mac",
        "dev/m80/clock.mac",
        "dev/drasm/z80ctrl.lib",
        "dev/drasm/clock.asm",
        "games/readme.txt",
        "games/ccgames/readme.txt",
        "games/ccgames/ccgames.txt",
        "games/ccgames/menu.bas",
        "games/ccgames/menu1.bas",
        "games/ccgames/menu2.bas",
        "games/ccgames/bagels.bas",
        "games/ccgames/yahtzee.bas",
        "games/infocom/zork1.com",
        "games/infocom/zork1.dat",
        "games/infocom/zork2.com",
        "games/infocom/zork2.dat",
        "games/infocom/zork3.com",
        "games/infocom/zork3.dat",
        "games/infocom/planet.com",
        "games/infocom/planetfa.dat",
        "games/infocom/hitch.com",
        "games/infocom/hitchhik.dat",
        "games/infocom/readme.txt",
    ):
        path = card / rel
        require(path.is_file() and path.stat().st_size > 0, path, f"staged {rel}", str(card))
    require("path /tools;/dev/z80asm" in (card / "autoexec.z8c").read_text(encoding="ascii"),
            card / "autoexec.z8c", "default /tools;/dev/z80asm path in autoexec.z8c", "")

    if os.name != "posix":
        return

    template = workdir / "sd-dist.img"
    print("Running sd-dist", flush=True)
    mtools("mformat", template, "-C", "-T", "32768", "::")
    mtools("mcopy", template, card / "zsdos.bin", "::/zsdos.bin")
    mtools("mcopy", template, card / "autoexec.z8c", "::/autoexec.z8c")
    for directory in ("tools", "dev", "docs", "examples", "games"):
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
    require("\\tools;\\dev\\z80asm" in res[0][1].lower(), milestone_img, "autoexec path \\tools;\\dev\\z80asm", res[0][1])
    require("Hello World from CP/M!" in res[4][1], milestone_img, "first hello.com output", res[4][1])
    require("Hello z80ctrl from CP/M!" in res[13][1], milestone_img, "edited hello.com output", res[13][1])
    require(b"Hello z80ctrl from CP/M!" in mtools("mtype", milestone_img, "::/dev/drasm/hello.asm"),
            milestone_img, "saved ZDE edit in hello.asm", "")
    for artifact in ("hello.hex", "hello.prn", "hello.com"):
        data = mtools("mtype", milestone_img, f"::/dev/drasm/{artifact}")
        require(len(data) > 0, milestone_img, f"generated {artifact}", "")
    for tool in ("tools/zde.com", "dev/drasm/asm.com", "dev/drasm/load.com"):
        orig = _sha256_bytes((card / tool).read_bytes())
        after = _sha256_bytes(mtools("mtype", milestone_img, f"::/{tool}"))
        require(after == orig, milestone_img, f"unchanged /{tool} digest", f"{after} != {orig}")

    # 2. Core /tools/ and assembler directory smoke tests.
    tools_img = workdir / "sd-dist-tools.img"
    shutil.copyfile(template, tools_img)
    mtools("mcopy", tools_img, card / "dev/z80asm/hello.z80", "::/work/hello.z80")
    res = _run_raw_pty(runner, tools_img, [
        (b"cd /dev/z80asm\r", PROMPT),
        (b"z80make hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"z80make clock\r", PROMPT),
        (b"clock.com\r", PROMPT),
        (b"cd /examples\r", PROMPT),
        (b"prgmake\r", PROMPT),
        (b"prgmake greet\r", PROMPT),
        (b"greet.prg\r", PROMPT),
        (b"prgmake args\r", PROMPT),
        (b"args.prg red blue\r", PROMPT),
        (b"prgmake cat\r", PROMPT),
        (b"cat.prg /work/a.txt\r", PROMPT),
        (b"prgmake clock\r", PROMPT),
        (b"prgmake ticks\r", PROMPT),
        (b"prgmake iox\r", PROMPT),
        (b"cd /dev/drasm\r", PROMPT),
        (b"asmmake hello\r", PROMPT),
        (b"macmake hello\r", PROMPT),
        (b"rmacmake hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"macmake clock\r", PROMPT),
        (b"clock.com\r", PROMPT),
        (b"rmacmake clock\r", PROMPT),
        (b"clock.com\r", PROMPT),
        (b"cd /dev/m80\r", PROMPT),
        (b"m80make hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"m80make clock\r", PROMPT),
        (b"clock.com\r", PROMPT),
        (b"cd /work\r", PROMPT),
        (b"z80make hello\r", PROMPT),
        (b"hello.com\r", PROMPT),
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
    clock_re = r"20\d\d-\d\d-\d\d \d\d:\d\d:\d\d"
    require("Hello from Z80ASM!" in res[2][1], tools_img, "z80make output", res[2][1])
    require(re.search(clock_re, res[4][1]) is not None, tools_img, "z80asm clock output", res[4][1])
    require("Usage: prgmake <name>" in res[6][1], tools_img, "prgmake usage", res[6][1])
    require("Hello from my program!" in res[8][1], tools_img, "prgmake greet.prg output", res[8][1])
    for marker in ("Args: 2", "0: red", "1: blue"):
        require(marker in res[10][1], tools_img, f"prgmake args.prg {marker}", res[10][1])
    require("hello world" in res[12][1], tools_img, "prgmake cat.prg output", res[12][1])
    for idx, name in ((13, "clock"), (14, "ticks"), (15, "iox")):
        require("0 Error(s) Detected." in res[idx][1], tools_img, f"prgmake {name}", res[idx][1])
    require("Hello World from CP/M!" in res[20][1], tools_img, "drasm make scripts output", res[20][1])
    require(re.search(clock_re, res[22][1]) is not None, tools_img, "drasm macmake clock output", res[22][1])
    require(re.search(clock_re, res[24][1]) is not None, tools_img, "drasm rmacmake clock output", res[24][1])
    require("Hello from M80!" in res[27][1], tools_img, "m80make output", res[27][1])
    require(re.search(clock_re, res[29][1]) is not None, tools_img, "m80make clock output", res[29][1])
    require("Hello from Z80ASM!" in res[32][1], tools_img, "z80make via path in /work", res[32][1])

    # 3. /dev/ compiler smoke tests.
    dev_img = workdir / "sd-dist-dev.img"
    shutil.copyfile(template, dev_img)
    res = _run_raw_pty(runner, dev_img, [
        (b"cd /dev/hitechc\r", PROMPT),
        (b"cmake hello\r", PROMPT, 45.0),
        (b"hello.com\r", PROMPT),
        (b"z8clib\r", PROMPT, 60.0),
        (b"cmake sysinfo -lz8c\r", PROMPT, 60.0),
        (b"sysinfo.com\r", PROMPT),
        (b"cd /dev/tpascal\r", PROMPT),
        (b"turbo\r", b"(Y/N)?"),
        (b"N", b">"),
        (b"W", b"file name:"),
        (b"hello.pas\r", b">"),
        (b"R", b"Line 10"),
        (b"W", b"file name:"),
        (b"clock.pas\r", b">"),
        (b"R", b">"),
        (b"Q", PROMPT),
        (b"cd /dev/bascom\r", PROMPT),
        (b"basmake HELLO\r", PROMPT),
        (b"hello.com\r", PROMPT),
        (b"mbasic clock.bas\r", PROMPT),
        (b"basmake CLOCK\r", PROMPT),
        (b"clock.com\r", PROMPT),
        (b"cd /dev/bbcbasic\r", b"Z:\\DEV\\BBCBASIC>"),
        (b"bbcbasic.prg\r", b"\r\n>"),
        (b"PRINT 6*7\r", b"\r\n>"),
        (b"*MKDIR TMP\r", b"\r\n>"),
        (b"*CD TMP\r", b"\r\n>"),
        (b"*PWD\r", b"\r\n>"),
        (b'F=OPENOUT("T.$$$") : PRINT#F,123 : CLOSE#F\r', b"\r\n>"),
        (b'F=OPENIN("T.$$$") : INPUT#F,X : PRINT "X=";X;" EXT=";EXT#F;" EOF=";EOF#F : CLOSE#F\r', b"\r\n>"),
        (b"*ERA T.$$$\r", b"\r\n>"),
        (b"*CD ..\r", b"\r\n>"),
        (b"*ERA TMP\r", b"\r\n>"),
        (b'CHAIN "BYREFTST"\r', b"\r\n>"),
        (b"QUIT\r", b"Z:\\DEV\\BBCBASIC>"),
    ])
    clock_re = r"20\d\d-\d\d-\d\d \d\d:\d\d:\d\d"
    require("HiTech C line 10" in res[2][1], dev_img, "cmake HI-TECH C output", res[2][1])
    for marker in ("z80ctrl rev 2, features=0x", "Speed:", "Uptime:", "RTC: 20", "CWD:", "Free:"):
        require(marker in res[5][1], dev_img, f"HI-TECH C sysinfo {marker}", res[5][1])
    require(re.search(clock_re, res[14][1]) is not None,
            dev_img, "Turbo Pascal CLOCK.PAS output", res[14][1])
    require("Hello World from BASIC, line 10" in res[18][1], dev_img, "basmake BASCOM output", res[18][1])
    require(re.search(clock_re, res[19][1]) is not None,
            dev_img, "MBASIC CLOCK.BAS output", res[19][1])
    require(re.search(clock_re, res[21][1]) is not None,
            dev_img, "BASCOM CLOCK.COM output", res[21][1])
    require("BBC BASIC (Z80) Version 5.00" in res[23][1],
            dev_img, "BBC BASIC v5.00 banner", res[23][1])
    require("42" in res[24][1], dev_img, "BBC BASIC PRINT 6*7", res[24][1])
    require("/DEV/BBCBASIC/TMP" in res[27][1], dev_img, "BBC BASIC *PWD", res[27][1])
    require("X=123 EXT=5 EOF=-1" in res[29][1], dev_img, "BBC BASIC native FatFs I/O", res[29][1])
    require("Byref tests completed." in res[33][1],
            dev_img, "BBC BASIC BYREFTST", res[33][1])

    # 4. /games/ccgames/ MBASIC and /games/infocom/ smoke tests.
    games_img = workdir / "sd-dist-games.img"
    shutil.copyfile(template, games_img)
    infocom_prompt = b"Z:\\GAMES\\INFOCOM>"
    res = _run_raw_pty(runner, games_img, [
        (b"cd /games/ccgames\r", PROMPT),
        (b"mbasic menu.bas\r", b"Select page (1, 2, Q) or game name: "),
        (b"1\r", b"Enter the name of your selection: "),
        (b"BAGELS\r", b"RULES (YES OR NO)? "),
        (b"NO\r", b"GUESS # 1     ? "),
        (b"123\r", b"GUESS # 2"),
        (b"\x03", b"Ok\r\n"),
        (b'RUN "MENU"\r', b"Select page (1, 2, Q) or game name: "),
        (b"2\r", b"Enter the name of your selection: "),
        (b"MENU\r", b"Select page (1, 2, Q) or game name: "),
        (b"Q\r", PROMPT),
        (b"cd /games/infocom\r", infocom_prompt),
        (b"zork1\r", b">"),
        (b"quit\r", b"(Y is affirmative): >"),
        (b"y\r", infocom_prompt),
        (b"zork2\r", b">"),
        (b"quit\r", b"(Y is affirmative): >"),
        (b"y\r", infocom_prompt),
        (b"zork3\r", b"More"),
        (b"\r", b">"),
        (b"quit\r", b"(Y is affirmative): >"),
        (b"y\r", infocom_prompt),
        (b"planet\r", b">"),
        (b"quit\r", b"(Y is affirmative): >"),
        (b"y\r", infocom_prompt),
        (b"hitch\r", b">"),
        (b"quit\r", b"ENTER when ready.) >"),
        (b"\r", b"(Y is affirmative): >"),
        (b"y\r", infocom_prompt),
    ])
    require("CREATIVE COMPUTING BASIC GAMES" in res[1][1], games_img, "MENU.BAS header", res[1][1])
    require("Page 1" in res[1][1] and "Page 2" in res[1][1], games_img, "MENU.BAS pages", res[1][1])
    require("GAMES MENU" in res[2][1] and "BAGELS" in res[2][1], games_img, "MENU1.BAS list", res[2][1])
    require("CREATIVE COMPUTING" in res[3][1], games_img, "BAGELS.BAS banner", res[3][1])
    require("GUESS # 2" in res[5][1], games_img, "BAGELS.BAS second guess prompt", res[5][1])
    require("GAMES MENU" in res[8][1] and "YAHTZEE" in res[8][1], games_img, "MENU2.BAS list", res[8][1])
    require("West of House" in res[12][1], games_img, "ZORK1 intro", res[12][1])
    require("Inside the Barrow" in res[15][1], games_img, "ZORK2 intro", res[15][1])
    require("brass lantern" in res[19][1], games_img, "ZORK3 intro", res[19][1])
    require("PLANETFALL" in res[22][1], games_img, "PLANET intro", res[22][1])
    require("HITCHHIKER'S GUIDE" in res[25][1], games_img, "HITCH intro", res[25][1])
