"""Run staged guest binaries against disposable FAT images."""

import re
import shutil

from .fixtures import mtools, require


Z8CTEST = (
    "dma_probe", "cpu_speed", "prg_args", "fat_file_io",
    "rtc_clock", "iox_selectors", "block_read", "mailbox_move",
)
BDOSTEST = (
    "bdos_vectors", "bdos_allocvec", "bdos_make_write", "bdos_open_read",
    "bdos_size_rand", "bdos_wrrand_zf", "bdos_sfirst_snext", "bdos_rename",
    "bdos_attrib", "bdos_ro_guard", "bdos_user_aliases", "zsdos_file_dates",
    "bdos_delete",
)
ACIATEST = (
    "acia_pairs", "acia_loopback",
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
GUEST_BENCH_ROWS = dict.fromkeys(("selector-out", "selector-in", "fgetfree"), 4096)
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

    bad = batch("bad-reply", "bench-bad", ["FAIL: SELECTOR", "FAIL: FGETFREE", "FAIL: incomplete benchmark"])
    require(not re.search(r"^BENCH ns (selector-|fgetfree)", bad, re.M), template,
            "no timings for incomplete guest batches", bad)
    samples = []
    counts = {**BOARD_BENCH_ROWS, **GUEST_BENCH_ROWS}
    timings = {name: [] for name in counts}
    for i in range(3):
        output = batch(f"batch-{i + 1}", "bench", ["PASS: SELECTOR 4096", "PASS: FGETFREE 4096"])
        rows = re.findall(r"^BENCH ns ([a-z0-9-]+) (\d+) (\d+)$", output, re.M)
        require(len(rows) == len(counts) and {name: int(n) for name, n, _ in rows} == counts,
                template, "one timing per operation with the expected count", output)
        for name, n, total in rows:
            require(int(total) > 0 or name == "timer", template, "positive timing", output)
            timings[name].append(int(total) / int(n))
        times = re.findall(r"^FGETFREE 4096 (\d+\.\d+) s$", output, re.M)
        require(len(times) == 1 and float(times[0]) > 0, template, "one FGETFREE timing", output)
        samples.append(float(times[0]) * 1e6 / 4096)
        print(f"4096 requests in {times[0]} s, {samples[-1]:.3f} us/request")
    for name, values in timings.items():
        print(f"{name:14} {sum(values) / len(values):9.1f} ns/op mean, "
              f"range {min(values):.1f} to {max(values):.1f}")
    print(f"Host FGETFREE mean {sum(samples) / len(samples):.3f} us/request, "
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

    # cat inserts CR for bare LF and must preserve CRLF across a 512-byte read.
    first_line = "native FAT read"
    second_line = "x" * (511 - len(first_line) - 1)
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
    image, output = launch("greet-step", "loadbin 1000 /examples/greet.prg 6",
                           "break opfetch 1000", "debug 1000", "break opfetch",
                           "watch opfetch 1000 1005", "step", "run")
    require(output.count("opfetch break") == 1 and "01003 21 " in output and
            "opfetch break at 1003\n" in output, image, "step from 1000h to 1003h", output)
    check_tail(image, output, "Hello from my program!")

    # Stop in SET_TICKS after its first operand, complete the setter and
    # verify idle CTRL and DATA with no write into the neighboring bank.
    image, output = launch("debug-control", "base 20000", "poke 9000 ff ff ff ff ff ff",
                           "poke 19000 99", "poke 0 3e 14 d3 05 af d3 06 3e 90 d3 06"
                           " 3e 02 d3 06 af d3 06 21 00 90 db 05 77 23 db 06 77 76",
                           "watch iowr 06", "break iowr 06", "debug 0", "dump 9000 9005",
                           "break iowr off", "run", "dump 9000 9005", "dump 19000 19001")
    for marker in ("iowr break at 0006", "29000  FF FF FF FF  FF FF",
                   "29000  00 FF FF FF  FF FF", "39000  99"):
        require(output.upper().count(marker.upper()) == 1, image, marker, output)

    # Stop after issuing SYSINFO. Attach a new route while paused, then
    # read the latched header. Reissuing SYSINFO must see the new attachment.
    image, output = launch("debug-sysinfo", "poke 0 3e 01 d3 05 21 00 90 01 06 09"
                           " ed b2 3e 01 d3 05 06 09 ed b2 76",
                           "watch iowr 05", "break iowr 05", "debug 0",
                           "attach 1 rw uart1", "break iowr off", "run", "dump 9000 9011")
    require("iowr break at 0105" in output and
            re.search(r"09000  5a 38 02 ..  00 11 00 00  00 5a 38 02  .. 00 11 22", output, re.I),
            image, "SYSINFO snapshot preserved across debugger stop; refreshed on new command", output)

    # Commit a native write, stop before reading its result and resume
    # after a monitor command. The file must contain the record exactly once.
    program = bytes.fromhex(
        "3e 30 d3 05 3e 00 d3 06 3e 11 d3 06 3e 06 d3 06 db 06"
        " 3e 32 d3 05 3e 00 d3 06 3e 12 d3 06"
        " 3e 33 d3 05 3e 03 d3 06 af d3 06"
        " 3e 44 d3 05")
    reply_pc = 0x1000 + len(program)
    program += bytes.fromhex("db 06 32 00 13 3e 48 d3 05 db 06 32 01 13 76")
    pokes = tuple(f"poke {0x1000+i:x} {program[i:i+16].hex(' ')}"
                  for i in range(0, len(program), 16))
    image, output = launch(
        "debug-write", *pokes, "poke 1100 50 41 55 53 45 2e 42 49 4e 00",
        "poke 1200 41 42 43", "poke 1300 ff ff",
        f"watch opfetch {reply_pc:x}", f"break opfetch {reply_pc:x}", "debug 1000", "dir",
        "break opfetch off", "run", "dump 1300 1301")
    require(f"opfetch break at {reply_pc:x}" in output.lower() and
            "01300  00 00" in output,
            image, "WRITE reply and CLOSE success after resumption", output)
    require(mtools("mtype", image, "::/TESTS/PAUSE.BIN") == b"ABC",
            image, "write committed exactly once", output)

    # Deliver Ctrl+] on the actual I/O strobe (including a PWM WAIT
    # sample just before it), and after dispatch. Resume without losing
    # the command or advancing the reply twice.
    for clock in ("debug", "run"):
        for timing in ("before", "after"):
            for event in (1, 2, 3):
                image, output = launch(
                    f"pause-{clock}-{timing}-{event}",
                    "poke 0 3e 01 d3 05 db 06 32 00 90 db 06 32 01 90 76",
                    clock + " 0", "run", "dump 9000 9001",
                    mode=f"pause-{timing}-{event}", report=False)
                require("09000  5A 38" in output, image,
                        "SYSINFO reply survives I/O pause exactly once", output)

    # Pause at the final length setter byte, deferred native write,
    # and its reply. The write must advance the file exactly once.
    for clock in ("debug", "run"):
        for timing in ("before", "after"):
            for event in (11, 12, 13):
                image, output = launch(
                    f"pause-write-{clock}-{timing}-{event}", *pokes,
                    "poke 1100 50 41 55 53 45 2e 42 49 4e 00",
                    "poke 1200 41 42 43", "poke 1300 ff ff",
                    clock + " 1000", "run", "dump 1300 1301",
                    mode=f"pause-{timing}-{event}", report=False)
                require("01300  00 00" in output and
                        mtools("mtype", image, "::/TESTS/PAUSE.BIN") == b"ABC",
                        image, "native write and close succeed exactly once", output)

    # FDh accepts a staged sector only on status IN. Pause before and
    # after that IN and change guest RAM before resuming.
    hdsk = " ".join(f"3e {value:02x} d3 fd" for value in (3, 0, 1, 0, 0, 0, 0x12))
    for clock in ("debug", "run"):
        for timing in ("before", "after"):
            image, output = launch(
                f"pause-hdsk-{clock}-{timing}", "mount I: BLKTEST.IMG",
                f"poke 0 {hdsk} db fd 32 00 90 76", "poke 1200 5a",
                clock + " 0", "poke 1200 a5", "run", "dump 9000 9000",
                "unmount I:", mode=f"pause-{timing}-8", report=False)
            expected = block[:512] + b"\x5a" + bytes(511) + block[1024:]
            require("09000  00" in output and mtools("mtype", image, BLOCK_PATH) == expected,
                    image, "FDh status commits the staged sector once", output)

    # An enabled HALT ends the session under either clock.
    for clock in ("debug", "run"):
        image, output = launch(
            f"{clock}-close-halt", "poke 0 3e 30 d3 05 3e 00 d3 06 3e 11 d3 06"
            " 3e 06 d3 06 db 06 76", "poke 1100 4c 4f 43 4b 2e 42 49 4e 00",
            clock + " 0", "del LOCK.BIN", report=False)
        require("LOCK.BIN" not in mtools("mdir", image, "-b", "::/TESTS/").decode(),
                image, "native file released on HALT", output)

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
                           "poke 10000 76", "run 0", mode="banks-54", report=False)
    check_tail(image, output, "K")

    # End a guest with a partially written SET_TICKS command. The next
    # launch must start with idle CTRL, cleared timer offset and new arguments.
    image, output = launch("reset-control", "poke 0 3e 14 d3 05 3e aa d3 06 d3 06 76",
                           "run 0", "/EXAMPLES/args.prg fresh", report=False)
    check_tail(image, output, "Args: 1", "0: fresh")

    image, output = launch("args", "/EXAMPLES/args.prg one two-words 3")
    check_tail(image, output, "Args: 3", "0: one", "1: two-words", "2: 3")

    image, output = launch("args-empty", "/EXAMPLES/args.prg")
    check_tail(image, output, "Args: 0")

    prefix = "/EXAMPLES/args.prg "
    argument = "x" * (255 - len(prefix))
    script = workdir / "LONG.Z8C"
    script.write_text(prefix + argument + "\n")
    mtools("mcopy", template, script, "::/TESTS/")
    image, output = launch("args-long-script", "long.z8c")
    require(output.partition(HALT)[0].replace("\r", "").rstrip("\n").endswith("Args: 1\n0: " + argument),
            image, "full argument from a maximum-length script line", output)

    # Wait for the monitor to set a guest flag after Ctrl+]. Read the
    # argument count and copy the strings only after the debugger resumes.
    pause = workdir / "PAUSE.PRG"
    pause.write_bytes(bytes.fromhex(
        "a5 54 00 01 00 90"
        " 3a 00 80 b7 28 fa 3a 00 90 32 00 81"
        " 21 01 90 11 01 81 01 10 00 ed b0 76"))
    mtools("mcopy", template, pause, "::/TESTS/")
    image = workdir / "args-pause.img"
    shutil.copyfile(template, image)
    keys = (b"base 20000\rpoke 8000 00\rpoke 19000 99\r"
            b"/TESTS/PAUSE.PRG hello\r\x1dpoke 8000 01\rrun\r"
            b"dump 8100 8110\rdump 19000 19001\rquit\r")
    output = execute(image, "interactive", keys=keys)
    require("28100  02 2F 54 45  53 54 53 2F" in output.upper() and
            "39000  99" in output, image, "guest arguments survive pause at a nonzero base", output)

    # The header's bank byte overrides the monitor base. Load across 8000h
    # and deliver arguments into a reserved region in the loaded image.
    banked = workdir / "BANKED.PRG"
    # LD A,(8101h); OUT (11h),A; LD A,(8100h); ADD A,'0'; OUT (11h),A; HALT.
    # Entry crosses the page boundary, and the argument block starts at 8100h.
    # The first byte of the argument block is the token count.
    code = bytes.fromhex("3a 01 81 d3 11 3a 00 81 c6 30 d3 11 76")
    banked.write_bytes(bytes.fromhex("a5 93 f8 7f 00 81") + code + bytes(0x209))
    mtools("mcopy", template, banked, "::/TESTS/")
    image, output = launch("prg-banks", "base 20000", "poke 0 76", "poke 7ff8 76",
                           "banked.prg two", "base", "base 10000", "dump 8000 8002",
                           "base 40000", "dump 8100 8105", mode="banks-93", report=False)
    require("b2" in output and "current base address is 20000" in output and
            "18000  C3 F8 7F" in output.upper() and
            "48100  02 62 61 6E  6B 65" in output.upper(),
            image, "PRG mapping, reset vector and arguments in the selected pages", output)

    image, output = launch("cat", "path /EXAMPLES", "cat.prg CAT.TXT")
    cat_text = f"{first_line}\r\n{second_line}\r\n{last_line}\r\n"
    require(output.partition(HALT)[0].endswith(cat_text), image,
            f"the full text with CRLF line endings ({cat_text!r})", output)

    image, output = launch("ticks", "/EXAMPLES/ticks.prg", report=False)
    ticks = re.fullmatch(r"Milliseconds: ([0-9A-F]{8})\nwaiting approx 1 second\nMilliseconds: ([0-9A-F]{8})",
                         "\n".join(guest_lines(output)[-3:]))
    require(ticks is not None, image, "two hexadecimal millisecond readings around the wait message", output)
    delta = (int(ticks[2], 16) - int(ticks[1], 16)) & 0xFFFFFFFF
    require(1000 <= delta <= 1001, image, f"1000 simulated milliseconds to elapse (got {delta})", output)

    image, output = launch("clock", "/EXAMPLES/clock.prg")
    check_tail(image, output, "26-12-10 20:30:00")

    # Change the physical clock and read the new BCD snapshot through FEh.
    image, output = launch("clock-set", "date 24 02 29 5 23 58 37", "/EXAMPLES/clock.prg")
    check_tail(image, output, "24-02-29 23:58:37")

    # Write each FEh clock format from 2000h, then halt and check the
    # monitor and a fresh guest. Only the emulated RTC gets test dates.
    for cmd, record, monitor, guest in (
        ("08", "24 02 29 12 34 56", "12:34:56 on 2/29/24", "24-02-29 12:34:56"),
        ("0a", "64 1f 01 02 03", "1:02:03 on 1/1/00", "00-01-01 01:02:03"),
    ):
        image, output = launch(f"clock-write-{cmd}", f"poke 2000 {record}",
                               f"poke 100 3e {cmd} d3 fe af d3 fe 3e 20 d3 fe 76",
                               "run 100", "date", "/EXAMPLES/clock.prg", report=False)
        require(f"The time is {monitor}" in output, image, "RTC after guest exit", output)
        check_tail(image, output, guest)

    # Native CTRL/DATA RTC setter (17h): accept a valid leap date and reject
    # an out-of-range year without disturbing the board clock.
    image, output = launch(
        "clock-write-native",
        "poke 2000 24 02 29 12 34 56 78 01 01 00 00 00",
        "poke 100 3e 17 d3 05 21 00 20 01 06 06 ed b3 db 06 32 00 90"
        " 3e 17 d3 05 06 06 ed b3 db 06 32 01 90 76",
        "run 100", "dump 9000 9001", "date", "/EXAMPLES/clock.prg", report=False)
    require("09000  00 F7" in output.upper() and
            "The time is 12:34:56 on 2/29/24" in output,
            image, "native SET_RTC accepts valid leap date and rejects year 78h", output)
    check_tail(image, output, "24-02-29 12:34:56")

    # The ZSDOS year range ends in 2077. An unavailable snapshot is all zeros.
    image, output = launch("clock-unavailable", "date 78 01 01 7 00 00 00", "/EXAMPLES/clock.prg")
    check_tail(image, output, "Cannot read the clock.")

    image, output = launch("cpmtest", "cpmtest.com")
    check_tail(image, output, "CP/M BDOS is ready.")

    image, output = launch("zsdos-serial", "attach 0 r CAT.TXT", "attach 1 r CAT.TXT", "attach 1 w AUX1.TXT",
                           "attach 2 w PUNCH.TXT", "attach 3 w LIST.TXT", "cpmtest.com serial")
    for name, expected in (("AUX1", b"n"), ("PUNCH", b"atnC"), ("LIST", b"L")):
        require(mtools("mtype", image, f"::/TESTS/{name}.TXT") == expected, image, name, output)

    image, output = launch("z8ctest", "mount 0 BLKTEST.IMG", "z8ctest block 0")
    check_suite(image, output, Z8CTEST, "Summary: 8 passed, 0 failed, 0 skipped")
    require(mtools("mtype", image, BLOCK_PATH) == block, image, "unchanged block fixture", output)
    root_entries = mtools("mdir", image, "-b", "::/").upper().splitlines()
    require(all(entry.rstrip(b"/") != b"::/_Z8CTST" for entry in root_entries),
            image, "cleanup of /_Z8CTST", output)

    image, output = launch("zsdos-debug-exit", "cpmtest.com", "debug", mode="zsdos-debug")
    check_tail(image, output, "CP/M BDOS is ready.")

    # For a malformed discovery response, stop before any BDOS setup
    # and before entering the COM program.
    for mode in ("bad-count", "bad-revision"):
        image, output = launch(f"zsdos-{mode}", "cpmtest.com", mode=mode)
        require(guest_lines(output) == ["mounted A: -> \\_CPNTST", "mounted B: -> \\_BDOSTST"],
                image, "COM not entered after a failed probe", output)

    # Force a real reset error by moving the captured standalone root
    # while the guest is stopped. Protection, default drive and DMA must
    # remain coherent and no file operation may reach either drive.
    def bdos_call(fn, de=0, result=None):
        code = bytes((0x11, de & 255, de >> 8, 0x0e, fn, 0xcd, 5, 0))
        if result is not None:
            code += bytes((0x22, result & 255, result >> 8))
        return code

    for fn in (13, 37):
        for preserve in (0, 4):
            image = workdir / f"failed-reset-{fn}-{preserve}.img"
            shutil.copyfile(template, image)
            code = (bdos_call(45, 3) + bdos_call(101, preserve) +
                    bdos_call(14, 1) + bdos_call(28) + bdos_call(26, 0x7000) +
                    bdos_call(29, result=0x9000))
            # Wait for monitor to invalidate drive A's captured path.
            wait1 = 0x100 + len(code)
            code += bytes.fromhex("3a 00 80 b7 28 fa")
            mask = 2 if fn == 37 else 0
            code += (bdos_call(fn, mask, 0x9002) +
                     bdos_call(25, result=0x9004) + bdos_call(29, result=0x9006) +
                     bdos_call(47, result=0x9008) + bdos_call(22, 0x200, 0x900a))
            # After a failed create, wait for the monitor to restore A.
            wait2 = 0x100 + len(code)
            code += bytes.fromhex("3a 01 80 b7 28 fa")
            code += (bdos_call(fn, mask, 0x900c) + bdos_call(25, result=0x900e) +
                     bdos_call(29, result=0x9010) + bdos_call(22, 0x200, 0x9012) +
                     bdos_call(16, 0x200) + b"\x76")
            assert len(code) <= 256
            com = workdir / "RESET.COM"
            com.write_bytes(code.ljust(256, b"\0") + b"\0WRONG   BIN" + bytes(24))
            mtools("mcopy", image, com, "::/TESTS/")
            keys = (f"share B /_BDOSTST\rcd /TESTS\rpoke 8000 00 00\r"
                    f"break opfetch {wait1:x}\rRESET.COM\r\x1ddebug\rbreak opfetch off\r"
                    f"cd /\rren TESTS MOVED\rpoke 8000 01\rbreak opfetch {wait2:x}\r"
                    "run\r\x1ddebug\rbreak opfetch off\rdump 9000 900b\r"
                    "ren MOVED TESTS\rpoke 8001 01\rrun\r"
                    "dump 900c 900f\rdump 9010 9013\rquit\r").encode()
            output = execute(image, "interactive", keys=keys)
            require("09000  02 00 FF 01  01 00 02 00  00 70 FF 01" in output,
                    image, "failed reset preserves local and AVR selections and blocks create", output)
            drive = "00" if fn == 13 else "01"
            mask = "02" if preserve else "00"
            status = "FF 02" if preserve and fn == 37 else "00 00"
            require(f"00 00 {drive} 00" in output and
                    f"09010  {mask} 00 {status}" in output,
                    image, "successful reset recovers selections and protection", output)
            a = mtools("mdir", image, "-b", "::/TESTS/")
            b = mtools("mdir", image, "-b", "::/_BDOSTST/")
            require((b"WRONG.BIN" in a) == (fn == 13) and
                    (b"WRONG.BIN" in b) == (fn == 37 and not preserve),
                    image, "file created only on selected drive after recovery", output)

    image, output = launch("bdostest", "bdostest.com")
    check_suite(image, output, BDOSTEST, "Summary: 13 passed, 0 failed")
    require(mtools("mdir", image, "-b", "::/_BDOSTST") == b"", image, "empty /_BDOSTST", output)

    image, output = launch("cpntest", "cpntest.prg")
    check_tail(image, output, "CPNTEST PASS")
    require(mtools("mdir", image, "-b", "::/_CPNTST") == b"", image, "empty /_CPNTST", output)

    image, output = launch("aciatest", "attach 1 rw uart1", "aciatest loopback")
    check_suite(image, output, ACIATEST, "Summary: 2 passed, 0 failed, 0 skipped")
    require("  [ACIA0 TX OK]" in guest_lines(output), image, "the ACIA0 transmit message", output)

    image, output = launch("acia-redirect", "attach 1 rw uart1", "attach 1 w OUTPUT.TXT", "aciatest loopback")
    check_tail(image, output, "Summary: 0 passed, 1 failed, 0 skipped")
    require(not mtools("mtype", image, "::/TESTS/OUTPUT.TXT"), image, "no loopback data", output)

    image, output = launch("dsktest-block", "mount 0 BLKTEST.IMG", "dsktest 0")
    require("usage: dsktest" in output and "dsk_rw_trk0" not in output,
            image, "refuse writes to a hard disk", output)
    require(mtools("mtype", image, BLOCK_PATH) == block, image, "unchanged hard disk", output)

    image, output = launch("dsktest", "mount 0 DSKTST.DSK", "dsktest 0")
    check_suite(image, output, DSKTEST, "Summary: 8 passed, 0 failed, 0 skipped")
    require(mtools("mtype", image, FLOPPY_PATH) == floppy, image, "byte-for-byte floppy restoration", output)

    # Probe the fixed control pair and confirm that CTRL reports 16 bytes.
    # Read identification, feature word and all routes without transmitting
    # anything on the connected console or auxiliary UART.
    image, output = launch("z80ctrl-ports", "survey", "about features", "attach 2 w Z80CTRL.TXT",
                           "poke 0 3e 01 d3 05 db 05 d3 15 01 06 09"
                           " ed 78 d3 15 10 fa af d3 05 db 05 d3 15 76",
                           "run 0")
    require("Board: z80ctrl REV6 (20 MHz)" in output and
            "IOX SPI masks: 0x10,0,0,0,0,0,0" in output and
            "I/O wait: 00-FF\n" in output and "rtc\n" in output and
            "  05-06 z80ctrl" in output and "  FD    hdsk\n" in output and
            "  FE    simh\n" in output and "  06    hdsk" not in output and
            "  07    simh" not in output and "Memory: 512K RAM (banked)" in output and
            "  12-13 acia1 (unattached)" in output,
            image, "survey output for fixed ports", output)
    reply = mtools("mtype", image, "::/TESTS/Z80CTRL.TXT")
    require(len(reply) == 11 and reply[:4] == bytes((16, 0x5a, 0x38, 2)) and
            (reply[4] & 0x80) == 0x80 and
            reply[5:] == bytes((0, 0x11, 0, 0x30, 0, 0)),
            image, "SYSINFO identity, RTC bit, route snapshot and cancellation", output)

    # Under J4 00-3F CTRL/DATA serves RTC and block disks while FDh and FEh stay disabled.
    probe_003f = (
        "3e 01 d3 05 db 06 db 06 db 06 db 06 32 00 90"
        " 3e 17 d3 05 21 00 91 01 06 06 ed b3 db 06 32 01 90"
        " 3e 13 d3 05 21 02 90 06 07 ed b2"
        " 3e 24 d3 05 21 06 91 06 06 ed b3 db 06 32 09 90"
        " 3e 24 d3 05 06 06 ed b3 db 06 32 0a 90"
        " db fd 32 0b 90 db fe 32 0c 90 76"
    )
    image, output = launch(
        "iowait-00-3f", "survey", "mount 4 BLKTEST.IMG",
        "/EXAMPLES/clock.prg", "/EXAMPLES/ticks.prg",
        "poke 9100 24 02 29 12 34 56 01 00 00 00 00 92 03 00 00 00 00 92",
        f"poke 0 {probe_003f}", "run 0", "dump 9000 900c", "dump 9200 9202",
        mode="iowait-00-3f", report=False)
    for line in ("I/O wait: 00-3F\n", "  05-06 z80ctrl\n",
                 "  FD    hdsk (disabled)\n", "  FE    simh (disabled)\n"):
        require(line in output, image, line.strip(), output)
    require("  06    hdsk" not in output and "  07    simh" not in output,
            image, "no low-quadrant HDSK/SIMH mirrors", output)
    require("26-12-10 20:30:00" in output and "waiting approx 1 second" in output and
            re.search(r"09000  [0-9A-F]{2} 00 00 24  02 29 12 34  56 00 FA FF  FF", output, re.I) and
            "09200  00 01 02" in output.upper(),
            image, "00-3F serves native RTC and block disks while disabling FDh/FEh", output)
    feat_match = re.search(r"09000  ([0-9A-F]{2})", output, re.I)
    require(feat_match and (int(feat_match[1], 16) & 0xA8) == 0x88,
            image, "SYSINFO reports block disk=1, SIMH=0, RTC=1 under 00-3F", output)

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
