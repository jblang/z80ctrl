"""Verify monitor output and the resulting FAT image independently."""

from datetime import datetime
import os

from .fixtures import mtools


DIRECTORIES = ("/TESTS", "/TESTS/NEST", "/EMPTY", "/KEEPONE")
FIXTURES = {
    "/SAME.TXT": b"remove the root copy\n",
    "/WIPE1.BAK": b"remove first root match\n",
    "/WIPE2.BAK": b"remove second root match\n",
    "/ROOT.IMG": bytes(range(256)) * 4,
    "/KEEPONE/EMPTY.TXT": b"",
    "/KEEPONE/MIXED.TXT": b"x" * 63 + b"\r\nLF\n\nCR\r\rend\r",
    "/TESTS/SAME.TXT": b"keep the nested copy\n",
    "/TESTS/WIPE1.BAK": b"keep the nested match\n",
    "/TESTS/COPY.BIN": bytes(range(256)) * 3 + b"\0\xff\0",
    "/TESTS/MOVE1.TXT": b"first file to move\n",
    "/TESTS/MOVE2.TXT": b"second file to move\n",
    "/TESTS/NEST/INNER.TXT": b"nested text\n",
    "/TESTS/NEST/HIDE.BIN": b"nested binary\n",
}

EXPECTED_OUTPUT = (
    (":0312340012ABCD2D", ""),
    ("savehex 1234 1236", ":0312340012ABCD2D\n:00000001FF"),
    (":031234000000002D", "error: checksum mismatch"),
    (":00000001FF", ""),
    ("savehex 1234 1236", ":0312340012ABCD2D\n:00000001FF"),
    ("base 10000", ""),
    (":020000040002F8", ""),
    ("base", "current base address is 20000"),
    (":03123400ABCDEF50", ""),
    (":020000021234B6", ""),
    (":0300100012ABCD63", ""),
    (":00000001FF", ""),
    ("base", "current base address is 10000"),
    ("savehex 2350 2352", ":0323500012ABCD00\n:00000001FF"),
    ("base 20000", ""),
    ("savehex 1234 1236", ":03123400ABCDEF50\n:00000001FF"),
    ("base 0", ""),
    ("savehex 1234 1236", ":0312340012ABCD2D\n:00000001FF"),
    # Exercise the RAM board's two end aliases from a fixed upper bank.
    ("poke 2000 41", ""),
    ("base 10000", ""),
    ("poke 2000 5a", ""),
    ("base 0", ""),
    ("poke c100 3e 12 d3 70 3a 00 20 d3 11", ""),
    ("poke c109 3e 10 d3 7f 3a 00 20 d3 11 3e 0a d3 11 76", ""),
    ("run c100", "ZA"),
    ("ioxrd 20", "IOX 20 = 01"),
    ("ioxwr 20 02", ""),
    ("ioxwr 25 a5", ""),
    ("ioxrd 25", "IOX 25 = a5"),
    ("ioxwr 20 00", ""),
    ("ioxwr 25 00", ""),
    ("ioxrd 25", "IOX 25 = ff"),
    ("ioxwr 20 01", ""),
    ("ioxrd 25", "IOX 25 = 00"),
    ("ioxwr 20 02", ""),
    ("ioxrd 25", "IOX 25 = a5"),
    ("ioxrd 04", "invalid IOX GPIO selector"),
    ("ioxrd 48", "invalid IOX GPIO selector"),
    ("ioxrd 27", "invalid IOX GPIO selector"),
    ("ioxwr 28 01", "invalid IOX GPIO selector"),
    ("ioxrd 1 12", "usage: ioxrd <selector>"),
    ("ioxwr 1 12 00", "usage: ioxwr <selector> <value>"),
    ("break key", "key\t^] (1D)"),
    ("break key ^y", ""),
    ("break off", ""),
    ("break key", "key\t^Y (19)"),
    ("break key off", ""),
    ("break key", "key\tdisabled"),
    ("break key 01", ""),
    ("break key", "key\t^A (01)"),
    ("break key 1f", ""),
    ("break key", "key\t^_ (1F)"),
    ("break key 20", "invalid argument"),
    ("break key 41", "invalid argument"),
    ("break key 7E", "invalid argument"),
    ("break key 80", "invalid argument"),
    ("break key FF", "invalid argument"),
    ("break key ^XY", "invalid argument"),
    ("break key 100", "invalid argument"),
    ("break key off 1", "usage: break key [^KEY|01-1F|7F|off]"),
    ("break key", "key\t^_ (1F)"),
    ("break key ^?", ""),
    ("break key", "key\t^? (7F)"),
    ("break key 00", ""),
    ("break key", "key\tdisabled"),
    ("break key 7F", ""),
    ("break key", "key\t^? (7F)"),
    ("break key ^]", ""),
    ("break key", "key\t^] (1D)"),
    ("watch key", "error: unknown type"),
    ("watch halt", "halt\tdisabled"),
    ("watch halt on", ""),
    ("watch halt 1000", "usage: watch halt [on|off]"),
    ("watch halt off 1000", "usage: watch halt [on|off]"),
    ("watch reset", "reset\tdisabled"),
    ("watch reset on", ""),
    ("watch int on", ""),
    ("watch nmi on", ""),
    ("watch halt", "halt\tenabled"),
    ("watch halt off", ""),
    ("watch halt", "halt\tdisabled"),
    ("watch reset", "reset\tenabled"),
    ("watch int", "int\tenabled"),
    ("watch nmi", "nmi\tenabled"),
    ("break halt", "halt\tenabled"),
    ("break reset", "reset\tenabled"),
    ("break halt off", ""),
    ("break reset off", ""),
    ("break halt 1000", "usage: break halt [on|off]"),
    ("break reset off 1000", "usage: break reset [on|off]"),
    ("break halt", "halt\tdisabled"),
    ("break reset", "reset\tdisabled"),
    ("break halt", "halt\tdisabled"),
    ("break reset", "reset\tdisabled"),
    ("break halt on", ""),
    ("break reset on", ""),
    ("break int", "int\tdisabled"),
    ("break nmi", "nmi\tdisabled"),
    ("break int on", ""),
    ("break nmi on", ""),
    ("watch off", ""),
    ("watch reset", "reset\tdisabled"),
    ("watch int", "int\tdisabled"),
    ("watch nmi", "nmi\tdisabled"),
    ("break int", "int\tenabled"),
    ("break nmi", "nmi\tenabled"),
    ("break int off", ""),
    ("break nmi off", ""),
    ("cd /TESTS", ""),
    ("pwd", "Z:\\TESTS"),
    ("cd", "Z:\\TESTS"),
    ("cd \\TESTS", ""),
    ("path \\TOOLS", ""),
    ("path", "\\TOOLS"),
    ("path ;", ""),
    ("type SAME.TXT", "keep the nested copy"),
    ("cat MISSING.TXT /KEEPONE/EMPTY.TXT /SAME.TXT",
     "error opening 'MISSING.TXT': file not found\nremove the root copy"),
    ("ls", ("NEST/", "SAME.TXT", "WIPE1.BAK", "COPY.BIN", "MOVE1.TXT", "MOVE2.TXT")),
    ("dir /w", ("[NEST]", "SAME.TXT", "WIPE1.BAK", "COPY.BIN", "MOVE1.TXT", "MOVE2.TXT")),
    ("ls /", ("TESTS/", "EMPTY/", "KEEPONE/", "SAME.TXT", "WIPE1.BAK", "WIPE2.BAK", "ROOT.IMG")),
    ("ls /TESTS/NEST/", ("INNER.TXT", "HIDE.BIN")),
    ("ls \\TESTS\\NEST\\", ("INNER.TXT", "HIDE.BIN")),
    ("type Z:\\SAME.TXT", "remove the root copy"),
    ("type z:SAME.TXT", "keep the nested copy"),
    ("ls Z:\\", ("TESTS/", "EMPTY/", "KEEPONE/", "SAME.TXT", "WIPE1.BAK", "WIPE2.BAK", "ROOT.IMG")),
    ("ls Z:\\TESTS\\*.TXT", ("SAME.TXT", "MOVE1.TXT", "MOVE2.TXT")),
    ("ls Z:*.TXT", ("SAME.TXT", "MOVE1.TXT", "MOVE2.TXT")),
    ("dir C:\\", "error opening directory: invalid drive number"),
    ("path Z:\\TOOLS", ""),
    ("path", "\\TOOLS"),
    ("path ;", ""),
    ("cd Z:\\EMPTY", ""),
    ("pwd", "Z:\\EMPTY"),
    ("cd Z:\\", ""),
    ("pwd", "Z:\\"),
    ("cd Z:\\TESTS", ""),
    ("copy Z:\\SAME.TXT Z:\\ZCOPY.TXT", ""),
    ("type Z:\\ZCOPY.TXT", "remove the root copy"),
    ("del Z:\\ZCOPY.TXT", ""),
    ("ls /*.TXT", ("SAME.TXT",)),
    ("ls /TESTS/NEST/*.TXT", ("INNER.TXT",)),
    ("copy COPY.BIN /", ""),
    ("move /TESTS/MOVE?.TXT /", ""),
    ("del /SAME.TXT", ""),
    ("del /WIPE?.BAK", ""),
    ("rmdir /EMPTY/", ""),
    ("rmdir /COPY.BIN/", "error resolving directory '/COPY.BIN/': path not found"),
    ("rmdir /", "error resolving directory '/': invalid path name"),
    ("rmdir /KEEP*/", "error resolving directory '/KEEP*/': invalid path name"),
    ("mount 4 /ROOT.IMG", ""),
    ("mount 5 /root.img", "error: image already mounted"),
    ("mount", "E: ROOT.IMG (R/W)"),
    ("unmount 4", ""),
    ("mount", "no disk images mounted"),
    ("share B /COPY.BIN", "error mounting B: '\\COPY.BIN' is a file. Specify a directory."),
    ("share B /MISSING", "error mounting B:: file not found"),
    ("share", "no directories shared"),
    # Split CRLF across reads. Host stdout receives LF before AVR console expansion.
    ("cat /KEEPONE/MIXED.TXT COPY.BIN",
     b"x" * 63 + b"\nLF\n\nCR\n\nend\n" + FIXTURES["/TESTS/COPY.BIN"].replace(b"\r", b"\n")),
)


def _dos_listing_names(output):
    names = []
    for line in output.splitlines():
        if not line or line.startswith((" ", "Directory of ", "Volume ")):
            continue
        base = line[:8].rstrip()
        ext = line[9:12].rstrip()
        names.append(f"{base}.{ext}" if ext else base)
    return names


def _check_detailed_and_sort(workdir, execute):
    """Exercise detailed dir/ls output, hidden filtering, and sorting options."""
    image = workdir / "dir-sort.img"
    mtools("mformat", image, "-C", "-f", "1440", "::")
    mtools("mmd", image, "::/SUB")
    entries = {
        "/ZEBRA.TXT": b"12",
        "/ALPHA.BIN": b"123456",
        "/MID.LOG": b"1234",
        "/HIDE.TXT": b"secret",
    }
    tmp = workdir / "entry.bin"
    for path, data in entries.items():
        tmp.write_bytes(data)
        mtools("mcopy", image, tmp, f"::{path}")
    mtools("mattrib", image, "+h", "::/HIDE.TXT")

    commands = (
        "dir",
        "dir /a",
        "dir /w",
        "ls",
        "ls -a",
        "ls -l",
        "dir /on",
        "dir /og",
        "dir /o-s",
        "ls -S",
        "ls -r",
        "ls -U",
    )
    transcript = execute(image, "monitor", *commands)
    blocks = transcript.split("\n> ")
    blocks[0] = blocks[0][2:]
    outputs = {block.partition("\n")[0]: block.partition("\n")[2].strip() for block in blocks}

    # Detailed dir uses MS-DOS layout: header, 8+3 split names, <DIR>, 12h time, footer.
    dir_out = outputs["dir"]
    if (not dir_out.startswith("Directory of Z:\\\n")
            or "HIDE" in dir_out
            or "SUB          <DIR>    " not in dir_out
            or "ALPHA    BIN        6 " not in dir_out
            or "3 file(s)       12 bytes" not in dir_out
            or "1 dir(s)  " not in dir_out
            or "KiB free" not in dir_out):
        raise AssertionError(f"Unexpected detailed dir output:\n{dir_out}")
    dos_rows = [line for line in dir_out.splitlines()
                if line and not line.startswith((" ", "Directory of ", "Volume "))]
    for row in dos_rows:
        stamp = row[22:]
        if (len(row) != 37 or len(stamp) != 15 or stamp[-1] not in ("a", "p")
                or stamp[2] != "-" or stamp[5] != "-" or stamp[11] != ":"):
            raise AssertionError(f"Unexpected MS-DOS dir row: {row!r}")
    if _dos_listing_names(dir_out) != ["ALPHA.BIN", "MID.LOG", "SUB", "ZEBRA.TXT"]:
        raise AssertionError(f"Expected default dir sorted by name:\n{dir_out}")

    if ("HIDE     TXT" not in outputs["dir /a"]
            or "4 file(s)       18 bytes" not in outputs["dir /a"]
            or "1 dir(s)  " not in outputs["dir /a"]):
        raise AssertionError(f"Unexpected dir /a output:\n{outputs['dir /a']}")

    # Wide dir /w prints DOS header, sorted entries with bracketed dirs, and DOS footer.
    dir_w_lines = outputs["dir /w"].splitlines()
    if (dir_w_lines[0] != "Directory of Z:\\"
            or dir_w_lines[1] != ""
            or dir_w_lines[2].split() != ["ALPHA.BIN", "MID.LOG", "[SUB]", "ZEBRA.TXT"]
            or "3 file(s)       12 bytes" not in dir_w_lines[3]
            or "1 dir(s)  " not in dir_w_lines[4]
            or "KiB free" not in dir_w_lines[4]):
        raise AssertionError(f"Unexpected dir /w output:\n{outputs['dir /w']}")

    # Wide ls hides HIDE.TXT by default, sorts by name, omits item count, and -a includes hidden.
    ls_names = outputs["ls"].split()
    if ls_names != ["ALPHA.BIN", "MID.LOG", "SUB/", "ZEBRA.TXT"] or "item(s)" in outputs["ls"]:
        raise AssertionError(f"Unexpected ls output: {outputs['ls']!r}")
    if "HIDE.TXT" not in outputs["ls -a"]:
        raise AssertionError(f"Expected HIDE.TXT in ls -a:\n{outputs['ls -a']}")

    # ls -l uses Unix layout: drhsa attrs, size, ISO date/time, name; no footer, KiB free, or <DIR>.
    ls_l_out = outputs["ls -l"]
    if "KiB free" in ls_l_out or "<DIR>" in ls_l_out or "item(s)" in ls_l_out:
        raise AssertionError(f"Unexpected ls -l output:\n{ls_l_out}")
    ls_l_rows = ls_l_out.splitlines()
    if (len(ls_l_rows) != 4
            or not any(r.startswith("d----        0 20") and r.endswith(" SUB") for r in ls_l_rows)
            or not any(r.startswith("----a        6 20") and r.endswith(" ALPHA.BIN")
                       for r in ls_l_rows)):
        raise AssertionError(f"Unexpected ls -l rows:\n{ls_l_out}")

    # Sorting checks.
    if _dos_listing_names(outputs["dir /on"]) != ["ALPHA.BIN", "MID.LOG", "SUB", "ZEBRA.TXT"]:
        raise AssertionError(f"Unexpected dir /on: {outputs['dir /on']!r}")
    if _dos_listing_names(outputs["dir /og"]) != ["SUB", "ALPHA.BIN", "MID.LOG", "ZEBRA.TXT"]:
        raise AssertionError(f"Unexpected dir /og: {outputs['dir /og']!r}")
    if _dos_listing_names(outputs["dir /o-s"]) != ["ALPHA.BIN", "MID.LOG", "ZEBRA.TXT", "SUB"]:
        raise AssertionError(f"Unexpected dir /o-s: {outputs['dir /o-s']!r}")
    ls_size = outputs["ls -S"].split()
    if ls_size != ["ALPHA.BIN", "MID.LOG", "ZEBRA.TXT", "SUB/"]:
        raise AssertionError(f"Unexpected ls -S: {ls_size!r}")
    ls_rev = outputs["ls -r"].split()
    if ls_rev != ["ZEBRA.TXT", "SUB/", "MID.LOG", "ALPHA.BIN"]:
        raise AssertionError(f"Unexpected ls -r: {ls_rev!r}")
    ls_unsorted = outputs["ls -U"].split()
    if sorted(ls_unsorted) != ["ALPHA.BIN", "MID.LOG", "SUB/", "ZEBRA.TXT"]:
        raise AssertionError(f"Unexpected ls -U: {ls_unsorted!r}")


def _check_file_and_volume_cmds(workdir, execute):
    """Exercise attrib, chmod stub, touch, copy/cp overwrite & timestamps, typed delete, df, and sync."""
    image = workdir / "file-vol.img"
    mtools("mformat", image, "-C", "-f", "1440", "::")
    mtools("mmd", image, "::/SUB")
    src = workdir / "src.txt"
    src.write_bytes(b"hello world\n")
    # Set an older timestamp on SRC.TXT so copy preservation is observable.
    old_ts = datetime(2020, 5, 6, 8, 10).timestamp()
    os.utime(src, (old_ts, old_ts))
    mtools("mcopy", image, "-m", src, "::/SRC.TXT")
    other = workdir / "other.txt"
    other.write_bytes(b"old\n")
    mtools("mcopy", image, other, "::/DST.TXT")
    img = workdir / "disk.img"
    img.write_bytes(b"\0" * (77 * 32 * 137))
    mtools("mcopy", image, img, "::/DISK.IMG")

    commands = (
        "attrib",
        "attrib +r +h +s -a SRC.TXT",
        "attrib SRC.TXT",
        "del SRC.TXT",
        "attrib -r -h -s +a SRC.TXT",
        "attrib +x SRC.TXT",
        "chmod +r SRC.TXT",
        "touch NEW.TXT",
        "touch SRC.TXT",
        "copy SRC.TXT COPY1.TXT",
        "copy SRC.TXT DST.TXT",
        "copy /y SRC.TXT DST.TXT",
        "cp -f SRC.TXT COPY1.TXT",
        "copy /y SRC.TXT SRC.TXT",
        "del SUB",
        "rm SUB",
        "rmdir COPY1.TXT",
        "rd COPY1.TXT",
        "del MISSING*.TXT",
        "mount 0 /DISK.IMG",
        "attrib +r /DISK.IMG",
        "copy /y SRC.TXT /DISK.IMG",
        "sync",
        "mount",
        "unmount 0",
        "df",
    )
    transcript = execute(image, "monitor", *commands)
    blocks = transcript.split("\n> ")
    blocks[0] = blocks[0][2:]
    outputs = {block.partition("\n")[0]: block.partition("\n")[2].strip() for block in blocks}

    if "----a SRC.TXT" not in outputs["attrib"]:
        raise AssertionError(f"Unexpected attrib output:\n{outputs['attrib']}")
    if "d---- SUB" not in outputs["attrib"].splitlines():
        raise AssertionError(f"Expected 'd---- SUB' without trailing slash:\n{outputs['attrib']}")
    if "-rhs- SRC.TXT" not in outputs["attrib SRC.TXT"]:
        raise AssertionError(f"Unexpected attrib SRC.TXT:\n{outputs['attrib SRC.TXT']}")
    if "access denied" not in outputs["del SRC.TXT"]:
        raise AssertionError(f"Expected AM_RDO del failure:\n{outputs['del SRC.TXT']}")
    if "invalid attribute" not in outputs["attrib +x SRC.TXT"]:
        raise AssertionError(f"Expected invalid attribute:\n{outputs['attrib +x SRC.TXT']}")
    if outputs["chmod +r SRC.TXT"] != "use attrib":
        raise AssertionError(f"Unexpected chmod stub output: {outputs['chmod +r SRC.TXT']!r}")
    if "already exists" not in outputs["copy SRC.TXT DST.TXT"]:
        raise AssertionError(f"Expected overwrite refusal:\n{outputs['copy SRC.TXT DST.TXT']}")
    if outputs["copy /y SRC.TXT DST.TXT"] != "" or outputs["cp -f SRC.TXT COPY1.TXT"] != "":
        raise AssertionError(f"Expected overwrite success:\n{transcript}")
    if "access denied" not in outputs["copy /y SRC.TXT SRC.TXT"]:
        raise AssertionError(f"Expected self-copy refusal:\n{outputs['copy /y SRC.TXT SRC.TXT']}")
    if "is a directory" not in outputs["del SUB"] or "is a directory" not in outputs["rm SUB"]:
        raise AssertionError(f"Expected typed del failure:\n{transcript}")
    if "not a directory" not in outputs["rmdir COPY1.TXT"] or "not a directory" not in outputs["rd COPY1.TXT"]:
        raise AssertionError(f"Expected typed rmdir failure:\n{transcript}")
    if outputs["del MISSING*.TXT"] != "file not found":
        raise AssertionError(f"Expected zero-match file not found: {outputs['del MISSING*.TXT']!r}")
    if "access denied" not in outputs["attrib +r /DISK.IMG"]:
        raise AssertionError(f"Expected mounted image attrib guard:\n{outputs['attrib +r /DISK.IMG']}")
    if "access denied" not in outputs["copy /y SRC.TXT /DISK.IMG"]:
        raise AssertionError(f"Expected mounted image overwrite guard:\n{outputs['copy /y SRC.TXT /DISK.IMG']}")
    if outputs["sync"] != "" or "A: DISK.IMG (R/W)" not in outputs["mount"]:
        raise AssertionError(f"Expected sync to preserve mount:\n{transcript}")
    df_line = outputs["df"]
    if " KiB total, " not in df_line or " KiB used, " not in df_line or not df_line.endswith(" KiB free"):
        raise AssertionError(f"Unexpected df output: {df_line!r}")

    # Confirm NEW.TXT exists and is empty, SUB and COPY1.TXT survived, and timestamps match.
    assert mtools("mtype", image, "::/NEW.TXT") == b""
    assert mtools("mtype", image, "::/DST.TXT") == b"hello world\n"
    assert mtools("mtype", image, "::/COPY1.TXT") == b"hello world\n"
    mtools("mdir", image, "::/SUB/")
    # Verify touch updated SRC.TXT and copy preserved SRC.TXT's timestamp on COPY1.TXT/DST.TXT.
    dir_out = execute(image, "monitor", "dir")
    src_line = next(line for line in dir_out.splitlines() if line.startswith("SRC      TXT "))
    dst_line = next(line for line in dir_out.splitlines() if line.startswith("DST      TXT "))
    copy1_line = next(line for line in dir_out.splitlines() if line.startswith("COPY1    TXT "))
    src_stamp = src_line[22:37]
    if src_stamp.startswith("05-06-20"):
        raise AssertionError(f"Expected touch to update SRC.TXT timestamp: {src_line!r}")
    if dst_line[22:37] != src_stamp or copy1_line[22:37] != src_stamp:
        raise AssertionError(f"Timestamp mismatch: src={src_line!r} dst={dst_line!r} copy1={copy1_line!r}")


def _check_output(transcript):
    blocks = transcript.split("\n> ") if transcript.startswith("> ") else []
    if len(blocks) != len(EXPECTED_OUTPUT):
        raise AssertionError(f"Expected {len(EXPECTED_OUTPUT)} monitor commands\n{transcript}")
    blocks[0] = blocks[0][2:]
    for block, (expected_command, expected) in zip(blocks, EXPECTED_OUTPUT):
        command, _, output = block.partition("\n")
        actual = output.encode("latin1") if isinstance(expected, bytes) else output.strip()
        if isinstance(expected, tuple):
            if command == "dir /w":
                lines = output.splitlines()
                if (len(lines) < 5
                        or lines[0] != " Directory of Z:\\TESTS"
                        or lines[1] != ""
                        or "5 file(s)" not in lines[-2]
                        or "bytes" not in lines[-2]
                        or "1 dir(s)" not in lines[-1]
                        or "KiB free" not in lines[-1]):
                    raise AssertionError(
                        f"{expected_command!r} unexpected DOS dir /w output:\n{output}\n"
                        f"Monitor transcript\n{transcript}"
                    )
                rows = lines[2:-2]
                expected_rows = [5, len(expected) - 5]
                if [len(row.split()) for row in rows] != expected_rows:
                    raise AssertionError(
                        f"{expected_command!r} expected 5-column rows {expected_rows}, "
                        f"got {rows!r}\nMonitor transcript\n{transcript}"
                    )
                if any(len(row) > 80 for row in rows):
                    raise AssertionError(
                        f"{expected_command!r} exceeded 80 columns: {rows!r}\n"
                        f"Monitor transcript\n{transcript}"
                    )
                actual = sorted(token for row in rows for token in row.split())
                expected = sorted(expected)
            else:
                if "item(s)" in actual:
                    raise AssertionError(
                        f"{expected_command!r} unexpectedly printed item count: {actual!r}\n"
                        f"Monitor transcript\n{transcript}"
                    )
                if command in ("ls", "ls /"):
                    rows = actual.splitlines()
                    expected_rows = [5, len(expected) - 5]
                    if [len(row.split()) for row in rows] != expected_rows:
                        raise AssertionError(
                            f"{expected_command!r} expected 5-column rows {expected_rows}, "
                            f"got {rows!r}\nMonitor transcript\n{transcript}"
                        )
                    if any(len(row) > 80 for row in rows):
                        raise AssertionError(
                            f"{expected_command!r} exceeded 80 columns: {rows!r}\n"
                            f"Monitor transcript\n{transcript}"
                        )
                actual = sorted(actual.split())
                expected = sorted(expected)
        if command != expected_command or actual != expected:
            raise AssertionError(
                f"{expected_command!r} expected {expected!r}, got {command!r} with {actual!r}\n"
                f"Monitor transcript\n{transcript}"
            )


def run(workdir, execute):
    """Run the absolute-path scenario on a fresh mtools image."""
    image = workdir / "monitor.img"
    mtools("mformat", image, "-C", "-f", "1440", "::")
    for directory in DIRECTORIES:
        mtools("mmd", image, f"::{directory}")
    payload_file = workdir / "payload.bin"
    for path, contents in FIXTURES.items():
        payload_file.write_bytes(contents)
        mtools("mcopy", image, payload_file, f"::{path}")

    transcript = execute(image, "monitor", *(line for line, _ in EXPECTED_OUTPUT))
    _check_output(transcript)
    _check_detailed_and_sort(workdir, execute)
    _check_file_and_volume_cmds(workdir, execute)

    removed = ("/SAME.TXT", "/WIPE1.BAK", "/WIPE2.BAK")
    moved = ("/TESTS/MOVE1.TXT", "/TESTS/MOVE2.TXT")
    remaining = {path: data for path, data in FIXTURES.items() if path not in removed + moved}
    remaining["/COPY.BIN"] = FIXTURES["/TESTS/COPY.BIN"]
    for path in moved:
        remaining[path.removeprefix("/TESTS")] = FIXTURES[path]
    try:
        for path, expected in remaining.items():
            actual = mtools("mtype", image, f"::{path}")
            if actual != expected:
                raise AssertionError(f"{path} expected {expected!r}, got {actual!r}")
        for path in (*removed, *moved, "/EMPTY", "/TESTS/ROOT.IMG"):
            mtools("mdir", image, f"::{path}", missing=True)
        mtools("mdir", image, "::/KEEPONE/")
    except (AssertionError, RuntimeError) as error:
        raise AssertionError(f"{error}\nMonitor transcript\n{transcript}") from error
