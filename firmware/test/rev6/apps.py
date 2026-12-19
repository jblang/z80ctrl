"""Real-world CP/M toolchain benchmarks sourced from RomWBW at runtime."""

from pathlib import Path
import re
import shutil
import time
import zlib

from integration.fixtures import mtools
from .console import MONITOR
from .media import require

APP_DIR = "/TESTS/APPS"

ROMWBW_TOOLS = (
    ("d_bascomp/u0", ("M80.COM", "L80.COM")),
    ("d_z80asm/u0", ("Z80ASM.COM",)),
    ("d_z80asm/u1", ("SLRNK.COM",)),
    ("d_hitechc/u0", (
        "CPP.COM", "P1.COM", "CGEN.COM", "OPTIM.COM", "ZAS.COM", "LINQ.COM",
        "CRTCPM.OBJ", "LIBC.LIB",
        "STDIO.H", "STDLIB.H", "STRING.H", "CTYPE.H", "HITECH.H", "LIMITS.H",
        "STDDEF.H", "STDARG.H", "CPM.H", "SYS.H", "UNIXIO.H", "STAT.H", "TIME.H",
    )),
)

OUTPUT_FILES = (
    "MBENCH.REL", "MBENCH.PRN", "MBENCH.COM",
    "SBENCH.REL", "SBENCH.LST", "SBENCH.COM",
    "CB.I", "CB.P1", "CB.AS", "CB.OPT", "CB.OBJ", "CB.COM", "CBENCH.DAT",
)

M80_COMMANDS = (
    ("m80.com mbench,mbench=mbench", "No Fatal error(s)"),
    ("l80.com mbench,mbench/n/e", "Bytes Free"),
)

Z80ASM_COMMANDS = (
    ("z80asm.com sbench/rf", "0 Error(s) Detected"),
    ("slrnk.com /p:100,sbench,sbench/n/e", "Left"),
)

HITECHC_COMMANDS = (
    "cpp.com -DCPM -DHI_TECH_C -Dz80 -I CB.C CB.I",
    "p1.com CB.I CB.P1",
    "cgen.com CB.P1 CB.AS",
    "optim.com CB.AS CB.OPT",
    "zas.com -J -N -OCB.OBJ CB.OPT",
    "linq.com -Z -Ptext=0,data,bss -C100H -OCB.COM CRTCPM.OBJ CB.OBJ LIBC.LIB",
)

# Deterministic 2 KiB payload matching CB.C's byte generator.
_CB_DATA = bytes(((i * 37) + 13) & 0xff for i in range(2048))
CBENCH_CRC = f"{zlib.crc32(_CB_DATA) & 0xffffffff:08X}"


def _build_asm_source(label, ok_text, *, m80):
    """Generate a ~18 KiB macro-heavy Z80 benchmark that verifies a 16-bit checksum."""
    lines = []
    if m80:
        lines.extend([
            "\t.Z80",
            "\tASEG",
            "\tORG\t0100H",
            "\tJP\tSTART",
        ])
    else:
        lines.extend([
            "\tCSEG",
            "\tJP\tSTART",
        ])

    # Macro emits a small helper routine that mixes its argument into HL.
    lines.extend([
        "MIX\tMACRO\tVAL",
        "\tLD\tA,VAL",
        "\tADD\tA,L",
        "\tLD\tL,A",
        "\tLD\tA,H",
        "\tADC\tA,0",
        "\tXOR\tL",
        "\tLD\tH,A",
        "\tENDM",
    ])

    expected = 0
    routines = 96
    for idx in range(routines):
        val = (idx * 29 + 7) & 0xff
        lo = expected & 0xff
        hi = (expected >> 8) & 0xff
        s = lo + val
        lo = s & 0xff
        carry = s >> 8
        hi = (hi + carry) & 0xff
        hi ^= lo
        expected = (hi << 8) | lo
        lines.append(f"; Routine {idx:03d}: accumulate constant {val:02X}H into checksum HL")
        lines.append(f"RTN{idx:03d}:\tMIX\t0{val:02X}H")
        lines.append("\tRET")

    # Add a deterministic lookup table to exercise symbol, data, and listing output.
    for row in range(64):
        vals = ", ".join(f"0{((row * 16 + col) * 13 + 5) & 0xff:02X}H" for col in range(16))
        lines.append(f"TBL{row:02d}:\tDB\t{vals}")

    lines.extend([
        "START:\tLD\tHL,0",
    ])
    for idx in range(routines):
        lines.append(f"\tCALL\tRTN{idx:03d}")
    lines.extend([
        f"\tLD\tDE,0{expected:04X}H",
        "\tOR\tA",
        "\tSBC\tHL,DE",
        "\tLD\tDE,OKMSG",
        "\tJR\tZ,SHOW",
        "\tLD\tDE,BADMSG",
        "SHOW:\tLD\tC,9",
        "\tCALL\t5",
        "\tRET",
        f"OKMSG:\tDB\t'{ok_text}',13,10,'$'",
        f"BADMSG:\tDB\t'{label} FAIL',13,10,'$'",
        "\tEND\tSTART",
    ])
    return ("\r\n".join(lines) + "\r\n\x1a").encode("ascii")


def _build_c_source():
    """Generate a ~150-line K&R C benchmark with CRC-32, prime sieve, and stdio I/O."""
    text = """\
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define SIEVE_MAX 1000
#define BUF_SIZE  128
#define DATA_BLOCKS 16
#define HEX_DIGITS "0123456789ABCDEF"

static unsigned long crc_table[256];
static unsigned char sieve[SIEVE_MAX + 1];
static unsigned char io_buf[BUF_SIZE];

static void init_crc_table()
{
    int i, j;
    unsigned long c;

    for (i = 0; i < 256; i++) {
        c = (unsigned long)i;
        for (j = 0; j < 8; j++) {
            if (c & 1L)
                c = 0xEDB88320L ^ (c >> 1);
            else
                c >>= 1;
        }
        crc_table[i] = c;
    }
}

static unsigned long crc_update(crc, data, len)
unsigned long crc;
unsigned char *data;
int len;
{
    int i;
    unsigned int idx;
    for (i = 0; i < len; i++) {
        idx = ((unsigned int)crc ^ (unsigned int)data[i]) & 0xFF;
        crc = crc_table[idx] ^ (crc >> 8);
    }
    return crc;
}

static int count_primes()
{
    int i, j, count;

    for (i = 0; i <= SIEVE_MAX; i++)
        sieve[i] = 1;
    sieve[0] = 0;
    sieve[1] = 0;
    for (i = 2; i * i <= SIEVE_MAX; i++) {
        if (sieve[i]) {
            for (j = i * i; j <= SIEVE_MAX; j += i)
                sieve[j] = 0;
        }
    }
    count = 0;
    for (i = 2; i <= SIEVE_MAX; i++) {
        if (sieve[i])
            count++;
    }
    return count;
}

static void fill_block(block_index)
int block_index;
{
    unsigned int i, pos;
    for (i = 0; i < BUF_SIZE; i++) {
        pos = (unsigned int)block_index * BUF_SIZE + i;
        io_buf[i] = (unsigned char)((pos * 37 + 13) & 0xFF);
    }
}

static void print_hex32(val)
unsigned long val;
{
    int shift;
    char out[9];

    for (shift = 0; shift < 8; shift++)
        out[shift] = HEX_DIGITS[(int)((val >> (28 - shift * 4)) & 0xFL)];
    out[8] = '\\0';
    fputs(out, stdout);
}

static int check_strings()
{
    static char *words[] = { "z80ctrl", "cpm", "fatfs", "benchmark" };
    char tmp[32];
    int i, total;

    total = 0;
    for (i = 0; i < 4; i++) {
        strcpy(tmp, words[i]);
        total += strlen(tmp);
        if (!isalpha((int)tmp[0]) && !isdigit((int)tmp[0]))
            return -1;
    }
    return total;
}

int main()
{
    FILE *fp;
    int i, primes, slen, got;
    unsigned long wcrc, rcrc;

    init_crc_table();
    primes = count_primes();
    slen = check_strings();
    if (primes != 168 || slen != 24) {
        printf("CBENCH FAIL MATH %d %d\\n", primes, slen);
        return 1;
    }

    fp = fopen("CBENCH.DAT", "wb");
    if (!fp) {
        printf("CBENCH FAIL OPENW\\n");
        return 1;
    }
    wcrc = 0xFFFFFFFFL;
    for (i = 0; i < DATA_BLOCKS; i++) {
        fill_block(i);
        wcrc = crc_update(wcrc, io_buf, BUF_SIZE);
        if (fwrite(io_buf, 1, BUF_SIZE, fp) != BUF_SIZE) {
            fclose(fp);
            printf("CBENCH FAIL WRITE\\n");
            return 1;
        }
    }
    if (fclose(fp) != 0) {
        printf("CBENCH FAIL CLOSEW\\n");
        return 1;
    }
    wcrc ^= 0xFFFFFFFFL;

    fp = fopen("CBENCH.DAT", "rb");
    if (!fp) {
        printf("CBENCH FAIL OPENR\\n");
        return 1;
    }
    rcrc = 0xFFFFFFFFL;
    for (i = 0; i < DATA_BLOCKS; i++) {
        got = (int)fread(io_buf, 1, BUF_SIZE, fp);
        if (got != BUF_SIZE) {
            fclose(fp);
            printf("CBENCH FAIL READ\\n");
            return 1;
        }
        rcrc = crc_update(rcrc, io_buf, BUF_SIZE);
    }
    fclose(fp);
    rcrc ^= 0xFFFFFFFFL;

    if (wcrc != rcrc) {
        printf("CBENCH FAIL CRC\\n");
        return 1;
    }

    fputs("CBENCH OK ", stdout);
    print_hex32(rcrc);
    fputs("\\n", stdout);
    return 0;
}
"""
    return text.replace("\n", "\r\n").encode("ascii") + b"\x1a"


def stage_files(romwbw_root, dest):
    """Copy RomWBW tool binaries and generate benchmark sources into dest."""
    dest = Path(dest)
    dest.mkdir(parents=True, exist_ok=True)
    names = []
    romwbw_root = Path(romwbw_root)
    for subdir, filenames in ROMWBW_TOOLS:
        for filename in filenames:
            src = romwbw_root / subdir / filename
            require(src.is_file(), f"Missing RomWBW tool: {src}")
            shutil.copyfile(src, dest / filename)
            names.append(filename)
    generated = {
        "MBENCH.MAC": _build_asm_source("M80", "M80 OK", m80=True),
        "SBENCH.Z80": _build_asm_source("Z80ASM", "Z80ASM OK", m80=False),
        "CB.C": _build_c_source(),
    }
    for filename, payload in generated.items():
        (dest / filename).write_bytes(payload)
        names.append(filename)
    return tuple(names)


def seed_image(image, stage, names):
    """Copy staged files into ::/TESTS/APPS on a rehearsal FAT image."""
    mtools("mmd", image, "::" + APP_DIR)
    for i in range(0, len(names), 8):
        paths = [str(Path(stage) / name) for name in names[i:i + 8]]
        mtools("mcopy", image, *paths, "::" + APP_DIR + "/")


def upload_stage(console, stage, names):
    """Upload staged tool binaries and benchmark sources once over ZMODEM."""
    console.quiet("cd /TESTS")
    require("APPS/" not in console.listing(), f"{APP_DIR} already exists")
    console.quiet("mkdir " + APP_DIR, "cd " + APP_DIR)
    for i in range(0, len(names), 8):
        batch = names[i:i + 8]
        console.transfer(stage, batch, True, timeout=180)
    require(console.listing() == set(names), f"Uploaded files mismatch in {APP_DIR}")
    console.quiet("cd /")


def delete_batched(console, names):
    """Delete files in small batches to keep monitor lines <= 79 characters."""
    for i in range(0, len(names), 4):
        console.quiet("del " + " ".join(names[i:i + 4]))


class Apps:
    """Run real-world CP/M assembler, linker, and HI-TECH C benchmarks."""

    steps = ("clock", "monitor", "m80", "z80asm", "hitechc")

    def __init__(self, console, report, names, *, cleanup_all=True):
        self.c = console
        self.report = report
        self.names = tuple(names)
        self.cleanup_all = cleanup_all
        self.ready = False
        report.setdefault("command_seconds", {})
        report["app_totals"] = {}

    def run(self):
        status = self.report["checks"]
        durations = self.report["check_seconds"] = {}
        ok = False
        try:
            for name in self.steps:
                print(f"Checking {name}", flush=True)
                status[name] = "failed"
                start = time.monotonic()
                try:
                    getattr(self, name)()
                finally:
                    durations[name] = round(time.monotonic() - start, 3)
                status[name] = "passed"
            totals = self.report["app_totals"]
            totals["all_builds"] = round(
                totals["m80_l80"] + totals["z80asm_slrnk"] + totals["hitechc_build"], 4
            )
            ok = True
        finally:
            if self.ready and self.c.cwd:
                try:
                    if not ok or self.cleanup_all:
                        self.cleanup()
                    else:
                        self.cleanup_outputs()
                    status["cleanup"] = "passed"
                except Exception as exc:
                    status["cleanup"] = str(exc)
                    if ok:
                        raise
            elif self.ready:
                status["cleanup"] = "incomplete: no confirmed monitor prompt"
        require(status["cleanup"] == "passed", "Incomplete cleanup")

    def clock(self):
        require(self.c.cwd == "/", "Start at the root monitor prompt")

    def monitor(self):
        c = self.c
        about = c.monitor("about", b"by J.B. Langston")
        self.report["firmware_banner"] = next(line.decode().strip() for line in about.splitlines()
                                              if b"by J.B. Langston" in line)
        c.quiet("base 0", "break off", "watch off", "break halt on", "break reset off", "cd " + APP_DIR)
        present = c.listing()
        require(set(self.names) <= present, f"Missing staged tools in {APP_DIR}")
        stale = [name for name in OUTPUT_FILES if name in present]
        if stale:
            delete_batched(c, stale)
        self.ready = True

    def timed_monitor(self, command, expected=None, timeout=120):
        c = self.c
        require(c.cwd, f"Cannot send {command!r} outside the monitor")
        before = c.cwd
        start = time.monotonic()
        try:
            c.send(command)
            out = c.expect(MONITOR, timeout)
        finally:
            self.report["command_seconds"][command] = time.monotonic() - start
        echo, _, reply = out.partition(b"\n")
        require(echo == command.encode() and c.cwd == before, f"{command}: {out!r} at {c.cwd}")
        require(not re.search(rb"(?im)^(?:error|invalid|unknown|failed|fail:|file not found)(?:[ :]|$)", reply),
                f"{command}: {reply!r}")
        if expected is not None:
            require(expected.encode() in reply, f"{command}: missing {expected!r} in {reply!r}")
        return reply

    def m80(self):
        elapsed = 0.0
        for command, expected in M80_COMMANDS:
            self.timed_monitor(command, expected)
            elapsed += self.report["command_seconds"][command]
        self.report["app_totals"]["m80_l80"] = round(elapsed, 4)
        reply = self.timed_monitor("mbench.com", "M80 OK")
        require(b"FAIL" not in reply, f"mbench.com failed: {reply!r}")

    def z80asm(self):
        elapsed = 0.0
        for command, expected in Z80ASM_COMMANDS:
            self.timed_monitor(command, expected)
            elapsed += self.report["command_seconds"][command]
        self.report["app_totals"]["z80asm_slrnk"] = round(elapsed, 4)
        reply = self.timed_monitor("sbench.com", "Z80ASM OK")
        require(b"FAIL" not in reply, f"sbench.com failed: {reply!r}")

    def hitechc(self):
        elapsed = 0.0
        for command in HITECHC_COMMANDS:
            reply = self.timed_monitor(command)
            require(not re.search(rb"(?im)\b(?:error|fatal|undefined|syntax|expected)\b", reply),
                    f"{command}: {reply!r}")
            elapsed += self.report["command_seconds"][command]
        self.report["app_totals"]["hitechc_build"] = round(elapsed, 4)
        expected = f"CBENCH OK {CBENCH_CRC}"
        reply = self.timed_monitor("cb.com", expected)
        require(b"FAIL" not in reply, f"cb.com failed: {reply!r}")
        self.report["app_totals"]["hitechc_run"] = round(self.report["command_seconds"]["cb.com"], 4)

    def cleanup_outputs(self):
        c = self.c
        c.quiet("base 0", "cd " + APP_DIR)
        present = c.listing()
        stale = [name for name in OUTPUT_FILES if name in present]
        if stale:
            delete_batched(c, stale)
        require(c.listing() == set(self.names), f"Unexpected files in {APP_DIR}")
        c.quiet("break off", "watch off", "break reset on", "base 0", "cd /")

    def cleanup(self):
        c = self.c
        c.quiet("break off", "watch off", "break reset on", "base 0", "cd " + APP_DIR)
        present = sorted(c.listing())
        if present:
            delete_batched(c, present)
        c.quiet("cd /", "rmdir " + APP_DIR)
        require("APPS/" not in c.listing("/TESTS"), f"{APP_DIR} was not removed")
        c.monitor("mount", b"no disk images mounted")
        c.monitor("share", b"no directories shared")
