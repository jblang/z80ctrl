# Hardware Validation

Run the [smoke test] on a stock Rev 6 z80ctrl with the [CPU/RAM/RTC board].
Before the first run, [prepare a dedicated SD card] from the
[Rev 6 distribution]. Leave the card in the board between runs.

The [runner] drives UART0 at 115200 baud. It overwrites guest RAM,
writes to the test disks and corrects a stopped or inaccurate RTC
from the computer's local clock. Leave UART1 disconnected. The
[optional tests] require extra setup.

## Run the checks

Use Linux and Python 3.11 or newer. Run the commands below in PlatformIO's
Python environment from the repository root. For the board, install
`lrzsz` and pySerial and close other programs using UART0. Start at
`z80ctrl:/>` with the default debugger settings, base zero, disks
unmounted and no directories shared.

```sh
pio run -e host -t board
```

Allow several minutes at 10 MHz with the stock firmware. The runner
stops on failure. For a successful run, look for `UART0 passed` and the
elapsed time.

- To build and upload first, use `python -B firmware/test/run_board.py run --upload`.
- To compare consecutive runs, use `python -B firmware/test/run_board.py run --repeat 2`.

The runner prints the directory for each run. Open `report.json` for
individual results, RTC readings, copy times, file hashes and cleanup
status.

- `checkout_revision` identifies the host's Git `HEAD`. Record local
  changes separately. `firmware_banner` contains the author line from
  `about`. If the line omits the version, record the installed build too.
- `seconds` includes the time spent connecting to UART0 and cleaning up.
  When `setup` or `update --volume` starts the test automatically, the
  first run includes the wait for the card to return to the board.
  With `--upload`, the first run includes the build and upload.
- Use `check_seconds` to compare individual checks, `copies` for the
  [CP/M copy times], `romwbw` for boot menu, prompt and session intervals,
  `md0` for SD-free RAM-disk copies, and `command_seconds` (plus
  `command_summary` across repeats) for individual monitor and guest
  commands such as `copy DATA.BIN COPY.BIN`, `loadbin`, `savehex`,
  `loadhex`, `savebin`, `bdostest`, Altair `PIP`, and `TYPE`.

`uart.log` contains the console output. `events.log` records commands,
prompt times and transfer diagnostics. The received files stay in
`received/`.

### Rehearse without hardware

Use the extracted `sd_card/` directory and its `SIMH/CPM2.DSK` system
disk. The [host monitor] runs the checks on a temporary FAT image. This
requires no card reader or serial connection.

```sh
Z80CTRL_CARD=sd_card Z80CTRL_CPM2=sd_card/SIMH/CPM2.DSK \
    pio run -e host -t board-rehearse
```

The rehearsal reads the results directly from the image. It skips
ZMODEM and clock progression. Copy times measure the emulator.

Keep `Z80CTRL_CPM2` local to the rehearsal command. The runner tests in
`pio run -e host -t check` use their own disk images to check card
handling, recovery and serial error paths.

### Time bus operations

Use a prepared card with the [Z8CTEST benchmarks](guest-tests.md#benchmark-sys_info).
Start with the [host suite](host-integration.md#time-sys_info-requests).
Rehearse the same commands on the host before installing a diagnostic
image. Run these commands together so the runner still includes `bench`.

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
Z80CTRL_MTOOLS=firmware/.pio/build/host/mtools/mtools \
    python -B firmware/test/run_board.py rehearse --benchmark --repeat 3 \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

[Build the diagnostic images](firmware-build.md#compare-avr-compiler-and-linker-options)
and record the HEX checksum. Upload and verify each image separately.
Leave out `--upload` because it rebuilds the regular firmware.

```sh
python -B firmware/test/run_board.py run --benchmark --repeat 3
```

The runner checks the card marker, base address, clock, disks, shares
and debugger settings. It sends these commands at the root prompt.

```text
bench
/TESTS/Z8CTEST.PRG benchio
/TESTS/Z8CTEST.PRG bench
bench report
```

The first command checks Timer1 against a 512-cycle delay on the AVR.
It times 256 operations per case. The idle port must read FFh. Writes
to the bank register must select the expected data. Memory tests cover
one byte and 128-byte records within a page and across 256-byte,
32 KiB and 64 KiB boundaries, plus 512-byte unaligned guest writes at
4064h and 406Ch. The command checks the data and adjacent
bytes, restores the memory and selects the first window. Loading
the two guests then overwrites guest RAM.

The guests check 4,096 selector writes, reads and `SYS_INFO` calls each.
`bench report` stops counting and rejects incomplete or overflowed
batches. It measures dispatch through bus handoff, including any DMA
work. Use a bus trace for the guest's wait time.

Each `BENCH` line gives the unit, operation, count and total. Divide
the total by the count for cycles per operation on hardware or
nanoseconds on the host. Values include timer overhead. The `timer`
row measures an empty interval. Use `benchmark` in `report.json` for
raw values, `command_seconds` for command times including UART traffic
and `benchmark_summary` for means and ranges across successful runs
in this invocation. Use the regular firmware for final [smoke test]
and copy-time comparisons.

### Time debugger operations and sequential records

`--timed-smoke` adds bus, file and debugger timings to the [smoke test]
on diagnostic firmware. It uses the existing guests and disposable card.
Rehearse first with the same host build as the [bus tests](#time-bus-operations).

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
Z80CTRL_MTOOLS=firmware/.pio/build/host/mtools/mtools \
    python -B firmware/test/run_board.py rehearse --timed-smoke --repeat 3 \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

After verifying the diagnostic image on the board, run the same checks
over UART0. Allow about a minute per repetition.

```sh
python -B firmware/test/run_board.py run --timed-smoke --repeat 3
```

**Bus and file operations.** The runner sends `bench micro` before the
file tests. At base zero with the Z80 stopped, the AVR checks bus
ownership, samples the signals and restores the address. Each bus
row measures 128 operations, eight per iteration. A pair includes
both edges. The request strobes stay inactive during /RD and /WR
pulses. The `data-read` test selects memory for the whole batch.
The `empty` row shows the cost of timing a batch with no bus access.
Check the linked instructions before subtracting overhead. The
compiler can unroll the empty loop differently.

Leave `/TESTS/WORK/Z8TIME.TMP` absent. The command creates this file
exclusively, allocates 8 KiB, then times public FatFs calls. It syncs
each aligned 512-byte write and closes after 64 sequential 128-byte
writes. It also checks both patterns, times 128-byte and 137-byte
reads, checks the size and removes the file. If interrupted, check
for a leftover file before repeating. A separate read-only handle on
`/ROMWBW/HD0.IMG` measures 512-byte reads and 16-block seeks back
and forth at blocks 2,080 and 51,232.

**Debugger.** `bench debug` resets the Z80 and steps through NOPs at
1000h. Start at base zero with address breakpoints and watches disabled.
The command restores the reset vector, scratch memory and debugger
settings. The previous guest cannot resume. The runner checks the
listing at 1091h–10A0h and the final stop, then checks GREET as usual.

| Row | What the time includes | Count |
| --- | --- | ---: |
| `debug-step` | Release the bus, stop at the next opcode and reclaim the bus. | 16 steps |
| `debug-break` | Count eight opcode breakpoint hits per call, including one release and reclaim per call. | 128 hits |
| `debug-watch` | Obtain the bus and format and queue one disassembly line. Timing ends before waiting for the UART to drain. | 16 listings |

**Standalone BDOS.** The runner wraps BDOSTEST in `bench bdos` and
`bench report`. The five `bdos-` rows cover open, close, first and
next search combined, sequential read and sequential write. They
include unsuccessful calls and EOF probes. Check `command_seconds`
for the entire suite, which also exercises other BDOS functions.

**Altair floppy.** The runner sends `bench floppy` before the first
SIMH boot and `bench report` after leaving CP/M. The `floppy-` rows
count data reads, data writes and status or control accesses through
the copy. They include any disk work performed during dispatch.
Use the separate PIP command time for the copy alone. The runner
remounts the second disk and checks the result outside the interval.

**Sequential transfers.** The runner starts `bench records` before
booting each CP/M slice and uses `bench report` after returning to the
monitor. Each slice must complete 130 sequential reads from `DATA.BIN`
and 130 writes to the PIP destination. PIP writes under a temporary
extension before renaming the file. The count excludes marker reads,
EOF probes and close. The runner verifies the final contents of both
files after close. A failed verification or cleanup excludes the run
from the averages.

Use `slice-0-dma-read`, `slice-0-dma-write` and the corresponding
`slice-3` rows in `report.json`. Each interval covers IORQ dispatch
through the DMA handoff, including the record identification check.
The `ka-` and `ak-` rows under each slice measure local disk activity
during K to A and A to K respectively. After the marker read, three
carriage returns delimit the two commands. Block reads and writes
include positioning and sync. The `back`, `forward` and `sync` rows
measure those calls separately within the block totals. Count them
only once.

**Interpreting results.** For each timed row, `benchmark_summary`
records the count range and the mean and range of the per-run totals.
The `per_operation` statistics average each run's total divided by its
count. Runs with no calls contribute only to the totals. Timer1 uses
a divide-by-64 clock for the file and floppy tests. Before each batch
the firmware forces a wrap and checks that the overflow
interrupt counts it. At 20 MHz a single request can span nearly
53.5 seconds. An unserviced overflow, a saturated counter or a total
that exceeds 32 bits invalidates the batch. The reported totals are
CPU cycles. Use `copies` for complete PIP times, including guest work
and close.

### Compare raw disk interfaces

Use a prepared test card and stock Rev 6 firmware.
The board must run at 10 MHz with I/O wait
coverage from 00h to FFh. Leave `/SIMHTST` free and use the prepared
card's single `/ROMWBW/HD0.IMG` for the automatic mount check. Run the
direct drive tests and benchmark from the repository root.

```sh
pio run -e host -t z80asm
python -B firmware/test/run_disk_bench.py run
```

To rehearse first, build the host integration runner and use the
extracted card contents and CP/M 2.2 reference disk as for the normal
[rehearsal](#rehearse-without-hardware).

```sh
pio run -e host -t integration
python -B firmware/test/run_disk_bench.py rehearse \
    --card guest/build/sd-card --cpm2 guest/build/sd-card/SIMH/CPM2.DSK
```

The runner creates two disposable 8 MiB raw images, one read-only, a
1 KiB raw image and a copy of the test floppy. The guest checks mount
discovery, geometry, data exchange between interfaces, the last block,
invalid requests, write protection and HDSK reset behavior. After the
benchmark, the runner unmounts the images, reads back the data from the
files and removes the fixtures.

Each timed row transfers 64 KiB using 128 DMA blocks of 512 bytes or
512 HDSK records of 128 bytes by default. The nonsequential rows visit
the same 512-byte groups with a stride of 73 modulo 128. Each AltairZ80
HDSK group uses four physical sectors. Use `--romwbw` to select
RomWBW's 512-byte sectors and 256 sectors per track. This also tests
small raw images and rejects
requests past their actual file length. The RomWBW mode works with or
without `FEAT_SIMH_HDSK_ALTAIR`.

The FEh elapsed timer measures guest execution and disk I/O, including
the cost of marking or checking each 128-byte record with its block
number. After timing, the guest verifies writes through DMA and repeats
reads through the interface under test. It clears the read buffer before
each verification and compares every byte. The `benchmark` rows in
`report.json` give elapsed milliseconds and bytes per second. Use
hardware results for throughput comparisons.

## Prepare the card

Start with a dedicated FAT32 card [initialized from the distribution].
Keep the extracted `sd_card/` directory and mount the card on the computer.
The runner uses `lsblk` to identify the removable volume and `udisksctl`
to unmount it.

**Setup replaces entire directories.** Before writing to the card,
the runner copies its contents to the computer and verifies the paths
and SHA-256 hashes. It then moves the following entries, when present,
into a [backup directory] on the card.

- `/TESTS`, `/EXAMPLES` and `/ROMWBW`, including everything in them
- `/AUTOEXEC.Z8C`, `/ZSDOS.BIN` and `/SIMHBOOT.BIN`
- The guest scratch directories `/_BDOSTST` and `/_Z8CTST`

The runner installs only the [test files] needed for the smoke test.
Run `setup` once to create the card marker and host profile required
for subsequent tests and ZMODEM updates.

```sh
python -B firmware/test/run_board.py setup --volume MOUNTPOINT --port PORT \
    --card sd_card --cpm2 sd_card/SIMH/CPM2.DSK
```

Wait for the unmount message, then return the card to the powered-off
board and switch it on. The runner waits up to five minutes for the
startup banner and card marker. Testing starts automatically. Use
`--prepare-only` to stop after unmounting and run the checks later.

Each volume has its own profile, backups and results under
`~/.local/state/z80ctrl/rev6/`. Keep this directory. The default profile
is the last card prepared. Set `Z80CTRL_BOARD_PROFILE` to another saved
volume ID or pass `--profile ID` to `run`. Pass `--port PORT` if the
UART device changes. Use `Z80CTRL_BOARD_STATE` to choose another host
directory before setup.

### Test files

The runner keeps copies of these inputs in the host profile. Leave
`/_BDOSTST` and `/_Z8CTST` absent between runs.

| Location | Contents |
| --- | --- |
| `/` | The standalone runtime `ZSDOS.BIN` and floppy bootstrap `SIMHBOOT.BIN`. |
| `/AUTOEXEC.Z8C` | One line containing `type /TESTS/WORK/MARK.TXT`. |
| `/EXAMPLES` | `GREET.PRG` for bank switching and debugger checks. |
| `/ROMWBW` | `ROMWBW.ROM` and its writable combo disk `HD0.IMG`. |
| `/TESTS` | `ACIATEST.PRG`, `Z8CTEST.PRG`, `BDOSTEST.COM` and `CPMTEST.COM`. |
| `/TESTS` disk images | The [block read image] `BLKTEST.IMG` and two writable copies of `SIMH/CPM2.DSK` named `CPMTEST.DSK` and `SECOND.DSK`. |
| `/TESTS/WORK/MARK.TXT` | The volume ID and a version derived from the input file hashes. |
| `/TESTS/WORK/DATA.BIN` | 16,640 bytes (130 CP/M records). The pattern varies across records and includes 00h and 1Ah. |

### Update the card

Leave the card in the board between runs. **Update it only when a
firmware change requires matching guest programs.** With the monitor
at the root prompt, use the updated package or staged build as the source.

```sh
python -B firmware/test/run_board.py update --card sd_card
```

The runner checks the card marker and [RTC], then compares the source
files with the versions recorded in the host profile. It transfers only
changed guest files and the new marker over ZMODEM. It backs up the
files it will replace on the computer, sends the replacements to a
temporary directory on the card and reads them back for comparison.
After verification it moves the originals into the backup directory,
installs the replacements and changes the marker last. If the sources
match, it skips the transfer and backup.

The smoke test runs automatically. Use `--prepare-only` to stop after
the update. Use `--upload` to update the guest files with the current
firmware, then flash Rev 6 and test the new firmware.

### Update with a card reader

If a firmware change breaks ZMODEM, mount the card on the computer
and run the following command. This is also faster when replacing
the 49 MiB RomWBW disk image to update a client inside it.

```sh
python -B firmware/test/run_board.py update --card sd_card \
    --volume MOUNTPOINT --prepare-only
```

This path needs neither a working UART nor the ZMODEM tools. It rolls
back an interrupted serial update, backs up the card before installing
changes and unmounts it. Return the card to the powered-off board.

### Backups and recovery

Each backup on the card goes in `/BACKUPS/YYYYMMDD.NNN`. The number
starts at `001` each day and increases with each backup. The files
keep their original paths inside that directory. The computer keeps
a matching directory under `BACKUPS` in the card profile, with the
original files in `backup/`.

Keep the card backups and profile while you need automatic restoration.
Mount the card on the computer for either operation.

- To undo an interrupted card operation, run
  `python -B firmware/test/run_board.py recover --volume MOUNTPOINT`.
- To retire the card, first move any files you added under `/TESTS`,
  `/EXAMPLES` or `/ROMWBW` elsewhere. Unexpected files there stop
  restoration. Run
  `python -B firmware/test/run_board.py retire --volume MOUNTPOINT`.
  The runner saves a final host backup, restores the files it moved
  aside and removes its backup directories from the card. It leaves
  unrelated paths alone. Delete the host backups when you no longer
  need them.

If a transfer fails before the first rename, recovery saves any
incomplete copies in a separate host backup. If recovery reports an
unexpected replacement, save the changed file elsewhere. Restore the
expected version from `inputs/` in the matching host backup directory
or, for an interrupted retirement, from the final backup. Then run
`recover` again.

If a board run stops without a monitor prompt, check the serial log
before resetting the board. Allow any active write to finish. Inspect
the scratch directories and disk images for files left by the failed
run. The runner stops if it encounters an occupied test destination.

## Smoke test

The runner performs these checks in one console session. Use the
commands below to reproduce a failure. At a CP/M prompt, **Ctrl+]**
returns control to the monitor. Always wait for the prompt after a
write before leaving the guest.

Check for the banner, the card ID and guest version from the startup
script and the `z80ctrl:/>` prompt. At an existing prompt, run
`type /TESTS/WORK/MARK.TXT`. Stop if the card or programs don't match
the expected setup.

### Real-time clock

Check the RTC first so files get the correct timestamps. Read `date`
and compare it with local time on the computer. Read it again a few
seconds later. The difference should match the elapsed time to within
a second.

If the date is invalid, the clock has stopped or it's off by more
than two seconds, set it once with `date yy mm dd wd hh mm ss`. Use
decimal fields, Sunday as 1 and a 24-hour clock. Verify the time and
the elapsed seconds before writing anything to the card.

### Monitor and file management

Check `clkdiv`, `survey` and `attach` for a 10 MHz clock and the
[stock port assignments]. ACIA0 should connect to UART0 and ACIA1
should start detached.
Use `base 0`, `break halt on` and `break reset off` for the guest checks.

Check that `/TESTS/WORK` contains only `MARK.TXT` and `DATA.BIN` before
writing any files. In that directory, run `mkdir TMP`, then
`copy MARK.TXT TMP` and `ren TMP/MARK.TXT TMP/COPY.TXT`. Check the
new name with `dir TMP` and the contents with `type TMP/COPY.TXT`.
Run `del TMP/COPY.TXT` and `rmdir TMP`, then `copy DATA.BIN COPY.BIN`
and confirm `COPY.BIN` with `dir`. Keep `COPY.BIN` alongside the
original for the [serial comparison].

### Binary and Intel HEX files

Use the same binary file for both formats. Stay in `/TESTS/WORK`.

1. Run `loadbin 2000 DATA.BIN`. Compare `dump 2000 200f` and
   `dump 60f0 60ff` with the first and last 16 bytes of the original.
2. Run `savehex 2000 60ff RAM.HEX`, then `fill 2000 60ff 0`. Check
   that the first row now contains zeros.
3. Run `loadhex RAM.HEX`. Expect 16,640 bytes at 2000h through 60FFh.
   Repeat both dumps and save the result with `savebin 2000 60ff RAM.BIN`.
   Keep both files for the [serial comparison].

### Bank isolation and guest launch

Note the first row of `dump 2000 200f` at base zero. Select a different
64 KiB window with `base 20000`. Use `poke 2000 aa 55`
and check that `dump 2000 200f` starts at 22000h with `AA 55`. Run
`/EXAMPLES/GREET.PRG` in that window. Expect one greeting and the monitor
prompt. Restore `base 0` and check that the original row is unchanged.

### Breakpoints and watches

Load GREET with `loadbin 1000 /EXAMPLES/GREET.PRG 2`. Use
`disasm 1000 1005` to identify its first two instructions.

1. Set `break opfetch 1000` and `watch opfetch 1000 1005`. Start
   `debug 1000`. Expect the first instruction and a stop before output.
2. Set `break opfetch` and enter `step`. The watch should show the
   second instruction and the breakpoint should stop there.
3. Clear both with `break off` and `watch off`. Resume with `run`.
   Expect `Hello from my program!` once and the monitor prompt.

### Native and CP/M programs

Run these [guest tests] from `/TESTS`. The native suite temporarily
changes one byte of RTC NVRAM and verifies its restoration. Check each
result and the return to the monitor. Only the unwired UART1 loopback
should be skipped.

| Feature | Commands | Pass condition |
| --- | --- | --- |
| Native DMA, timer, FAT and block I/O | `mount 4 BLKTEST.IMG`, `z8ctest block 4`, `unmount 4` | The native suite passes, including the known block contents. |
| ACIA and UART routing | `attach 1 rw uart1`, `aciatest`, `attach 1 rw none` | ACIA0 transmits the test message and the UART1 baud test passes. |
| Direct CP/M launch | `cpmtest` | The monitor loads the [ZSDOS runtime] and the program prints `CP/M BDOS is ready.` |
| CP/M files on FAT | `mkdir /_BDOSTST`, `share B /_BDOSTST`, `bdostest`, `unshare B`, `rmdir /_BDOSTST` | All BDOS file checks pass and the empty directory is removed. |

### SIMH floppy disks

Check that the Altair controller boots the system disk and writes to
the selected drive. Start in `/TESTS`.

1. Check both filenames with `dir`. Run `mount B: SECOND.DSK`, then
   `boot CPMTEST.DSK`. Expect CP/M 2.2 and the `A>` prompt.
2. Check that `DIR B:CHECK.TXT` reports no file. Note the output of
   `TYPE A:EX.SUB` and run `PIP B:CHECK.TXT=A:EX.SUB`.
3. Return to the monitor, run `unmount B:` and `unmount A:`, then
   repeat the mount and boot commands.
4. `TYPE B:CHECK.TXT` should reproduce the original text.
   `DIR A:CHECK.TXT` should report `No file`.
5. Remove the copy with `ERA B:CHECK.TXT`. Return to the monitor and
   unmount both images.

### SIMH pseudo-device

The stock Rev 6 survey lists `simh` at FEh and `hdsk` at FDh. Select the
all-I/O J4 setting and use a CP/M system disk containing READ, WRITE,
HDIR, RSETSIMH and CPU. Builds with `FEAT_SIMH=0` skip this check.
The runner copies `/TESTS/CPMTEST.DSK` to `/SIMHTST/CPMTEST.DSK` and
creates disposable transfer inputs including `/SHELLO.TXT`. Leave both
scratch names free. Existing prepared cards need no new guest files.
Allow additional time for the clock, bank-switch and interrupt probes,
and an 8 MiB hard disk image when FDh is enabled.

The check verifies file transfers from the detached startup state,
explicit and mixed UART routes, binary and text transfers, record
padding, wildcard listing, mounted-image protection, reset, relocated
command tails, rewind and EOF. It repeats a transfer
after a warm boot and checks the exported file after remounting the
image. CPU queries select 2, 4 and 10 MHz and a fixed CPU loop checks
the relative execution times on hardware. A COM probe verifies the
stopwatch, nested timer stack, both RTC formats and reset behavior.
Native probes switch all fifteen private banks through port 78h from
common RAM and exercise software and
periodic interrupts in IM 1 and IM 2. When the survey lists `hdsk` at
FDh and `about features` lists `simh_hdsk_altair`, the runner creates
a disposable 8 MiB image, mounts it with the `simh` option and copies
a CP/M file to I: and back with byte-for-byte readback. Builds without
AltairZ80 hard disk support skip the CP/M copy and record the reason
in `report.json`. The runner restores the
monitor clock and detaches ACIA1 before proceeding to RomWBW.

The `simh` section of `report.json` includes client versions, 130-record
transfer times and throughput, CPU loop times and returned file hashes.
The runner compares files byte for byte over ZMODEM, or directly from
the FAT image during rehearsal. It removes the scratch files when
finished.

### RomWBW disk slices and CP/NET

Run `share C /TESTS/WORK`. Check that `share` lists it as writable.
Start `romwbw` for each row below. Find the disk unit for `Z8CDSK0:`
in the boot menu. Use that unit and the slice number to [boot the OS].

| Slice | Expected OS | CP/NET loader | File to return |
| --- | --- | --- | --- |
| 0 | CP/M 2.2 | `CPNETLDR` | `NET0.BIN` |
| 3 | Banked CP/M 3 | `NDOS3` | `NET3.BIN` |

On each slice, check the local disk with `DIR PIP.COM` and verify that
`DIR A:LOCAL.BIN` finds no file. Run the loader and [map the share] with
`NETWORK K:=C:[0]`. Verify the card ID and version with `TYPE K:MARK.TXT`.

#### Time a CP/M file copy

Time both directions between [local and mapped drives] on each slice.
Start each measurement when sending the command's final carriage return
and stop when the CP/M prompt returns. This includes closing the file.

1. Copy the 130 records to the local slice with
   `PIP A:LOCAL.BIN=K:DATA.BIN[O]`.
2. Copy them back with `PIP K:NET0.BIN=A:LOCAL.BIN[O]` on slice 0 or
   `PIP K:NET3.BIN=A:LOCAL.BIN[O]` on slice 3.
3. Record both times and the slice number. Remove the local copy with
   `ERA A:LOCAL.BIN` and repeat the pair on the same mount returning to
   `K:RPT0.BIN` or `K:RPT3.BIN`, then remove `A:LOCAL.BIN` again. On slice
   0, copy `PIP.COM` to `K:PIP.COM` for the standalone BDOS check below.

After both boots, run `unmount 0` and `unshare C`. Keep all timings with
the [serial comparison] results. Use the same board, card, clock and
input file when comparing builds.

### Standalone BDOS copies

In `/TESTS/WORK`, the runner saves small `SEQREAD.COM` and `ALTCOPY.COM`
helpers and times three standalone CP/M operations against `DATA.BIN`:

1. `seqread.com DATA.BIN` reads all 130 records sequentially and checks
   EOF and close status.
2. `pip.com PIPCOPY.BIN=DATA.BIN[O]` copies `DATA.BIN` and checks the
   closed file's size and `FAT_CMD_STAT` timestamp against the RTC and PC
   clock (skipped on host rehearsals).
3. `altcopy.com DATA.BIN ALTCOPY.BIN` performs a 1-for-1 alternating
   read/write copy and verifies close status.

All three outputs (`PIPCOPY.BIN`, `ALTCOPY.BIN`, `RPT0.BIN`, `RPT3.BIN`)
are verified byte for byte and removed during cleanup along with
`PIP.COM`, `SEQREAD.COM`, and `ALTCOPY.COM`.

### RomWBW RAM disk (`MD0:`)

To measure RomWBW I/O and bank switching free of SD card write stalls, the
runner also exercises a 464-record (~58 KiB) copy inside the guest `MD0:`
(`B:`) RAM disk on slices 0 and 3:

1. Boot the slice to `A>`, clear `B:` (`B:CLRDIR B:`, confirming `Y`), and
   copy `PIP.COM` from `A:` once onto `B:`.
2. On `B:`, combine `PIP.COM` copies into `SRC.BIN` (464 records), time
   `PIP COPY.BIN=SRC.BIN[O]` back onto `B:`, check `DIR COPY.BIN`, and
   remove the temporary files before halting and running `unmount 0`.

### Real-world CP/M tools (`--apps`)

Run `python3 -B firmware/test/run_board.py run --apps --repeat 3` (or
`rehearse --apps --cpm2 <cpm2.dsk>`) to benchmark standalone BDOS with
three toolchains copied at runtime from `guest/RomWBW/Source/Images/`
into a temporary `/TESTS/APPS` directory:

1. **Microsoft `M80.COM` + `L80.COM`:** assembles a macro-heavy Z80
   benchmark (`MBENCH.MAC`) with simultaneous `.REL` and `.PRN` output,
   links `MBENCH.COM`, and verifies `M80 OK`.
2. **SLR `Z80ASM.COM` + `SLRNK.COM`:** assembles `ZBENCH.Z80` with
   simultaneous `.REL` and `.LST` output, links `ZBENCH.COM`, and
   verifies `Z80ASM OK`.
3. **HI-TECH C v3.09 (`u0`):** runs all six passes (`CPP`, `P1`, `CGEN`,
   `OPTIM`, `ZAS`, `LINQ` against `LIBC.LIB`) on a K&R C CRC-32, prime
   sieve, and `stdio` round-trip benchmark (`CB.C`), then runs `CB.COM`
   and checks its CRC-32 output.

Staged tools are reused across `--repeat` iterations and deleted along
with `/TESTS/APPS` after the final run or on failure.

### Serial file transfers

Use ZMODEM in both directions on UART0. Change to `/TESTS/WORK`.
[Send a batch] from the computer with `sz -b -w 1024` at an empty
monitor prompt. Send copies of the original text and binary files
under the fresh names `WIRE.TXT` and `WIRE.BIN`. Check both names
with `dir`.

[Receive the results] in an empty directory on the computer. At the
monitor, run `sz WIRE.TXT WIRE.BIN COPY.BIN RAM.BIN RAM.HEX NET0.BIN NET3.BIN`.
Each batch should finish without errors or skips and return to the
prompt without an extra keystroke.

- Compare `WIRE.TXT` with `MARK.TXT` and all five binary files with
  `DATA.BIN` byte for byte.
- Verify the Intel HEX checksums, addresses and end-of-file record.
  The decoded bytes from 2000h through 60FFh must match `DATA.BIN`.

### Finish

After comparison, delete only the seven files sent by `sz` in this run.
Check that `/TESTS/WORK` again contains just `MARK.TXT` and `DATA.BIN`.
Return to the card root. Check that `mount` and `share` list no active
images or exports. Restore the original debugger settings and memory
base. Leave the card ready for the next run. Restore displaced originals
when retiring the test card, with the startup script last.

## Optional Tests

Run the checks for the subsystem you changed. Peripheral tests need
extra hardware. XMODEM and YMODEM use UART0 and a separate firmware build.

### Reduced feature builds

When changing a [feature switch], run the [host tests] first. Compare
stock with the affected configuration on the same board, card and clock.
Record the flags and the differences in linked flash and static SRAM.
The [smoke test] expects both standalone BDOS and CP/NET. If you disable
either one, run the applicable commands by hand.

| Build | What to check |
| --- | --- |
| `FEAT_CPNET_FAT=0` | Run [BDOSTEST] with B shared. Standalone programs should still read and write the shared directory. |
| `FEAT_BDOS_FAT=0`, `FEAT_CPNET_FAT=1` | Map K on [both RomWBW slices]. Time the [PIP copies] through close and compare both returned files with the original 16,640 bytes. |
| `FEAT_CPNET_FAT_CPM3=0` | Repeat the copies and check `RDATE`. Compare the CP/M 3 label and last-record replies with the [emulator results]. A rejected length update must leave the file and its attributes intact. |

Remove test files, unmount the images and clear the shares before
restoring stock firmware. Run the smoke test again to check the setup.

### RTC battery retention

With a battery fitted, record the monitor's `date`, the time on the PC
and the RomWBW `NVSW` settings. Power off for a known interval. Read
`date` again **before starting the runner**, which can reset the clock.
Check that the clock advanced by the elapsed time and the settings
survived the power cycle.

### UART1 loopback

For UART1 receive or flow control changes, use the [wired loopback test].

### XMODEM and YMODEM

For XMODEM or YMODEM changes, use a build with [those protocols enabled].
Use `rx TEST.BIN` and `sx TEST.BIN` for an XMODEM round trip with a
multiple of 1,024 bytes. For YMODEM, send two files to `rx` without a
filename. Compare names and contents on the card.

### Check one SPI transaction

For SPI changes, [reserve the SPI header] and check the idle select
before connecting an MCP3008. With the ADC on SPI1 at U2 address 1,
use the [SPI example] to send `01 80 00` at the slow clock in one
[DMA request]. Check for one active select spanning 24 clock cycles.
The channel 0 reading should be near 0 at ground and 1023 at the
reference voltage. See [MCP3008 Figure 6-1].

### Video

For TMS9918A changes, cold boot with the VDP fitted and `/FONT.BIN` on
the card. At `base 0`, use `tmsdump 208 20f`. The first eight bytes
should match the glyph for A at offset 0208h in the font file. The
stock bytes are `38 44 44 44 7C 44 44 00`.

For font loader changes, edit those eight bytes in a disposable 2,048-byte
copy. Cold boot again and verify the new bytes. A missing or short file
should produce a serial diagnostic and leave the monitor usable. Restore
the original font afterwards.

[CPU/RAM/RTC board]: ../hardware/cpu-ram-rtc.md
[runner]: ../../firmware/test/run_board.py
[smoke test]: #smoke-test
[optional tests]: #optional-tests
[CP/M copy times]: #time-a-cpm-file-copy
[host monitor]: host-integration.md#start-the-monitor
[prepare a dedicated SD card]: #prepare-the-card
[initialized from the distribution]: ../../guest/README.md#get-the-guest-binaries
[backup directory]: #backups-and-recovery
[test files]: #test-files
[RTC]: #real-time-clock
[Rev 6 distribution]: ../../README.md#latest-development-build
[block read image]: guest-tests.md#z8ctest--dma-and-board-services
[stock port assignments]: ../reference/guest-assembly.md#console-and-byte-io
[serial comparison]: #serial-file-transfers
[guest tests]: guest-tests.md
[ZSDOS runtime]: zsdos-runtime.md#from-the-monitor-to-0100h
[boot the OS]: ../guides/romwbw.md#start-the-rom-and-choose-a-disk-slice
[map the share]: ../guides/romwbw.md#start-cpnet-and-map-the-drive
[Send a batch]: ../guides/monitor.md#send-from-minicom-with-zmodem
[Receive the results]: ../guides/monitor.md#send-to-minicom-with-zmodem
[local and mapped drives]: romwbw-port.md#copy-between-local-and-mapped-drives
[feature switch]: ../guides/firmware-installation.md#select-firmware-features
[host tests]: firmware-build.md#run-the-host-tests
[BDOSTEST]: #native-and-cpm-programs
[both RomWBW slices]: #romwbw-disk-slices-and-cpnet
[PIP copies]: #time-a-cpm-file-copy
[emulator results]: plans/complete/firmware/firmware-feature-flags.md#verification-at-handoff
[wired loopback test]: guest-tests.md#aciatest--acia-and-uart
[those protocols enabled]: ../guides/firmware-installation.md#select-firmware-features
[reserve the SPI header]: ../hardware/io-expander.md#reserve-populated-spi-headers
[SPI example]: ../reference/guest-assembly.md#iox-spi
[DMA request]: ../reference/dma-and-byte-io.md#iox-spi-transfer-0x26
[MCP3008 Figure 6-1]:
https://ww1.microchip.com/downloads/aemDocuments/documents/MSLD/ProductDocuments/DataSheets/MCP3004-MCP3008-Data-Sheet-DS20001295.pdf#page=21
