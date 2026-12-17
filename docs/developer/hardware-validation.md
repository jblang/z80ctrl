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

Allow about a minute at 10 MHz with the installed firmware. The runner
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
- Use `check_seconds` to compare individual checks and `copies` for the
  [CP/M copy times].

`uart.log` contains the console output. `events.log` records commands,
prompt times and transfer diagnostics. The received files stay in
`received/`.

### Rehearse without hardware

Use the extracted `sd_card/` directory and the `cpm2.dsk` system disk
from the [AltairZ80 archive]. The [host monitor] runs the checks on a
temporary FAT image. This requires no card reader or serial connection.

```sh
Z80CTRL_CARD=sd_card Z80CTRL_CPM2=PATH/TO/cpm2.dsk \
    pio run -e host -t board-rehearse
```

The rehearsal reads the results directly from the image. It skips
ZMODEM and clock progression. Copy times measure the emulator.

Keep `Z80CTRL_CPM2` local to the rehearsal command. The runner tests in
`pio run -e host -t check` use their own disk images to check card
handling, recovery and serial error paths.

## Prepare the card

Start with a dedicated FAT32 card [initialized from the distribution].
Keep the extracted `sd_card/` directory on the computer and unpack
`cpm2.dsk` from the [AltairZ80 archive]. Mount the card on the computer.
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
    --card sd_card --cpm2 PATH/TO/cpm2.dsk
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
| `/TESTS` disk images | The [block read image] `BLKTEST.IMG` and two writable copies of `cpm2.dsk` named `CPMTEST.DSK` and `SECOND.DSK`. |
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

Check `clkdiv`, `assign` and `attach` for a 10 MHz clock, the
[stock port assignments] and ACIA0 and ACIA1 connected to UART0 and
UART1 respectively.
Use `base 0`, `break halt on` and `break reset off` for the guest checks.

Check that `/TESTS/WORK` contains only `MARK.TXT` and `DATA.BIN` before
writing any files. In that directory, run `mkdir TMP`, then
`copy MARK.TXT TMP` and `ren TMP/MARK.TXT TMP/COPY.TXT`. Check the
new name with `dir TMP` and the contents with `type TMP/COPY.TXT`.
Run `del TMP/COPY.TXT` and `rmdir TMP`. The original should remain
and `TMP` should be gone.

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
| ACIA and UART routing | `aciatest` | ACIA0 transmits the test message and the UART1 baud test passes. |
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
   `ERA A:LOCAL.BIN` and return to the monitor.

After both boots, run `unmount 0` and `unshare C`. Keep all four timings
with the [serial comparison] results. Use the same board, card, clock
and input file when comparing builds.

### Serial file transfers

Use ZMODEM in both directions on UART0. Change to `/TESTS/WORK`.
[Send a batch] from the computer with `sz -b -w 1024` at an empty
monitor prompt. Send copies of the original text and binary files
under the fresh names `WIRE.TXT` and `WIRE.BIN`. Check both names
with `dir`.

[Receive the results] in an empty directory on the computer. At the
monitor, run `sz WIRE.TXT WIRE.BIN RAM.BIN RAM.HEX NET0.BIN NET3.BIN`.
Each batch should finish without errors or skips and return to the
prompt without an extra keystroke.

- Compare `WIRE.TXT` with `MARK.TXT` and all four binary files with
  `DATA.BIN` byte for byte.
- Verify the Intel HEX checksums, addresses and end-of-file record.
  The decoded bytes from 2000h through 60FFh must match `DATA.BIN`.

### Finish

After comparison, delete only the six files sent by `sz` in this run.
Check that `/TESTS/WORK` again contains just `MARK.TXT` and `DATA.BIN`.
Return to the card root. Check that `mount` and `share` list no active
images or exports. Restore the original debugger settings and memory
base. Leave the card ready for the next run. Restore displaced originals
when retiring the test card, with the startup script last.

## Optional Tests

The peripheral tests require additional hardware. Install the equipment
for the subsystem you changed and run only the corresponding test.
The XMODEM and YMODEM tests use UART0 and require a separate firmware build.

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
should match the glyph for A at offset 0208h in the font file.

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
[AltairZ80 archive]: ../guides/altairz80-disk-images.md#boot-an-altairz80-image
[stock port assignments]: ../reference/guest-assembly.md#console-and-byte-io
[serial comparison]: #serial-file-transfers
[guest tests]: guest-tests.md
[ZSDOS runtime]: zsdos-runtime.md#from-the-monitor-to-0100h
[boot the OS]: ../guides/romwbw.md#start-the-rom-and-choose-a-disk-slice
[map the share]: ../guides/romwbw.md#start-cpnet-and-map-the-drive
[Send a batch]: ../guides/monitor.md#send-from-minicom-with-zmodem
[Receive the results]: ../guides/monitor.md#send-to-minicom-with-zmodem
[local and mapped drives]: romwbw-port.md#copy-between-local-and-mapped-drives
[wired loopback test]: guest-tests.md#aciatest--acia-and-uart
[those protocols enabled]: ../guides/firmware-installation.md#select-firmware-features
[reserve the SPI header]: ../hardware/io-expander.md#reserve-populated-spi-headers
[SPI example]: ../reference/guest-assembly.md#iox-spi
[DMA request]: ../reference/dma-and-byte-io.md#iox-spi-transfer-0x26
[MCP3008 Figure 6-1]:
https://ww1.microchip.com/downloads/aemDocuments/documents/MSLD/ProductDocuments/DataSheets/MCP3004-MCP3008-Data-Sheet-DS20001295.pdf#page=21
