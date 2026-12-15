# Guest test suites

The five suites run at the z80ctrl monitor. On a Rev 6 board you can exercise
the fitted peripherals and check writes on disposable media. To run the
suites on an emulated Z80, select the `guests` group in the
[host integration guide](host-integration.md#choose-what-to-run).

## Set up the board

Load the firmware you want to validate on your z80ctrl board. The suites
expect the port `07h` DMA interface and [default port assignments](../reference/guest-assembly.md#console-and-byte-io).
Run `break halt on` and `break reset off` to stop on HALT alone.
Leave the default attachments in place. Use UART0 as the console,
UART1 for ACIA1, and leave ACIA2 and ACIA3 detached.

Copy the [SD-card files](../../guest/README.md#get-the-guest-binaries) from
the Rev 6 package to the card. This puts `z8ctest.prg`, `bdostest.com`,
`cpntest.prg`, `aciatest.prg`, `dsktest.prg`, and `cpmtest.com` in `/TESTS`. If you
[build locally](../../guest/README.md#build-the-guest-software), copy those files from the
assembler's output directory to `/TESTS` and `zsdos.bin` to the card root.
On the disposable card, prepare two empty directories and assign their
server drives at the monitor. The transcript assumes server drives A: and
B: are available.

```text
z80ctrl:/>mkdir /_BDOSTST
z80ctrl:/>mkdir /_CPNTST
z80ctrl:/>share B /_BDOSTST
z80ctrl:/>share A /_CPNTST
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>z8ctest
...
z80ctrl:/TESTS>bdostest
...
z80ctrl:/TESTS>cpntest
...
z80ctrl:/TESTS>aciatest
...
z80ctrl:/TESTS>dsktest
...
z80ctrl:/TESTS>
```

## What the suites check

### z8ctest — DMA and board services

The [z8ctest suite](../../guest/z8ctest.asm) covers the DMA probe, mailbox relocation and restoration, system information, clock divider changes,
monitor argument retrieval and buffer limits, and the 50 Hz timer through
both DMA and byte I/O. File tests
exercise read, write, seek, metadata, rename, and directory listing. The suite
also checks RTC reads, NVRAM capacity and a byte round trip across DMA
and z80ctrl ports, and 512-byte disk image metadata. The IOX check
rejects GPIO chip 0, checks reserved selectors and verifies that an SPI
DMA request to an even chip fails without changing the buffer or GPIOSEL.

The host harness also runs `z8ctest spi-mock`. Use this argument only in
the simulator. It checks the three-byte ADC reply at the slow clock and
a 256-byte read at the fast clock, both on SPI1 at address 1.
Use the [hardware procedure](../hardware/io-expander.md#check-one-spi-transaction)
for an actual ADC.

The mailbox check skips on firmware without `SET_MB`. The RTC check skips without RTC firmware support.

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
...
Summary: 11 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 4
z80ctrl:/TESTS>
```

### bdostest — FAT-backed BDOS calls

The [bdostest suite](../../guest/bdostest.asm) uses CALL 5 to verify drive
and allocation information, sequential and random 128-byte records,
zero-filled gaps, wildcard searches, shared file access across user
numbers, rename, attributes, deletion, and write protection. It also
checks that function 102 preserves the DMA buffer, function 103 accepts a
leap-day modification stamp, and an invalid date leaves that stamp intact
in the next directory search.
Export the empty `/_BDOSTST` directory read/write as server drive B:. The suite
selects return-to-caller error handling so it can exercise write protection
and continue with the other checks.

### cpntest — exported-drive DMA

Export the empty `/_CPNTST` directory read/write as server drive A. The
guest verifies the service revision and the export with a marker, then creates
a file, writes a record, reopens it, verifies all 128 bytes and EOF, and
removes it. The last line reports `CPNTEST PASS` or `CPNTEST FAIL`.
[Guest test](../../guest/cpntest.asm)

BDOSTEST and CPNTEST check their mapped directory before writing test files
and leave both exports mounted. Use `netunmount B` and `netunmount A` at the
monitor when finished. After an interrupted run, inspect any leftover files
before reusing a fixture. Z8CTEST creates and cleans up its own `/_Z8CTST`.

### aciatest — ACIA and UART

The [aciatest suite](../../guest/aciatest.asm) checks the default routes,
the ACIA0 and ACIA1 status ports, reset followed by polling, explicit initialization,
and UART1 baud changes and restoration. Look for `[ACIA0 TX OK]`.
If the pair check fails, the suite stops before loopback or baud changes.
The default run gives two passes and one skip. A custom UART1 baud
rate without a RomWBW code causes the baud-change check to skip too.

To run all three checks, disconnect other UART1 equipment, connect UART1
TX to UART1 RX, and run `aciatest loopback`. The loopback check sends a
byte, tests the receive IRQ flag, pauses and resumes RX with RTS, then
verifies the byte.

### dsktest — Altair 88-DISK

With `FEAT_SIMH_FLOPPY=0`, `dsktest` reports that the controller is unavailable and exits
before accessing its ports.

The eight checks in [dsktest](../../guest/dsktest.asm) cover unmounted and mounted status, drive selection, head
movement, sector wraparound, and sector writes and restoration. One write
test verifies that moving the head flushes a pending sector. Running
`dsktest` without an argument skips the three write checks. If no `.dsk`
is mounted, only the unmounted-unit check runs. That check skips if all
eight units are mounted.

For write checks, use a disposable, writable `.dsk` image. From your test
directory, copy an existing AltairZ80 or original Altair image with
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
`share` to export an SD directory to CP/NET.

```text
z80ctrl:/TESTS>mount 0 DSKTST.DSK
z80ctrl:/TESTS>dsktest 0
...
Summary: 8 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 0
z80ctrl:/TESTS>
```

The suite verifies the size and write permissions of the mounted image
before writing. If it cannot verify them, it prints `No writes performed`
and returns to the monitor. This check requires firmware with the
`z8c_floppy_info` service. The suite saves each affected sector and reads
it back after restoration.
Use a disposable image because an interrupted write can leave test data
behind.

## Direct CP/M launch

Use `cpmtest.com` from `/TESTS` and `zsdos.bin` from the card root. To
set the files up from a local build, follow the [standalone COM guide](../guides/cpm-on-fat.md#run-a-standalone-com-program).
The monitor checks the program's directory for `zsdos.bin` before the root.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

The [test program](../../guest/cpmtest.asm) loads at `0100h`, checks the
drive login vector, and prints through the [BDOS runtime](../../guest/zsdos.asm)
at CP/M's `CALL 0005h` entry point.

## Interpret the results

A full `z8ctest block <unit>` run reports `Summary: 11 passed, 0 failed, 0 skipped`.
With the same setup, plain `z8ctest` reports 10 passes and one skip. Check
a skip against the prerequisites above. For `FAIL: <name> (XX)`, look up the
test's `nm_*` label and routine in its source. `XX` is a hexadecimal status
or a test-specific tag. For example, `fat_file_io (08)` during setup signals
an existing scratch directory. If a floppy write check reports `E5`, the
suite could not verify restoration. Keep the image for inspection.
