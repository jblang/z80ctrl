"""Run staged guest binaries against disposable FAT images."""

import re
import shutil

from .fixtures import mtools, require


Z8CTEST = (
    "dma_probe", "sys_info", "clkdiv_roundtrip", "prg_args", "timer_50hz",
    "fat_file_io", "rtc_nvram", "iox_selectors",
    "disk_info_probe", "disk_block_read", "mailbox_move",
)
BDOSTEST = (
    "bdos_vectors", "bdos_allocvec", "bdos_make_write", "bdos_open_read",
    "bdos_size_rand", "bdos_wrrand_zf", "bdos_sfirst_snext", "bdos_rename",
    "bdos_attrib", "bdos_ro_guard", "bdos_user_aliases", "zsdos_file_dates",
    "bdos_delete",
)
ACIATEST = (
    "acia_pairs", "acia_loopback", "uart1_baud_rt",
)
DSKTEST = (
    "dsk_unmounted", "dsk_select_stat", "dsk_home_step", "dsk_head_sector",
    "dsk_rw_trk0", "dsk_rw_trk1", "dsk_multi_sec", "dsk_reselect",
)
HALT = "breaking due to halt signal"
FLOPPY_PATH = "::/TESTS/DSKTST.DSK"
BLOCK_PATH = "::/TESTS/BLKTEST.IMG"
STATUS_PREFIXES = ("PASS: ", "FAIL: ", "SKIP: ", "Summary: ", "ERROR: ")


def guest_lines(output):
    return output.split(HALT, 1)[0].rstrip("\r\n").splitlines()


def check_tail(image, output, *lines):
    require(guest_lines(output)[-len(lines):] == list(lines), image,
            "guest output ending with:\n" + "\n".join(lines), output)


def check_status(image, output, breaks, watches):
    """Each command lists its own signal settings. Only break lists the key."""
    sections = re.findall(r"(break|watch) status:\n(.*?)\n\nusage:", output, re.S)
    rows = [(cmd, body.splitlines()) for cmd, body in sections]
    ranges = [f"\t{name}\tdisabled" for name in ("memrd", "memwr", "iord", "iowr", "opfetch", "bus")]
    require(rows == [("break", ranges + breaks), ("watch", ranges + watches)], image,
            "separate break and watch settings", output)


def check_suite(image, output, names, summary):
    expected = [f"PASS: {name}" for name in names]
    expected.append(summary)
    actual = [line for line in guest_lines(output) if line.startswith(STATUS_PREFIXES)]
    require(actual == expected, image, "suite results:\n" + "\n".join(expected), output)


def run(workdir, execute, card):
    """Run the native demos, stock suites and failure cases from a staged card."""
    template = workdir / "guest-card.img"
    mtools("mformat", template, "-C", "-f", "1440", "::")
    mtools("mmd", template, "::/EXAMPLES", "::/TESTS", "::/_BDOSTST", "::/_CPNTST")
    mtools("mcopy", template, card / "zsdos.bin", "::/ZSDOS.BIN")
    examples = ("greet.prg", "args.prg", "cat.prg", "ticks.prg", "clock.prg", "iox.prg")
    tests = ("cpmtest.com", "bdostest.com", "cpntest.prg", "z8ctest.prg", "aciatest.prg", "dsktest.prg")
    mtools("mcopy", template, *(card / "examples" / name for name in examples), "::/EXAMPLES/")
    mtools("mcopy", template, *(card / "tests" / name for name in tests), "::/TESTS/")

    block = bytes(512) + bytes(range(256)) + bytes(reversed(range(256)))
    block_file = workdir / "BLKTEST.IMG"
    block_file.write_bytes(block)
    mtools("mcopy", template, block_file, BLOCK_PATH)

    # Vary the contents by sector and byte so a misplaced restoration is visible.
    floppy = bytes((offset + offset // 137) & 0xFF for offset in range(77 * 32 * 137))
    floppy_file = workdir / "DSKTST.DSK"
    floppy_file.write_bytes(floppy)
    mtools("mcopy", template, floppy_file, FLOPPY_PATH)

    # cat inserts CR for bare LF and must preserve CRLF across a 128-byte read.
    first_line = "native FAT read"
    second_line = "x" * (127 - len(first_line) - 1)
    last_line = "short final read"
    cat_file = workdir / "CAT.TXT"
    cat_file.write_bytes(f"{first_line}\n{second_line}\r\n{last_line}\n".encode("ascii"))
    mtools("mcopy", template, cat_file, "::/TESTS/CAT.TXT")

    def launch(case, *commands, mode="guest", short_floppy=None, report=True):
        image = workdir / f"{case}.img"
        shutil.copyfile(template, image)
        if short_floppy is not None:
            short_file = workdir / "SHORT.DSK"
            short_file.write_bytes(short_floppy)
            mtools("mcopy", image, "-o", short_file, FLOPPY_PATH)
        if report:
            commands = ("watch halt on", *commands)
        output = execute(image, mode, *commands)
        reasons = [line for line in output.splitlines() if line.startswith("breaking due to ")]
        require(reasons == ([HALT] if report else []), image,
                "one HALT message" if report else "a silent return to the monitor", output)
        return image, output

    image, output = launch("iox", "/EXAMPLES/iox.prg")
    check_tail(image, output, "A0: 0, A1: 0", "A0: 1, A1: 1")

    image, output = launch("greet", "break", "watch", "/EXAMPLES/greet.prg", report=False)
    check_status(image, output,
                 ["\thalt\tenabled", "\treset\tenabled", "\tint\tdisabled", "\tnmi\tdisabled", "\tkey\t^] (1D)"],
                 ["\thalt\tdisabled", "\treset\tdisabled", "\tint\tdisabled", "\tnmi\tdisabled"])
    check_tail(image, output, "Hello from my program!")

    image, output = launch("greet-watched", "break opfetch 1000", "break off", "break", "/EXAMPLES/greet.prg")
    require("\topfetch\tdisabled" in output, image, "break off clears address breakpoints", output)
    check_tail(image, output, "Hello from my program!")

    image, output = launch("greet-halt-only", "break reset off", "break key off", "watch int on", "break off",
                           "break", "watch", "/EXAMPLES/greet.prg")
    check_status(image, output,
                 ["\thalt\tenabled", "\treset\tdisabled", "\tint\tdisabled", "\tnmi\tdisabled", "\tkey\tdisabled"],
                 ["\thalt\tenabled", "\treset\tdisabled", "\tint\tenabled", "\tnmi\tdisabled"])
    check_tail(image, output, "Hello from my program!")

    image, output = launch("greet-unwatched", "watch reset on", "watch int on", "watch nmi on",
                           "/EXAMPLES/greet.prg", report=False)
    check_tail(image, output, "Hello from my program!")

    image, output = launch("greet-switches", "break halt off", "break", "break reset off", "break",
                           "break reset on", "break halt on", "break", "/EXAMPLES/greet.prg")
    states = re.findall(r"\thalt\t(\w+)\n\treset\t(\w+)", output)
    require(states == [("disabled", "enabled"), ("disabled", "disabled"), ("enabled", "enabled")],
            image, "independent HALT and RESET settings", output)
    check_tail(image, output, "Hello from my program!")

    for case, disable in (("greet-halt-off", "watch halt off"), ("greet-watch-off", "watch off")):
        image, output = launch(case, "watch opfetch 1000", "watch halt on", disable, "watch",
                               "/EXAMPLES/greet.prg", report=False)
        expected = "1000-1000" if disable == "watch halt off" else "disabled"
        require(f"\topfetch\t{expected}" in output, image, f"opfetch {expected}", output)
        check_tail(image, output, "Hello from my program!")

    # LD A,'K' / OUT (11h),A / HALT at a nonzero base. Leave a different
    # window selected with HALT at its reset vector, as a long ROM load can.
    image, output = launch("reset-bank", "base 20000", "poke 0 3e 4b d3 11 76",
                           "poke 10000 76", "run 0", report=False)
    check_tail(image, output, "K")

    # LD A,1Ah / OUT (7),A four times / HALT selects 1A1Ah and starts
    # another selection. Launching a fresh PRG must reset both states.
    image, output = launch("reset-mailbox", "poke 0 3e 1a d3 07 d3 07 d3 07 d3 07 76",
                           "run 0", "/EXAMPLES/args.prg fresh", report=False)
    check_tail(image, output, "Args: 1", "0: fresh")

    image, output = launch("args", "/EXAMPLES/args.prg one two-words 3")
    check_tail(image, output, "Args: 3", "0: one", "1: two-words", "2: 3")

    image, output = launch("cat", "/EXAMPLES/cat.prg CAT.TXT")
    cat_text = f"{first_line}\r\n{second_line}\r\n{last_line}\r\n"
    require(output.partition(HALT)[0].endswith(cat_text), image,
            f"the full text with CRLF line endings ({cat_text!r})", output)

    # Seed ticks with DMA SET_TIMER (LD A,17h / OUT (7),A / HALT).
    # The example polls port 6 through both the low-byte and full counter wrap.
    image, output = launch("ticks", "poke fef1 04 00 00 f0 ff ff ff",
                           "poke 0 3e 17 d3 07 76", "run 0", "/EXAMPLES/ticks.prg", report=False)
    ticks = re.fullmatch(r"Ticks: ([0-9A-F]{8})\nwaiting approx 1 second\nTicks: ([0-9A-F]{8})",
                         "\n".join(guest_lines(output)[-3:]))
    require(ticks is not None, image, "two hexadecimal tick readings around the wait message", output)
    require(ticks[1] == "FFFFFFF0", image, "the initial DMA tick count", output)
    delta = (int(ticks[2], 16) - int(ticks[1], 16)) & 0xFFFFFFFF
    require(50 <= delta <= 51, image, f"50 simulated timer ticks to elapse (got {delta})", output)

    image, output = launch("clock", "/EXAMPLES/clock.prg")
    check_tail(image, output, "26-12-10 20:30:00")

    # OUT selectors 6 down to 0 and the corresponding binary fields from 0020h.
    # Seconds commit the calendar. Read it back with the installed clock example.
    image, output = launch("clock-set", "poke 20 05 18 02 1d 17 3a 25",
                           "poke 0 21 20 00 01 05 06 ed 41 7e d3 06 23 05 f2 06 00 76",
                           "run 0", "/EXAMPLES/clock.prg", report=False)
    check_tail(image, output, "24-02-29 23:58:37")

    image, output = launch("cpmtest", "cpmtest.com")
    check_tail(image, output, "CP/M BDOS is ready.")

    image, output = launch("zsdos-serial", "attach 0 r CAT.TXT", "attach 1 r CAT.TXT", "attach 1 w AUX1.TXT",
                           "attach 2 w PUNCH.TXT", "attach 3 w LIST.TXT", "cpmtest.com serial")
    for name, expected in (("AUX1", b"n"), ("PUNCH", b"atnC"), ("LIST", b"L")):
        require(mtools("mtype", image, f"::/TESTS/{name}.TXT") == expected, image, name, output)

    image, output = launch("z8ctest", "mount 4 BLKTEST.IMG", "z8ctest block 4")
    check_suite(image, output, Z8CTEST, "Summary: 11 passed, 0 failed, 0 skipped")
    require(mtools("mtype", image, BLOCK_PATH) == block, image, "unchanged block fixture", output)
    root_entries = mtools("mdir", image, "-b", "::/").upper().splitlines()
    require(all(entry.rstrip(b"/") != b"::/_Z8CTST" for entry in root_entries),
            image, "cleanup of /_Z8CTST", output)

    image, output = launch("spi", "z8ctest spi-mock", mode="spi")
    lines = guest_lines(output)
    require("PASS: iox_selectors" in lines and not any(line.startswith("FAIL:") for line in lines),
            image, "a three-byte SPI1 exchange with the simulated ADC", output)

    image, output = launch("bdostest", "bdostest.com")
    check_suite(image, output, BDOSTEST, "Summary: 13 passed, 0 failed")
    require(mtools("mdir", image, "-b", "::/_BDOSTST") == b"", image, "empty /_BDOSTST", output)

    image, output = launch("cpntest", "cpntest.prg")
    check_tail(image, output, "CPNTEST PASS")
    require(mtools("mdir", image, "-b", "::/_CPNTST") == b"", image, "empty /_CPNTST", output)

    image, output = launch("aciatest", "aciatest loopback")
    check_suite(image, output, ACIATEST, "Summary: 3 passed, 0 failed, 0 skipped")
    require("  [ACIA0 TX OK]" in guest_lines(output), image, "the ACIA0 transmit message", output)

    image, output = launch("dsktest", "mount 0 DSKTST.DSK", "dsktest 0")
    check_suite(image, output, DSKTEST, "Summary: 8 passed, 0 failed, 0 skipped")
    require(mtools("mtype", image, FLOPPY_PATH) == floppy, image, "byte-for-byte floppy restoration", output)

    image, output = launch("acia-redirect", "attach 1 w OUTPUT.TXT", "aciatest loopback")
    check_tail(image, output, "Summary: 0 passed, 1 failed, 0 skipped")
    require(not mtools("mtype", image, "::/TESTS/OUTPUT.TXT"), image, "no loopback data", output)

    image, output = launch("floppy-moved", "assign 20 floppy", "dsktest 0")
    check_tail(image, output, "Altair controller unavailable")

    # Move all three z80ctrl ports and capture the DMA signature, timer frequency
    # and SYS_INFO route byte on ACIA2. A DMA request must preserve the selector.
    image, output = launch("z80ctrl-moved", "assign 20 z80ctrl", "attach 2 w Z80CTRL.TXT",
                           "poke 0 db 22 d3 15 3e 10 d3 20 3e 10 d3 22",  # probe, select Hz, SYS_INFO
                           "poke c db 21 d3 15 3a f9 fe d3 15 76",     # Hz and mailbox +9
                           "run 0")
    require(mtools("mtype", image, "::/TESTS/Z80CTRL.TXT") == bytes((0xa5, 50, 0x39)),
            image, "relocated z80ctrl discovery and timer", output)

    # Move ACIA2 over a free range. An overlapping move must leave both pairs intact.
    image, output = launch("acia-files", "attach 2 r CAT.TXT", "attach 3 w OUTPUT.TXT",
                           "assign 20 acia2", "assign 15 acia2", "assign", "attach",
                           "poke 0 db 21 d3 17 db 21 d3 17 76", "run 0")
    require("20-21 acia2" in output and "14-15 acia2" not in output and "16-17 acia3" in output,
            image, "complete ACIA pairs after a failed move", output)
    require("acia2 read CAT.TXT write none" in output and "acia3 read none write OUTPUT.TXT" in output,
            image, "independent ACIA attachments", output)
    require(mtools("mtype", image, "::/TESTS/OUTPUT.TXT") == b"na", image, "ACIA file transfer", output)

    # Reopen in append mode after a guest exit, and reject conflicting files.
    output = execute(image, "guest", "attach 1 w OUTPUT.TXT", "attach 1 r output.txt",
                     "attach 1 r CAT.TXT", "attach 1 w cat.txt", "attach",
                     "poke 0 db 13 d3 13 76", "run 0", "attach 1 rw none", "attach")
    require(output.count("file in use") == 2 and "acia1 read CAT.TXT write OUTPUT.TXT" in output
            and "acia1 read none write none" in output, image, "ACIA conflict and detach", output)
    require(mtools("mtype", image, "::/TESTS/OUTPUT.TXT") == b"nan", image, "ACIA append", output)

    # A blocked second port must prevent file creation. Failed opens release both ports.
    image, output = launch("acia-conflict", "assign 15 z80ctrl", "attach 2 w BAD.TXT",
                           "assign 05 z80ctrl", "attach 2 r MISSING.TXT", "assign 14 z80ctrl",
                           "assign", "poke 0 76", "run 0")
    require("ports in use" in output and "14-16 z80ctrl" in output and
            b"BAD.TXT" not in mtools("mdir", image, "-b", "::/TESTS/").upper(),
            image, "atomic pair reservation", output)

    # FAT may reuse a deleted file's directory entry while the ACIA still holds it.
    image, output = launch("acia-guard", "attach 2 w A.TXT", "attach 2 w a.txt",
                           "ren A.TXT C.TXT", "del A.TXT", "copy CAT.TXT B.TXT",
                           "attach 3 r B.TXT", "savebin 0 3 B.TXT",
                           "poke 0 3e 58 d3 15 76", "run 0")
    require("file in use" not in output, image, "reattaching the same ACIA output", output)
    require(mtools("mtype", image, "::/TESTS/A.TXT") == b"X" and
            mtools("mtype", image, "::/TESTS/B.TXT") == cat_file.read_bytes(),
            image, "protected open directory entry", output)

    short = floppy[:(32 + 6) * 137 - 1]
    image, output = launch("dsktest-short-floppy", "mount 0 DSKTST.DSK", "dsktest 0", short_floppy=short)
    check_tail(image, output, "Cannot verify a writable .dsk of at least 5206 bytes. No writes performed.")
    require(mtools("mtype", image, FLOPPY_PATH) == short, image, "unchanged short floppy", output)
