"""Exercise the live UART path with redirected input under the test timeout."""

import re

from .fixtures import mtools, require
from .interactive import seed


def check_hex(workdir, execute):
    # A maximum-length record with CRLF, ending at the last byte of a bank.
    def record(address, data):
        raw = bytes([len(data)]) + address.to_bytes(2, "big") + b"\0" + data
        return b":" + (raw + bytes([-sum(raw) & 255])).hex().upper().encode()

    card = workdir / "hex-card"
    card.mkdir()
    payload = bytes(range(1, 256))
    eof = b":00000001FF\n"
    (card / "CHECK.HEX").write_bytes(b":020000040002F8\r\n" + record(0xff01, payload) + b"\r\n" + eof)
    (card / "BAD.HEX").write_bytes(b":01FF01000000")  # bad checksum, no final newline
    (card / "AUTOEXEC.Z8C").write_bytes(b"base 10000\nloadhex CHECK.HEX\nbase\n")
    image = workdir / "hex.img"
    seed(card, image)
    keys = (b"base 20000\rsavehex ff01 ffff OUT.HEX\rfill ff01 ffff 0\rsavehex ff01 ff01\r"
            b"loadhex OUT.HEX\rloadhex BAD.HEX\rloadhex MISSING.HEX\rsavehex ff01 ffff\r"
            b"loadhex\r:0312340012ABCD2D\r:00000001FF\rsavehex 1234 1236\r"
            b":020000022001DB\r:010000007689\rreset\rbase\r:00000001FF\rdump 10 10\rquit\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    require(output.count("loaded 255 bytes total from 2ff01-2ffff\n") == 2
            and "autoexec.z8c>base" not in output
            and "current base address is 10000\n" in output,
            image, "startup and prompt loads with restored base", output)
    require("checksum mismatch on line 1\nloaded 0 bytes total with 1 errors" in output
            and "error opening 'MISSING.HEX'" in output,
            image, "bad record and missing file diagnostics", output)
    require(":01FF010000FF\n:00000001FF\n" in output and
            "savehex 1234 1236\n:0312340012ABCD2D\n:00000001FF\n" in output,
            image, "cleared memory before reload and working console input afterward", output)
    expected = b"".join(record(0xff01 + i, payload[i:i + 16]) + b"\n" for i in range(0, 255, 16)) + eof
    require(mtools("mtype", image, "::/OUT.HEX") == expected and expected.decode() in output,
            image, "identical HEX records on disk and at the console after reloading", output)
    require("current base address is 20010\n" in output and "20010  76 " in output,
            image, "reset in the bank containing a paragraph-aligned HEX segment", output)


def check_poke(workdir, card, execute):
    image = workdir / "poke.img"
    seed(card, image)
    keys = (b"poke 100 00 55 00\r\npoke 100\r\n42\x7f1\r\n\r\n43\r\nx\r\n"
            b"poke 100\r00\x03poke 100\r0000000000000001\rdump 100 102\rquit\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    require("00100=00 : 42\b \b1\n00101=55 : \n00102=00 : 43\n" in output
            and "00100=41 : 00^C\nZ:\\>poke 100\n" in output
            and "command line is too long\nZ:\\>dump 100 102\n" in output
            and "00100  41 55 43" in output and output.endswith("Z:\\>quit\n"),
            image, "edit, skip, cancel and reject overlong poke replies", output)

    # The command-line runner has no live UART and reads replies from stdin.
    batch = image.rename(workdir / "poke-batch.img")
    output = execute(batch, "monitor", "poke 100", "dump 100 102", keys=b"41\n\n43\nx\n")
    require("00100  41 00 43" in output, batch, "piped poke replies", output)


def check_debug_files(workdir, card, execute):
    # Debug stops leave files open for the next step. Check shutdown
    # after HALT and when input ends while the guest is still running.
    for name, program, end in (("quit", b"76", b"quit\r"), ("eof", b"76", b""),
                               ("running-eof", b"18 fe", b"")):
        image = workdir / f"debug-{name}.img"
        seed(card, image)
        keys = b"attach 2 w OUT.TXT\rpoke 0 3e 41 d3 15 " + program + b"\rdebug 0\r" + end
        output = execute(image, "interactive", keys=keys)
        require(mtools("mtype", image, "::/OUT.TXT") == b"A", image,
                f"ACIA output saved on {name}", output)


def check_halt_io(workdir, card, execute):
    # Align the console poll with an OUT, then an IN. Each loop runs long
    # enough to wrap the fetch history and must finish exactly once on resume.
    for mode, offset in (("run", 10), ("debug", 4)):
        image = workdir / f"halt-{mode}.img"
        seed(card, image)
        keys = ("fill 0 20 0\r"
                f"poke {offset:x} 06 f0 3e 7e d3 11 10 fc 76\r{mode} 0\r\x1drun\r"
                f"poke {offset - 1:x} 21 00 20 06 96 db 10 77 23 10 fa 76\r{mode} 0\r\x1drun\r"
                "savebin 2000 2095 STATUS.BIN\rquit\r")
        output = execute(image, "interactive", keys=keys.encode()).replace("\r", "")
        require("~\nZ:\\>run\n~" in output and output.count("~") == 240,
                image, "all 240 ACIA writes across a halt", output)
        require(output.count("\nZ:\\>run\n") == 2
                and mtools("mtype", image, "::/STATUS.BIN") == b"\x02" * 150,
                image, "all 150 ACIA status reads across a halt", output)


def check_paging(workdir, card, execute):
    # Create a 30-line file and verify /p, -m, and more pause at screenheight - 1.
    long_text = "".join(f"line {i:02d}\r\n" for i in range(1, 31)).encode("ascii")
    (card / "LONG.TXT").write_bytes(long_text)
    image = workdir / "paging.img"
    seed(card, image)
    keys = (b"more LONG.TXT\rq"
            b"type /p LONG.TXT\r "
            b"cat -m LONG.TXT\rq"
            b"dir /p\r"
            b"ls -m\r"
            b"quit\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    require(output.count("-- more --") == 3, image, "pager prompt shown 3 times", output)
    more_part = output.partition("type /p")[0]
    require("line 23\n" in more_part and "line 24\n" not in more_part,
            image, "more pauses at line 23 and quits on q", more_part)
    type_part = output.partition("type /p")[2].partition("cat -m")[0]
    require("line 30\n" in type_part, image, "type /p continues to line 30 on space", type_part)
    cat_part = output.partition("cat -m")[2].partition("dir /p")[0]
    require("line 23\n" in cat_part and "line 24\n" not in cat_part,
            image, "cat -m pauses at line 23 and quits on q", cat_part)
    require(output.endswith("Z:\\>quit\n"), image, "clean exit after paging", output)
    (card / "LONG.TXT").unlink()


def check_deltree(workdir, card, execute):
    image = workdir / "deltree.img"
    seed(card, image)
    mtools("mmd", image, "::/TREE1")
    mtools("mmd", image, "::/TREE1/SUB")
    mtools("mmd", image, "::/TREE2")
    mtools("mmd", image, "::/TREERDO")
    mtools("mcopy", image, card / "SOURCE.TXT", "::/TREE1/SUB/FILE.TXT")
    mtools("mcopy", image, card / "SOURCE.TXT", "::/TREE2/A.TXT")
    mtools("mcopy", image, card / "SOURCE.TXT", "::/TREERDO/LOCK.TXT")
    mtools("mcopy", image, card / "SOURCE.TXT", "::/RMFILE.TXT")
    mtools("mattrib", image, "+r", "::/TREERDO/LOCK.TXT")

    keys = (b"deltree SOURCE.TXT\r"
            b"copy /s TREE1 COPYDST\r"
            b"cp -r TREE1 CPDST\r"
            b"cp -r TREE1 TREE1/SUB\r"
            b"deltree COPYDST\ry"
            b"deltree CPDST\ry"
            b"deltree TREE1\rn"
            b"deltree TREE1\r\r"
            b"deltree TREE1\ry"
            b"rm -r TREE2\ry"
            b"rm -r RMFILE.TXT\ry"
            b"rm -f SOURCE.TXT\r"
            b"deltree TREERDO\ry"
            b"quit\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    require("not a directory" in output, image, "deltree rejects regular files", output)
    require("access denied" in output, image, "cp -r refuses descendant and deltree stops on AM_RDO", output)
    require("invalid option: -f" in output, image, "rm -f rejected when FEAT_FORCE_DELETE=0", output)
    mtools("mdir", image, "::/COPYDST/", missing=True)
    mtools("mdir", image, "::/CPDST/", missing=True)
    mtools("mdir", image, "::/SOURCE.TXT")
    mtools("mdir", image, "::/RMFILE.TXT", missing=True)
    mtools("mdir", image, "::/TREE1/", missing=True)
    mtools("mdir", image, "::/TREE2/", missing=True)
    mtools("mdir", image, "::/TREERDO/LOCK.TXT")


def check_scripts(workdir, card, execute):
    # Exercise .Z8C/.SUB/.BAT lookup, do, args ($0-$9, %0-%9, $$, %%), echo/pause/rem/;,
    # defecho/echo_on/echo_off nesting restoration, nesting cap, goto/:label/if/exit/return,
    # inline Intel HEX records, and Ctrl+C loop cancel.
    (card / "ARGS.Z8C").write_bytes(
        b"rem comment line\r\n"
        b";semicolon comment\r\n"
        b" ; indented semicolon\r\n"
        b"echo $0 %1 $2 $$ %%\r\n"
        b"echo_on\r\n"
        b"echo nested_on\r\n"
        b"SUBTEST.SUB alpha\r\n"
        b"echo after_sub\r\n"
        b"echo_off\r\n"
        b"if \"$2\" == \"\" echo empty_two\r\n"
        b"if not foo == bar echo neq_ok\r\n"
        b"if foo != bar echo bang_ok\r\n"
        b"if exist SOURCE.TXT echo exist_ok\r\n"
        b"if not exist NOPE.TXT echo notexist_ok\r\n"
        b"goto :skip\r\n"
        b"echo skipped\r\n"
        b":skip\r\n"
        b"echo jumped\r\n"
        b"goto MISSING\r\n"
        b"echo unreachable\r\n"
    )
    (card / "SUBTEST.SUB").write_bytes(b"echo sub:$1\r\necho_off\r\nreturn\r\necho bad\r\n")
    (card / "BATTEST.BAT").write_bytes(b"echo bat:%1\r\nexit\r\necho bad\r\n")
    (card / "HEXSCR.Z8C").write_bytes(b":0312340012ABCD2D\r\n:00000001FF\r\nsavehex 1234 1236\r\n")
    (card / "DEPTH.Z8C").write_bytes(b"DEPTH\r\n")
    (card / "PAUSETST.Z8C").write_bytes(b"pause Press key\r\necho done\r\n")
    image = workdir / "scripts.img"
    seed(card, image)
    keys = (b"defecho\r"
            b"ARGS one\r"
            b"do BATTEST two\r"
            b"HEXSCR\r"
            b"DEPTH\r"
            b"PAUSETST\r "
            b";top comment\r"
            b"rem top rem\r"
            b"quit\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    require("default script echo is off\n" in output, image, "defecho default off", output)
    for expected in (
        "ARGS one $ %\n",
        "ARGS.z8c>echo nested_on\nnested_on\n",
        "sub:alpha\n",
        "ARGS.z8c>echo after_sub\nafter_sub\n",
        "empty_two\n",
        "neq_ok\n",
        "bang_ok\n",
        "exist_ok\n",
        "notexist_ok\n",
        "jumped\n",
        "label not found: MISSING\n",
        "bat:two\n",
        ":0312340012ABCD2D\n:00000001FF\n",
        "script nesting too deep\n",
        "Press key\ndone\n",
    ):
        require(expected in output, image, repr(expected), output)
    for forbidden in ("skipped\n", "unreachable\n", "bad\n"):
        require(forbidden not in output, image, f"did not expect {forbidden!r}", output)
    for name in ("ARGS.Z8C", "SUBTEST.SUB", "BATTEST.BAT", "HEXSCR.Z8C", "DEPTH.Z8C", "PAUSETST.Z8C"):
        (card / name).unlink()


def run(workdir, execute):
    check_hex(workdir, execute)
    card = workdir / "card"
    card.mkdir()
    (card / "SOURCE.TXT").write_bytes(b"session contents\r\n")
    check_paging(workdir, card, execute)
    check_deltree(workdir, card, execute)
    check_scripts(workdir, card, execute)
    check_poke(workdir, card, execute)
    check_debug_files(workdir, card, execute)
    check_halt_io(workdir, card, execute)
    image = workdir / "console.img"
    seed(card, image)

    # Poll ACIA0 status until RX ready, echo one byte and loop. Run the
    # same code twice to check that RAM survives a return to the monitor.
    keys = (b"lx\x7fs\rpoke 0 db 10 e6 01 28 fa db 11 d3 11 18 f4\r"
            b"run 0\rA\x03\x1c\x1dls\rbreak key ^Y\rrun 0\r\x1dB\x19"
            b"copy SOURCE.TXT SAVED.TXT\r\x1cquit\rdel SAVED.TXT\r")
    output = execute(image, "interactive", keys=keys).replace("\r", "")
    hint = "type help to list available commands; about for credits\n"
    banner, _, prompt = output.partition(hint)
    require("___   ___" in banner and "by J.B. Langston" in banner and prompt.startswith("Z:\\>"),
            image, "firmware banner and help hint before the prompt with no startup file", output)
    for marker in ("Z:\\>lx\b \bs\nSOURCE.TXT", "run 0\nA\x03\x1c\nZ:\\>ls\n",
                   "run 0\n\x1dB\nZ:\\>copy SOURCE.TXT SAVED.TXT\n"):
        require(output.count(marker) == 1, image, repr(marker), output)
    require(output.endswith("Z:\\>quit\n") and not (card / "SAVED.TXT").exists(),
            image, "quit before del and unchanged source directory", output)

    reopened = workdir / "reopened.img"
    image.rename(reopened)
    output = execute(reopened, "interactive", keys=b"type SAVED.TXT\rpartial").replace("\r", "")
    require(output.endswith("type SAVED.TXT\nsession contents\nZ:\\>partial\n"),
            reopened, "saved contents and EOF without dispatching a partial command", output)

    # Distinguish the high address byte from the expander control bits.
    debugger = reopened.rename(workdir / "debug-console.img")
    keys = (b"poke abcd 41\rbus\rwatch reset on\rbreak opfetch\rwatch opfetch 0 5\r"
            b"poke 0 dd cb 05 46 00 76\rdebug 0\rstep\r"
            b"poke 0 fd cb ff 46 00 76\rdebug 0\rstep\r"
            b"poke 0 cb 46 00 76\rdebug 0\rstep\rquit\r")
    output = execute(debugger, "interactive", keys=keys).replace("\r", "")
    snapshot = next((line.split() for line in output.splitlines() if line.startswith("\t")), [])
    require(snapshot == "abcd ff busrq busack".split(), debugger, "held bus at ABCDh", output)
    require("breaking due to" not in output and
            "bit 0, (ix+5)\nopfetch break at 0000\n" in output and
            re.findall(r"opfetch break at (\w+)", output) == ["0000", "0004", "0000", "0004", "0000", "0002"]
            and output.count("nop\nopfetch break") == 3,
            debugger, "step from the reset vector to the NOP", output)

    # Neither the debug clock nor the PWM loop may block waiting for
    # keyboard input. Disable both signal stops and interrupt a JR loop.
    stop = debugger.rename(workdir / "key-stop.img")
    keys = (b"poke 0 18 fe\rbreak halt off\rbreak reset off\r"
            b"debug 0\r\x1dbus\rrun 0\r\x1dls\rquit\r")
    output = execute(stop, "interactive", keys=keys).replace("\r", "")
    for marker in ("debug 0\n\nZ:\\>bus\n", "run 0\n\nZ:\\>ls\n"):
        require(output.count(marker) == 1, stop, repr(marker), output)

    # Disassembly temporarily takes the bus on every fetch. A halt key
    # arriving during that transfer must still stop the debug loop.
    watched = stop.rename(workdir / "watch-stop.img")
    keys = b"poke 0 c3 00 00\rwatch opfetch\rdebug 0\r\x1dls\rquit\r"
    output = execute(watched, "interactive", keys=keys).replace("\r", "")
    require("jp 0000h" in output and "\nZ:\\>ls\n" in output and output.endswith("Z:\\>quit\n"),
            watched, "halt a watched loop and keep the next command", output[-500:])

    eof = watched.rename(workdir / "guest-eof.img")
    output = execute(eof, "interactive", keys=b"poke 0 18 fe\rrun 0\r").replace("\r", "")
    require(output.endswith("run 0\n\n"), eof, "EOF during a running guest", output)

    # AUTOEXEC and a nested script share the working directory. Check a
    # full line with CRLF, an overlong line and a final command without LF.
    (card / "WORK").mkdir()
    (card / "AUTOEXEC.Z8C").write_bytes(b"cd WORK\r\nINIT.Z8C\r\nbase\n")
    (card / "WORK" / "INIT.Z8C").write_bytes(
        b"base 10000".ljust(255) + b"\r\n" + b"base 20000".ljust(256) + b"\nbase 30000")
    (card / "TOOLS").mkdir()
    (card / "TOOLS" / "OUTER.Z8C").write_bytes(b"path ;\nINIT\n")
    startup = workdir / "startup.img"
    seed(card, startup)
    output = execute(startup, "interactive", keys=b"about\rdefecho on\rpath /TOOLS\router\rquit\r").replace("\r", "")
    require(output.startswith(banner + hint)
            and "autoexec.z8c>" not in output
            and "INIT.Z8C>" not in output
            and "base 20000" not in output
            and output.count("command line is too long") == 2
            and "\\TOOLS\\outer.z8c>path ;" in output and "\\TOOLS\\outer.z8c>INIT" in output
            and "INIT.z8c>base 10000" in output
            and "current base address is 30000\nZ:\\WORK>about\n" in output,
            startup, "run startup and nested scripts before the first prompt", output)
    require(output.count("by J.B. Langston") == 2 and "MIT License" in output
            and "FatFS License" in output and output.endswith("Z:\\WORK>quit\n"),
            startup, "about prints the firmware banner and credits", output)
