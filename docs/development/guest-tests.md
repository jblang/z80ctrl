# Validation with the Z80 guest test suites

## Set up the board

Load the firmware you want to validate on your z80ctrl board. The suites
expect the port `07h` DMA interface and default port assignments. Enable
HALT detection with `haltsig halt`, use UART0 as the console, and leave
UART1 on its default serial attachment. The channel tests need channel 3
and ports `20h–25h` free. [Default port assignments](../reference/guest-assembly.md#console-and-byte-io)

Copy `z8ctest.prg`, `bdostest.prg`, `cpntest.prg`, `aciatest.prg`, and
`dsktest.prg` to a directory such as `/TESTS` on the SD card. Use the
prebuilt files or run `make -C guest` from the repository root (`gmake` if
using Homebrew GNU Make). The build puts all five in `guest/build/z80asm/`
or `guest/build/sjasmplus/`.
[Assembler setup](../../guest/README.md#build-the-guest-software)

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>z8ctest
z80ctrl:/TESTS>bdostest
z80ctrl:/TESTS>cpntest
z80ctrl:/TESTS>aciatest
z80ctrl:/TESTS>dsktest
```

## What the suites check

### z8ctest — DMA and board services

The suite covers the DMA probe, system information, clock divider changes,
monitor argument retrieval and buffer limits, and the 50 Hz timer. It
checks default channel mappings, rejected configurations, ACIA status, serial
aliases, and FatFs byte streaming over a relocated channel. File tests
exercise read, write, seek, metadata, rename, and directory listing. The suite
also checks CP/NET mount information, RTC reads and one NVRAM byte round trip,
IOX register access, and 512-byte disk image metadata. One additional check
reads a known block from an optional fixture.

The RTC check skips without RTC firmware support. The CP/NET mount check
skips when all eight drives are in use. The FatFs stream check needs a
successful file test and a free channel 3. [z8ctest.asm](../../guest/z8ctest.asm)

To run the block-read check, create this 1,024-byte image on your computer
and copy it to the test directory on the SD card.

```sh
python3 -c 'with open("BLKTEST.IMG", "xb") as f: f.write(bytes(512) + bytes(range(256)) + bytes(reversed(range(256))))'
```

Choose a free unit (4 in this example). The test compares all 512 bytes of
block 1, then checks that reading block 2 returns a range error. It only reads
the image. Running `z8ctest` without `block <unit>` skips this check.

```text
z80ctrl:/TESTS>mount 4 BLKTEST.IMG
z80ctrl:/TESTS>z8ctest block 4
z80ctrl:/TESTS>unmount 4
```

### bdostest — FAT-backed BDOS calls

The 12 checks use BDOS DMA to verify drive and allocation information,
sequential and random 128-byte records, zero-filled gaps, wildcard searches,
user filtering, rename, attributes, deletion, and write protection. Leave at
least one CP/NET drive free from `B:` through `H:`. The write-protection test
deliberately triggers `Error: BDOS 19 ... ret ff` and
`FatFs error 10: write protected` before `PASS: bdos_ro_guard`. The direct
`.COM` launch check below covers the separate BDOS runtime entry point.
[bdostest.asm](../../guest/bdostest.asm)

### cpntest — CP/NET DMA server

The 12 checks verify login and logoff, drive metadata, file and record I/O,
flush, truncate, search, rename, timestamps, and read-only/reset behavior.
The file timestamp is compared with the FAT modification date and time.
After deletion, the suite checks that both names are gone before cleanup.
The server time check verifies the reply size. Lock and unlock checks verify
protocol acknowledgments. Leave at least one CP/NET drive free from `A:`
through `H:`. [cpntest.asm](../../guest/cpntest.asm)

These three suites create `/_Z8CTST`, `/_BDOSTST`, or `/_CPNTST` as
applicable and use only a directory created by the current run. After an
interrupted run, inspect any leftover scratch directory and temporary
network mount before retrying.

### aciatest — ACIA and UART

The suite checks ACIA reset and status bits, read-only control, channel
relocation, console output, UART status, serial aliases, and UART1 baud
changes and restoration. Look for `[ACIA0 TX OK]` on the console. The default
run gives nine passes and one skip with a standard setup. A custom UART1
baud rate without a RomWBW code causes the baud-change check to skip too.

To run all ten checks, disconnect other UART1 equipment, connect UART1 TX to
UART1 RX, and run `aciatest loopback`. The RX flush check sends a byte and
waits for it to reach the receive queue before verifying that a flush empties
the queue. The alias check also sends through the UART1 alias and receives
through the primary port, then reverses direction. [aciatest.asm](../../guest/aciatest.asm)

### dsktest — Altair 88-DISK

The eight checks cover unmounted and mounted status, drive selection, head
movement, sector wraparound, and sector writes and restoration. One write
test verifies that moving the head flushes a pending sector. Running
`dsktest` without an argument skips the three write checks. If no `.dsk`
is mounted, only the unmounted-unit check runs. That check skips if all
eight units are mounted. [dsktest.asm](../../guest/dsktest.asm)

For write checks, use a disposable, writable `.dsk` image. From your test
directory, copy an existing Altair/SIMH image with
`cp /DISKS/SIMH/CPM2.DSK DSKTST.DSK`, if available. You can also make a blank
77-track image on your computer and copy it to the test directory.

```sh
python3 -c 'with open("DSKTST.DSK", "xb") as f: f.write(bytes(77 * 32 * 137))'
```

Check the image size before mounting it. The blank image above is 337,568
bytes. A writable image must already contain all 5,206 bytes through track 1,
sector 5. You can check a file on your computer with
`python3 -c 'import os; print(os.path.getsize("DSKTST.DSK"))'`.
The monitor's `mount` can create an empty file if the name is mistyped.

Choose a free numeric drive from 0–7. Give `mount` the drive and filename,
then give `dsktest` the same drive number. `mount` accepts a filename relative
to the current directory or an absolute path from the SD card root. Use
`netmount` to export an SD directory to CP/NET.

```text
z80ctrl:/TESTS>mount 0 DSKTST.DSK
z80ctrl:/TESTS>dsktest 0
z80ctrl:/TESTS>unmount 0
```

The suite verifies the size and write permissions of the mounted image
before writing. If it cannot verify them, it prints `No writes performed`
and returns to the monitor. This check requires firmware with the
`z8c_floppy_info` service. The suite saves each affected sector and reads
it back after restoration.
Use a disposable image because an interrupted write can leave test data
behind.

## Direct CP/M launch

Copy `cpmhello.com` to the test directory and `bdos.bin` to that directory or
the SD card root. Type `cpmhello` at the monitor. The program loads at
`0100h`, checks the drive login vector, and prints through CP/M's
`CALL 0005h`. Expect `CP/M BDOS is ready.` followed by the monitor prompt.
The monitor checks the current directory for `bdos.bin` before the SD card
root. [Smoke test source](../../guest/cpmhello.asm) · [BDOS runtime source](../../guest/bdos.asm)

## Interpret the results

A full `z8ctest block <unit>` run reports `Summary: 16 passed, 0 failed, 0 skipped`.
With the same setup, plain `z8ctest` reports 15 passes and one skip. Check
a skip against the prerequisites above. For `FAIL: <name> (XX)`, look up the
test's `nm_*` label and routine in its source. `XX` is a hexadecimal status
or a test-specific tag. For example, `fat_file_io (08)` during setup signals
an existing scratch directory. If a floppy write check reports `E5`, the
suite could not verify restoration. Keep the image for inspection.

A separate instruction fixture is available for disassembler work.
[z80ops.asm](../../guest/z80ops.asm)
