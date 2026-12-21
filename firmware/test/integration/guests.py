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
BOARD_BENCH_ROWS = {"timer": 1, **dict.fromkeys((
    "port-in", "port-out", "read-byte", "write-byte", "read-record", "write-record",
    "read-page", "write-page", "read-bank", "write-bank", "read-window", "write-window",
    "write-block-4064", "write-block-406c",
), 256)}
GUEST_BENCH_ROWS = dict.fromkeys(("selector-out", "selector-in", "sys-info"), 4096)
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


def check_debugger(launch):
    """Check debugger stops and bus samples with the Rev 6 pin mapping."""
    def debug(case, *commands):
        return launch(case, *commands, report=False)

    for name, code, next_pc in (("ix", "dd cb 05 46", "0004"), ("iy", "fd cb ff 46", "0004"),
                                ("cb", "cb 46", "0002")):
        image, output = debug(f"debug-reset-{name}", "base 20000", f"poke 0 {code} 00 76",
                              "break opfetch", "watch opfetch 0 5", "debug 0", "step")
        stops = re.findall(r"opfetch break at (\w+)", output)
        require(stops == ["0000", next_pc] and "nop\n" in output,
                image, "first fetch and the following NOP", output)

    # Enter via JP 1000h and restrict the range to the program. Only instruction
    # starts count toward step 3, including across DD CB, FD CB, ED and CB.
    program = "poke 1000 dd cb 05 46 00 fd cb ff 46 ed 44 cb 46 76"
    image, output = debug("debug-prefix", program, "break opfetch 1000 100d",
                          "watch opfetch 1000 100d", "debug 1000", "step", "step 3", "step")
    require(re.findall(r"opfetch break at (\w+)", output) == ["1000", "1004", "100b", "100d"],
            image, "four stops at instruction boundaries", output)
    require(re.findall(r"^0([0-9a-f]{4}) ", output, re.M) ==
            ["1000", "1004", "1005", "1009", "100b", "100d"] and
            "bit 0, (ix+5)" in output and "bit 0, (iy-1)" in output,
            image, "one disassembly per instruction", output)

    image, output = debug("debug-m1", program, "watch memrd 1000 1004", "debug 1000", "bus")
    samples = [line.split() for line in output.splitlines() if line.startswith("\t")]
    expected = ["1000 dd mreq rd m1", "1001 cb mreq rd m1", "1002 05 mreq rd",
                "1003 46 F mreq rd", "1004 00 mreq rd m1", "0000 ff busrq busack halt"]
    require(samples == [line.split() for line in expected], image,
            "two M1 reads, two operands, NOP and held bus", output)

    # Interrupt the indexed instruction at a prefix or the displacement.
    # On resume the next instruction starts after the final ordinary read.
    for address in ("1000", "1003"):
        image, output = debug(f"debug-resume-{address}", "poke 1000 dd fd cb ff 46 00 76",
                              f"watch memrd {address}", f"break memrd {address}", "debug 1000",
                              "break opfetch", "watch opfetch 1000 1006", "step")
        require(re.findall(r"(\w+) break at (\w+)", output) ==
                [("memrd", address), ("opfetch", "1005")],
                image, "prefix state preserved across a memory stop", output)

    # Write and read A at ABCDh, echo once, read ACIA status, save it.
    # Port breaks match the low byte. The trace retains A in the high byte.
    image, output = debug("debug-data", "poke 0 3e 41 32 cd ab 3a cd ab d3 11 db 10 32 ce ab 76",
                          "watch memwr abcd abce", "watch memrd abcd", "watch iowr 11", "watch iord 10",
                          "break memwr abcd", "break memrd abcd", "break iowr 11", "break iord 10",
                          "debug 0", "step", "step", "step", "step", "dump abcd abce")
    samples = [" ".join(line.split()) for line in output.splitlines() if "\t" in line or " break at " in line]
    require(samples == ["abcd 41 A mreq wr", "memwr break at abcd",
                        "abcd 41 A mreq rd", "memrd break at abcd",
                        "A 4111 41 A iorq wr wait", "iowr break at 4111",
                        "4110 02 iorq rd wait", "iord break at 4110", "abce 02 mreq wr"]
            and "0ABCD  41 02" in output, image, "one dispatch per waited I/O cycle", output)


def benchmark(workdir, execute, card):
    """Reject corrupted replies before collecting three independent batches."""
    template = workdir / "benchmark.img"
    mtools("mformat", template, "-C", "-f", "1440", "::")
    mtools("mmd", template, "::/TESTS", "::/_BDOSTST", "::/_CPNTST")
    mtools("mcopy", template, card / "tests/z8ctest.prg", "::/TESTS/")

    # No HD0.IMG on this card. A late failure must leave no scratch file.
    scratch = workdir / "micro-failure.img"
    shutil.copyfile(template, scratch)
    mtools("mmd", scratch, "::/TESTS/WORK")
    path = "::/TESTS/WORK/Z8TIME.TMP"
    output = execute(scratch, "monitor", "bench micro")
    require("BENCH ns data-read " in output and "FAIL:" in output and "BENCH ns write512 " not in output,
            scratch, "incomplete file timings rejected", output)
    mtools("mtype", scratch, path, missing=True)
    existing = card / "tests/z8ctest.prg"
    mtools("mcopy", scratch, existing, path)
    output = execute(scratch, "monitor", "bench micro")
    require("FAIL:" in output and mtools("mtype", scratch, path) == existing.read_bytes(),
            scratch, "existing scratch file preserved", output)

    def batch(name, mode, expected):
        image = workdir / f"{name}.img"
        shutil.copyfile(template, image)
        output = execute(image, mode, "watch halt on", "bench", "z8ctest benchio",
                         "z8ctest bench", "bench report")
        status = [line for line in output.splitlines() if line.startswith(STATUS_PREFIXES)]
        require(status == expected and output.splitlines().count(HALT) == 2,
                image, f"{expected} and one HALT per guest", output)
        return output

    bad = batch("bad-reply", "bench-bad", ["FAIL: SELECTOR", "FAIL: SYS_INFO", "FAIL: incomplete benchmark"])
    require(not re.search(r"^BENCH ns (selector-|sys-info)", bad, re.M), template,
            "no timings for incomplete guest batches", bad)
    samples = []
    counts = {**BOARD_BENCH_ROWS, **GUEST_BENCH_ROWS}
    timings = {name: [] for name in counts}
    for i in range(3):
        output = batch(f"batch-{i + 1}", "bench", ["PASS: SELECTOR 4096", "PASS: SYS_INFO 4096"])
        rows = re.findall(r"^BENCH ns ([a-z0-9-]+) (\d+) (\d+)$", output, re.M)
        require(len(rows) == len(counts) and {name: int(n) for name, n, _ in rows} == counts,
                template, "one timing per operation with the expected count", output)
        for name, n, total in rows:
            require(int(total) > 0 or name == "timer", template, "positive timing", output)
            timings[name].append(int(total) / int(n))
        times = re.findall(r"^SYS_INFO 4096 (\d+\.\d+) s$", output, re.M)
        require(len(times) == 1 and float(times[0]) > 0, template, "one SYS_INFO timing", output)
        samples.append(float(times[0]) * 1e6 / 4096)
        print(f"4096 requests in {times[0]} s, {samples[-1]:.3f} us/request")
    for name, values in timings.items():
        print(f"{name:14} {sum(values) / len(values):9.1f} ns/op mean, "
              f"range {min(values):.1f} to {max(values):.1f}")
    print(f"Host SYS_INFO mean {sum(samples) / len(samples):.3f} us/request, "
          f"range {min(samples):.3f} to {max(samples):.3f}")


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

    check_debugger(launch)

    # Follow the monitor guide. Stop silently at the entry point, then
    # disassemble the next instruction and switch back to the PWM clock.
    image, output = launch("greet-step", "loadbin 1000 /examples/greet.prg 2",
                           "break opfetch 1000", "debug 1000", "break opfetch",
                           "watch opfetch 1000 1005", "step", "run")
    require(output.count("opfetch break") == 1 and "01003 21 " in output and
            "opfetch break at 1003\n" in output, image, "step from 1000h to 1003h", output)
    check_tail(image, output, "Hello from my program!")

    # SET_TIMER writes the timer frequency into mailbox byte 2. Stop on
    # the OUT, inspect the reply, then let the Z80 copy it to 9000h.
    image, output = launch("debug-dma", "base 20000", "poke fef2 ff", "poke 1fef2 99",
                           "poke 0 3e 17 d3 07 3a f2 fe 32 00 90 76",
                           "watch iowr 07", "break iowr 07", "debug 0", "dump fef0 fef2",
                           "run", "dump 9000 9001", "dump 1fef0 1fef2")
    for marker in ("iowr break at 1707", "2FEF0  00 00 32", "29000  32", "3FEF0  00 00 99"):
        require(output.count(marker) == 1, image, marker, output)

    # The undriven interrupt vector is FFh. IM 0 executes RST 38h, IM 1
    # enters 0038h directly, and IM 2 reads the vector across 20FFh.
    # Print I, acknowledge the timer request and halt.
    for mode, opcode, handler in ((0, "46", "38"), (1, "56", "38"), (2, "5e", "3000")):
        image, output = launch(f"irq-im{mode}", "poke fef1 01", "poke 20ff 00 30",
                               f"poke 0 31 00 f0 3e 17 d3 07 3e 20 ed 47 ed {opcode} fb 18 fe",
                               f"poke {handler} 3e 49 d3 11 3e 03 32 f1 fe 3e 17 d3 07 76",
                               "run 0", "dump fef0 fef4", report=False)
        require("\nIADDR " in output and "0FEF0  00 01 32 01" in output, image,
                "one interrupt, IRQ enabled and pending bit cleared", output)

    # With HALT ignored, the external NMI wakes the Z80. The handler
    # prints N and RETN resumes at the R. Stop on the next timer /INT.
    image, output = launch("nmi-wake", "poke 0 31 00 f0 76 3e 52 d3 11 3e 17 d3 07 76",
                           "poke 66 3e 4e d3 11 ed 45", "poke fef1 01", "break halt off",
                           "break int on", "watch int on", "run 0", mode="nmi", report=False)
    require(output.endswith("\nNRbreaking due to int signal\n"), image, "NMI return and timer stop", output)

    for signal in ("reset", "nmi"):
        image = workdir / f"stop-{signal}.img"
        shutil.copyfile(template, image)
        output = execute(image, signal, "poke 0 18 fe", f"break {signal} on", f"watch {signal} on",
                         "run 0", "poke 0 76", "watch halt on", "run 0")
        require(output.splitlines()[-2:] == [f"breaking due to {signal} signal", HALT],
                image, f"stop on external {signal}, then restart", output)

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
            image, "SPI DMA for the ADC sample and a 256-byte read", output)

    image, output = launch("bdostest", "bdostest.com")
    check_suite(image, output, BDOSTEST, "Summary: 13 passed, 0 failed")
    require(mtools("mdir", image, "-b", "::/_BDOSTST") == b"", image, "empty /_BDOSTST", output)

    image, output = launch("cpntest", "cpntest.prg")
    check_tail(image, output, "CPNTEST PASS")
    require(mtools("mdir", image, "-b", "::/_CPNTST") == b"", image, "empty /_CPNTST", output)

    image, output = launch("aciatest", "attach 1 rw uart1", "aciatest loopback")
    check_suite(image, output, ACIATEST, "Summary: 3 passed, 0 failed, 0 skipped")
    require("  [ACIA0 TX OK]" in guest_lines(output), image, "the ACIA0 transmit message", output)

    image, output = launch("dsktest", "mount 0 DSKTST.DSK", "dsktest 0")
    check_suite(image, output, DSKTEST, "Summary: 8 passed, 0 failed, 0 skipped")
    require(mtools("mtype", image, FLOPPY_PATH) == floppy, image, "byte-for-byte floppy restoration", output)

    image, output = launch("acia-redirect", "attach 1 rw uart1", "attach 1 w OUTPUT.TXT", "aciatest loopback")
    check_tail(image, output, "Summary: 0 passed, 1 failed, 0 skipped")
    require(not mtools("mtype", image, "::/TESTS/OUTPUT.TXT"), image, "no loopback data", output)

    # Verify fixed z80ctrl ports (05-07), DMA signature, timer frequency, and SYS_INFO route byte on ACIA2.
    # A DMA request must preserve the selector.
    image, output = launch("z80ctrl-ports", "survey", "about features", "attach 2 w Z80CTRL.TXT",
                           "poke 0 db 07 d3 15 3e 10 d3 05 3e 10 d3 07",  # probe, select Hz, SYS_INFO
                           "poke c db 06 d3 15 3a f9 fe d3 15 76",     # Hz and mailbox +9
                           "run 0")
    require("Board: z80ctrl REV6 (20 MHz)" in output and
            "IOX SPI masks: 0x10,0,0,0,0,0,0" in output and
            "I/O wait: 00-FF\n" in output and
            "Features:" not in output and "timer_irq\n" in output and "rtc\n" in output and
            "  05-07 z80ctrl" in output and "Memory: 512K RAM (banked)" in output and
            "  12-13 acia1 (unattached)" in output,
            image, "survey output for fixed ports", output)
    require(mtools("mtype", image, "::/TESTS/Z80CTRL.TXT") == bytes((0xa5, 50, 0x31)),
            image, "z80ctrl discovery and timer", output)

    # Verify ACIA2/3 fixed ports (14-15, 16-17), survey output, and independent attachments.
    image, output = launch("acia-files", "attach 2 r CAT.TXT", "attach 3 w OUTPUT.TXT",
                           "survey", "attach",
                           "poke 0 db 15 d3 17 db 15 d3 17 76", "run 0")
    require("  14-15 acia2\n" in output and "  16-17 acia3\n" in output and
            "  14-15 acia2 (unattached)" not in output,
            image, "attached ACIA pairs in survey", output)
    require("acia2 read CAT.TXT write none" in output and "acia3 read none write OUTPUT.TXT" in output,
            image, "independent ACIA attachments", output)
    require(mtools("mtype", image, "::/TESTS/OUTPUT.TXT") == b"na", image, "ACIA file transfer", output)

    # Reopen in append mode after a guest exit, reject conflicting files, and detach back to FFh.
    output = execute(image, "guest", "attach 1 w OUTPUT.TXT", "attach 1 r output.txt",
                     "attach 1 r CAT.TXT", "attach 1 w cat.txt", "attach",
                     "poke 0 db 13 d3 13 76", "run 0", "attach 1 rw none", "attach", "survey")
    require(output.count("file in use") == 2 and "acia1 read CAT.TXT write OUTPUT.TXT" in output
            and "acia1 read none write none" in output and "  12-13 acia1 (unattached)" in output,
            image, "ACIA conflict and detach", output)
    require(mtools("mtype", image, "::/TESTS/OUTPUT.TXT") == b"nan", image, "ACIA append", output)

    # Failed file open leaves ACIA2 unattached in survey.
    image, output = launch("acia-conflict", "attach 2 r MISSING.TXT", "survey",
                           "poke 0 76", "run 0")
    require("  14-15 acia2 (unattached)" in output,
            image, "ACIA2 stays unattached after failed open", output)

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
    require("unsupported disk image: DSKTST.DSK" in output,
            image, "mount rejects short floppy image", output)
    check_tail(image, output, "usage: dsktest [drive 0-7 with a disposable .dsk mounted]")
    require(mtools("mtype", image, FLOPPY_PATH) == short, image, "unchanged short floppy", output)
    image, output = launch("dsktest-empty-floppy", "mount 0 DSKTST.DSK", "dsktest 0", short_floppy=b"")
    require("unsupported disk image: DSKTST.DSK" in output,
            image, "mount rejects empty floppy image", output)
    check_tail(image, output, "usage: dsktest [drive 0-7 with a disposable .dsk mounted]")
    require(mtools("mtype", image, FLOPPY_PATH) == b"", image, "unchanged empty floppy", output)
