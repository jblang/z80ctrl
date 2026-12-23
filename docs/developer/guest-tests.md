# Guest test suites

The five suites run at the z80ctrl monitor. On a Rev 6 board you can exercise
the fitted peripherals and check writes on disposable media. To run the suites
on an emulated Z80, select the `guests` group in the [host integration guide].

## Set up the board

Use the [default port assignments], including CTRL and DATA at `05h/06h`, HDSK
at `FDh` and the SIMH pseudo-device at `FEh`. Run `break halt on` and
`break reset off` to stop on HALT alone. Keep ACIA0 on UART0 for the console.
The other three ports start detached. Connect ACIA1 to UART1 for `aciatest` and
detach it afterwards.

Copy the [prepared card files] or [stage a card from source]. Check that the
five suites and `cpmtest.com` are in `/TESTS` and that `zsdos.bin` is in the
card root.

On a disposable card, create two empty directories. Use server drive B:
for `bdostest` and A: for `cpntest`. The commands below run each suite
with its default options. The sections that follow cover optional checks
that require a disk image or additional hardware.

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
z80ctrl:/TESTS>attach 1 rw uart1
z80ctrl:/TESTS>aciatest
...
z80ctrl:/TESTS>attach 1 rw none
z80ctrl:/TESTS>dsktest
...
z80ctrl:/TESTS>
```

## What the suites check

### z8ctest — DMA and board services

The [z8ctest suite] checks the following services.

- Control discovery, launch argument delivery, buffer limits and reply
  cancellation.
- SIMH CPU speed round trip, stopwatch, and clock snapshot.
- FAT reads, writes, seeks, metadata, renames and directory listings.
- GPIO rejection of private chip 0 commands.
- HDSK read and bounds checking on an optional disposable image.

The RTC check skips when the clock is unavailable.

To run the block-read check, create this 1,024-byte image on your computer
and copy it to the test directory on the SD card.

```sh
python3 -c 'with open("BLKTEST.IMG", "xb") as f: f.write(bytes(512) + bytes(range(256)) + bytes(reversed(range(256))))'
```

Choose a free monitor slot from 1–7 (4 in this example). The test compares
all 512 bytes of block 1, then checks that reading block 3 fails. It only
reads the image. Running `z8ctest` without `block <unit>` skips this check.

```text
z80ctrl:/TESTS>mount 4 BLKTEST.IMG
z80ctrl:/TESTS>z8ctest block 4
...
Summary: 9 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 4
z80ctrl:/TESTS>
```

<a id="benchmark-sys_info"></a>

#### Benchmark FGETFREE

Run `/TESTS/Z8CTEST.PRG bench` from the monitor prompt to issue 4,096
`FGETFREE` requests. The guest checks the status of each reply.
It prints
`PASS: FGETFREE 4096` after all replies pass or `FAIL: FGETFREE` on the
first bad reply. The batch skips the regular suite and needs no shares.

Run `/TESTS/Z8CTEST.PRG benchio` to check repeated SYSINFO command dispatch
without a bus grant. Each of 4,096 writes has a matching read. Expect
`PASS: SELECTOR 4096`. The first mismatch stops the batch with
`FAIL: SELECTOR`.

For a whole-command timing, measure from the final carriage return to the next
monitor prompt. This includes loading the guest and printing the result. The
[host benchmark] also times the request loop. Use the [diagnostic build] for
individual operations.

### bdostest — FAT-backed BDOS calls

The [bdostest suite] uses CALL 5 to verify drive and allocation information,
sequential and random 128-byte records, zero-filled gaps, wildcard searches,
shared file access across user numbers, rename, attributes, deletion, and write
protection. It also checks that function 102 preserves the DMA buffer, function
103 accepts a leap-day modification stamp, and an invalid date leaves that
stamp intact in the next directory search. The suite selects return-to-caller
error handling so it can test write protection and continue with the other
checks.

### cpntest — exported-drive DMA

The [cpntest suite] checks the service revision and verifies the export with a
marker. It creates a file, writes a record, reopens the file, verifies all 128
bytes and EOF, then removes the file. The last line reports `CPNTEST PASS` or
`CPNTEST FAIL`.

### aciatest — ACIA and UART

The [aciatest suite] checks the ACIA0 and ACIA1 status ports, reset followed by
polling, explicit initialization and optional UART1 loopback. Connect ACIA1
with `attach 1 rw uart1` before running the suite. Look for `[ACIA0 TX OK]`.
The default run gives one pass and one skip. If either pair is redirected, the
routing check fails and the suite stops before sending the loopback byte.

For both checks, disconnect other UART1 equipment, connect UART1 TX to
UART1 RX and run `aciatest loopback`. Verify the UART1 attachment at the
monitor before sending the test byte. The guest checks the receive IRQ
flag, pauses and resumes RX with RTS, then verifies the byte. Run
`attach 1 rw none` afterwards to restore startup routing.

### dsktest — Altair 88-DISK

The eight checks in [dsktest] cover mounted and unmounted status, drive
selection, head movement, sector wraparound and sector writes and restoration.
One write test checks that moving the head flushes a pending sector.

- Without an argument, `dsktest` skips the three write checks.
- With no disk mounted, only the unmounted-unit check runs. That check
  skips if all eight units hold 137-byte-sector floppy images.
- Check `survey` for the 88-DISK controller before running the suite.

For write checks, use a disposable, writable `.dsk` image. From your test
directory, copy an existing AltairZ80 or original Altair image with
`cp /SIMH/CPM2.DSK DSKTST.DSK`, if available. You can also make a blank
77-track image on your computer and copy it to the test directory.

```sh
python3 -c 'with open("DSKTST.DSK", "xb") as f: f.write(bytes(77 * 32 * 137))'
```

Check the image size before mounting it. The blank image above is 337,568
bytes. `mount` accepts only existing 77-track (337,568-byte) or 254-track
(1,113,536-byte) floppy images and rejects missing, empty or short files.
You can check a file on your computer with
`python3 -c 'import os; print(os.path.getsize("DSKTST.DSK"))'`.

**Use a disposable image.** An interrupted test can leave test data on
the disk. Choose a free drive from 0–7. After mounting the image, run
`mount` again and check the filename and `R/W` mode before giving
`dsktest` the same drive number.

```text
z80ctrl:/TESTS>mount 0 DSKTST.DSK
z80ctrl:/TESTS>mount
A: DSKTST.DSK (R/W)
z80ctrl:/TESTS>dsktest 0
...
Summary: 8 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 0
z80ctrl:/TESTS>
```

The 88-DISK controller reports an empty drive for block images. If the
selected drive has no floppy, `dsktest` prints its usage and returns to the
monitor. The suite saves each affected sector, restores it and reads it
back for comparison.

## Direct CP/M launch

To check the standalone loader without running the full BDOS suite,
run `cpmtest.com` from `/TESTS`. Leave the matching `zsdos.bin` in the card
root.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

The [test program] loads at `0100h`, checks the drive login vector, and prints
through the [BDOS runtime] at CP/M's `CALL 0005h` entry point. To check
filename arguments, also launch a known `.COM` that takes a filename and
confirm it can read and write a disposable file. See the [standalone runtime]
for runtime lookup and argument setup.

## Interpret the results

A full `z8ctest block <unit>` run reports
`Summary: 9 passed, 0 failed, 0 skipped`. With the same setup, plain `z8ctest`
reports 8 passes and one skip. Check a skip against the prerequisites above.
For `FAIL: <name> (XX)`, look up the test's `nm_*` label and routine in its
source. `XX` is a hexadecimal status or a test-specific tag. For example,
`fat_file_io (08)` during setup signals an existing scratch directory. If a
floppy write check reports `E5`, the suite could not verify restoration. Keep
the image for inspection.

BDOSTEST and CPNTEST check their mapped directory before writing test files
and leave both exports mounted. Use `unshare B` and `unshare A` at the
monitor when finished. After an interrupted run, inspect any leftover files
before reusing a fixture. Z8CTEST creates and cleans up its own `/_Z8CTST`.

[host benchmark]: measuring-performance.md#time-fgetfree-requests
[host integration guide]: host-integration.md#choose-what-to-run
[default port assignments]: ../reference/guest-assembly.md#console-and-byte-io
[prepared card files]: ../guides/sd-card.md#whats-on-the-card
[stage a card from source]: guest-build.md#stage-an-sd-card
[z8ctest suite]: ../../guest/z8ctest.asm
[diagnostic build]: measuring-performance.md#time-bus-operations
[bdostest suite]: ../../guest/bdostest.asm
[cpntest suite]: ../../guest/cpntest.asm
[aciatest suite]: ../../guest/aciatest.asm
[dsktest]: ../../guest/dsktest.asm
[test program]: ../../guest/cpmtest.asm
[BDOS runtime]: ../../guest/zsdos.asm
[standalone runtime]: zsdos-runtime.md#from-the-monitor-to-0100h
