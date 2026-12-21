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

Copy the [prepared card files](../../guest/README.md#get-the-guest-binaries)
or [stage a card from source](../../guest/README.md#stage-an-sd-card).
Check that the five suites and `cpmtest.com` are in `/TESTS` and that
`zsdos.bin` is in the card root.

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
z80ctrl:/TESTS>aciatest
...
z80ctrl:/TESTS>dsktest
...
z80ctrl:/TESTS>
```

## What the suites check

### z8ctest — DMA and board services

The [z8ctest suite](../../guest/z8ctest.asm) checks the following services.

- DMA discovery, mailbox relocation and restoration, system information,
  clock divider changes, monitor arguments and buffer limits.
- The 50 Hz timer through DMA and byte I/O, RTC reads, NVRAM capacity
  and a byte round trip through DMA and the z80ctrl ports.
- FAT reads, writes, seeks, metadata, renames and directory listings,
  plus metadata for disk images with 512-byte blocks.
- IOX rejection of GPIO chip 0 and reserved selectors. An SPI request to
  an even chip must fail without changing the buffer or GPIOSEL.

The host harness also runs `z8ctest spi-mock`. Use this argument only in
the simulator. It checks the three-byte ADC reply at the slow clock and
a 256-byte read at the fast clock, both on SPI1 at address 1.
Use the [hardware procedure](hardware-validation.md#check-one-spi-transaction)
for an actual ADC.

The mailbox check skips on firmware without `SET_MB`. The RTC check skips
without RTC firmware support.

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

#### Benchmark SYS_INFO

Run `/TESTS/Z8CTEST.PRG bench` from the monitor prompt to issue 4,096
`SYS_INFO` requests. The guest checks the status, required feature bits,
clock dividers and reported CPU frequency after each request. It prints
`PASS: SYS_INFO 4096` after all replies pass or `FAIL: SYS_INFO` on the
first bad reply. The batch skips the regular suite and needs no shares.

Run `/TESTS/Z8CTEST.PRG benchio` to check selector dispatch without DMA.
Each of 4,096 writes has a matching read. Expect `PASS: SELECTOR 4096`.
The first mismatch stops the batch with `FAIL: SELECTOR`.

For a whole-command timing, measure from the final carriage return to
the next monitor prompt. This includes loading the guest and printing
the result. The [host benchmark] also times the request loop. Use the
[diagnostic build](hardware-validation.md#time-bus-operations) for
individual operations.

### bdostest — FAT-backed BDOS calls

The [bdostest suite](../../guest/bdostest.asm) uses CALL 5 to verify drive
and allocation information, sequential and random 128-byte records,
zero-filled gaps, wildcard searches, shared file access across user
numbers, rename, attributes, deletion, and write protection. It also
checks that function 102 preserves the DMA buffer, function 103 accepts a
leap-day modification stamp, and an invalid date leaves that stamp intact
in the next directory search.
The suite selects return-to-caller error handling so it can test write
protection and continue with the other checks.

### cpntest — exported-drive DMA

The [cpntest suite](../../guest/cpntest.asm) checks the service revision
and verifies the export with a marker. It creates a file, writes a record,
reopens the file, verifies all 128 bytes and EOF, then removes the file.
The last line reports `CPNTEST PASS` or `CPNTEST FAIL`.

### aciatest — ACIA and UART

The [aciatest suite](../../guest/aciatest.asm) checks the ACIA0 and ACIA1
UART routes, status ports, reset followed by polling, explicit
initialization, and UART1 baud changes and restoration. Connect ACIA1
with `attach 1 rw uart1` before running the suite. Look for `[ACIA0 TX OK]`.
If the pair check fails, the suite stops before loopback or baud changes.
The default run gives two passes and one skip. A custom UART1 baud
rate without a RomWBW code causes the baud-change check to skip too.

To run all three checks, disconnect other UART1 equipment, connect UART1
TX to UART1 RX, and run `aciatest loopback`. The loopback check sends a
byte, tests the receive IRQ flag, pauses and resumes RX with RTS, then
verifies the byte. Run `attach 1 rw none` afterwards to restore the
startup routing.

### dsktest — Altair 88-DISK

The eight checks in [dsktest](../../guest/dsktest.asm) cover mounted and
unmounted status, drive selection, head movement, sector wraparound and
sector writes and restoration. One write test checks that moving the head
flushes a pending sector.

- Without an argument, `dsktest` skips the three write checks.
- With no disk mounted, only the unmounted-unit check runs. That check
  skips if all eight units are mounted.
- With `FEAT_SIMH_FLOPPY=0`, the suite reports that the controller is
  unavailable and exits before accessing its ports.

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

Choose a free numeric drive from 0–7. Give `mount` the drive and filename,
then give `dsktest` the same drive number. `mount` accepts a filename relative
to the current directory or an absolute path from the SD card root.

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

To check the standalone loader without running the full BDOS suite,
run `cpmtest.com` from `/TESTS`. Leave the matching `zsdos.bin` in the card
root.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

The [test program](../../guest/cpmtest.asm) loads at `0100h`, checks the
drive login vector, and prints through the [BDOS runtime](../../guest/zsdos.asm)
at CP/M's `CALL 0005h` entry point.
To check filename arguments, also launch a known `.COM` that takes a
filename and confirm it can read and write a disposable file. See the
[standalone runtime](zsdos-runtime.md#from-the-monitor-to-0100h) for
runtime lookup and argument setup.

## Interpret the results

A full `z8ctest block <unit>` run reports `Summary: 11 passed, 0 failed, 0 skipped`.
With the same setup, plain `z8ctest` reports 10 passes and one skip. Check
a skip against the prerequisites above. For `FAIL: <name> (XX)`, look up the
test's `nm_*` label and routine in its source. `XX` is a hexadecimal status
or a test-specific tag. For example, `fat_file_io (08)` during setup signals
an existing scratch directory. If a floppy write check reports `E5`, the
suite could not verify restoration. Keep the image for inspection.

BDOSTEST and CPNTEST check their mapped directory before writing test files
and leave both exports mounted. Use `unshare B` and `unshare A` at the
monitor when finished. After an interrupted run, inspect any leftover files
before reusing a fixture. Z8CTEST creates and cleans up its own `/_Z8CTST`.

[host benchmark]: host-integration.md#time-sys_info-requests
