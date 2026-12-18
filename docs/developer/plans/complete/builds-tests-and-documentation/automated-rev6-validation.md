# Automated Rev 6 validation

**Complete · 2026-12-16.** Ten [smoke tests] passed over UART0 on
stock Rev 6 hardware. They took 64–68 seconds each, including cleanup.
The [board target] can repeat the checks with the card in the board.
The runner also updates changed guest programs over ZMODEM.

## Goal and scope

The goal was a short, repeatable check of the latest build on a Rev 6
z80ctrl with the 512 KiB CPU/RAM/RTC board. Each check had to exercise
a distinct feature. Timing a CP/M file copy needs only the stock
hardware, so it belongs in every run. [Peripheral tests] and
[comparisons between firmware builds] need separate setups.

The checklist became a Linux [runner] with two acceptance criteria.
Two consecutive runs had to finish unattended in under two minutes
each, and interrupted card operations had to be recoverable without
losing existing files. We timed the smoke test with the firmware
already installed and the card in the board.

The initial design used a reader whenever a firmware change required
matching guest programs. The scope expanded to include ZMODEM updates
so the card can stay in the board for those changes too. A reader
still handles initial setup, large disk replacements and recovery if
the firmware under test breaks ZMODEM.

## What one run verifies

The [serial driver] checks the card and guest version at the monitor
prompt. The [smoke sequence] starts with the RTC so files get useful
timestamps. The runner compares the RTC with local time and checks
that it advances over three seconds. If the clock is invalid, stopped
or off by more than two seconds, the runner sets it once and repeats
both checks.

The runner uses the same 16,640 bytes for memory, CP/NET and ZMODEM.
The pattern includes 00h and 1Ah and varies across 130 CP/M records.
Comparing the results with the host copy catches truncation, record
ordering errors and unintended text conversion.

| Subsystem | Evidence required for a pass |
| --- | --- |
| Monitor and FAT | Stock port assignments, clock divider and debugger settings. A file survives copy and rename with its contents intact. The temporary directory can be removed. |
| RAM and bank switching | Load binary data, dump both ends, save Intel HEX, clear RAM, reload and save binary. A write and a GREET launch at base 20000h leave the 16 bytes sampled at 02000h unchanged. |
| Debugger | The GREET breakpoint at 1000h and watched step to 1003h match the disassembly. Resuming prints one greeting. |
| Guest services | Z8CTEST reads the block image and exercises DMA. ACIATEST checks serial services. CPMTEST and BDOSTEST use the standalone ZSDOS runtime. |
| SIMH | PIP copies a file from drive A to drive B. After unmount and reboot, the copy on B matches the source and the new name is absent on A. |
| RomWBW and CP/NET | Both slices boot, map the FAT share to K: and read the marker. PIP copies binary data to the local A: drive and back to K: on each slice. |
| ZMODEM | Upload text and binary files, then retrieve both, the two RAM saves and both CP/NET copies. Check all six files, decoding the HEX addresses, data, checksums and EOF independently. |

The runner waits for the expected monitor, boot menu or CP/M prompt
before sending the next command. It saves the UART transcript, command
times, transfer diagnostics, received files and a JSON report. Cleanup
requires a confirmed monitor prompt and the expected marker. It removes
test outputs, checks for leftover mounts and shares, restores debugger
settings and base zero, and returns to the root prompt.

## Card preparation and updates

### Installation and identity

[Setup] assumes a dedicated FAT32 card initialized from the distribution.
The [card manager] selects a host profile by the removable volume's ID.
It keeps private copies of the inputs and derives a version from their
hashes. The startup script displays `/TESTS/WORK/MARK.TXT`, which
identifies the volume and version. A missing or mismatched marker
stops a run or update before it writes to the card.

Mounted setup takes a full host backup and verifies the paths and
SHA-256 hashes before moving conflicting entries aside. The backup
manifest also records file attributes. The runner moves the original
startup script aside first, installs writable copies of the guest
disks and puts its own startup script in place last.

### Updating an installed card

An update is necessary only when a firmware change requires matching
guest files. The [ZMODEM updater] checks the marker and RTC, then
compares the supplied files with the installed source versions in the
profile. Guest writes to a disk image do not trigger its replacement.
If the sources match, the runner skips both the transfer and backup.

For a changed file, the runner downloads the current contents to the
host, including any guest writes. It uploads replacements into numbered
slots, downloads them again and checks their hashes before changing
any live names. It moves the originals to the card backup and installs
the new marker last. The [reader fallback] uses the same journal and
can undo an interrupted serial update before installing the files.

### Backup and recovery

The card and profile use `BACKUPS/YYYYMMDD.NNN`. The sequence starts
at `001` and advances past numbers already used on either side.
Backups preserve the relative paths of the originals.

The journal records each rename before attempting it. [Recovery] checks
both sides of interrupted moves and verifies the originals and the
files it would remove. A changed replacement stops recovery even if
it has already moved back to a staging slot. If a transfer failed
before the first rename, the runner saves incomplete copies in a
separate verified host backup before clearing the staging area.

Retirement takes a final host snapshot, then reverses the updates and
setup. A guest may have written to several versions of the same disk.
Working backwards from the snapshot identifies the version safe to
remove at each step. Verification covers the paths the runner displaced,
so unrelated additions and edits stay on the card. The original
startup script returns last.

## Host verification

The Linux [runner suite] passed all 33 tests, including failures during
backup, transfer, recovery and retirement. Tests also covered multiple
volume IDs, dated backup allocation, an occupied destination, simulated
firmware upload and loss of the monitor prompt. The [CI classifier]
schedules host checks for changes to the runner, its modules or its
tests. All 49 CI tests passed.

A separate fault-injection check interrupted each rename immediately
before and after the move. All 88 cases restored the expected files.

| Operation | Interruption points |
| --- | ---: |
| Setup | 22 |
| Mounted update | 12 |
| Simulated serial update | 12 |
| Retirement after updates | 42 |

On a disposable FAT32 image we checked both the installed files and
the displaced originals. On a copy of the populated card we ran
setup, wrote to the SIMH and RomWBW disks and retired the installation.
All 2,681 files and 70 directories matched the original paths and
file hashes.

The [host rehearsal] passed twice on the same temporary FAT image and
through the PlatformIO target. It exercised the monitor, guest suites,
both disk systems, both CP/NET requesters and cleanup. It reads the
outputs from the image. Clock progression, ZMODEM and the timings below
were verified on the physical board.

## Rev 6 results

The runs used checkout `21f1fc1` with the local [debugger fixes],
RomWBW `c58179c` and two copies of the AltairZ80 CP/M 2.2 system disk.
The Z80 ran at 10 MHz with UART0 at 115200 baud. The runner used the
installed firmware. The reports record the host revision and the
board's banner separately because the banner did not identify a commit.

### Smoke tests and copy times

The ten successful runs had a median duration of 65.56 seconds. They
included two pairs of consecutive runs. One pair took 65.140 and
64.268 seconds. All ten runs passed cleanup, and all 60 saved downloads
passed a separate comparison with the source data.

The RTC initially read 07:48 when the computer read 13:17. After
correction it advanced from 13:17:26 to 13:17:29. Z8CTEST passed 11
checks and BDOSTEST passed 13. ACIATEST passed two and skipped the
unwired UART1 loopback. CPMTEST confirmed that BDOS was ready.
The memory, debugger, SIMH persistence and RomWBW checks all passed.

Each [timed copy] moved 16,640 bytes. The interval started at the
command's final carriage return and ended at the next CP/M prompt,
including file close. The range and median cover all ten successful
runs. The paired columns show repeatability on the same installation.

| OS and slice | Direction | Median | Range | Pair, run 1 | Pair, run 2 |
| --- | --- | ---: | ---: | ---: | ---: |
| CP/M 2.2, slice 0 | K: to A: | 3.476 s | 3.4629–4.9289 s | 3.4767 s | 3.4756 s |
| CP/M 2.2, slice 0 | A: to K: | 2.763 s | 2.6861–3.1768 s | 2.7534 s | 2.7542 s |
| CP/M 3, slice 3 | K: to A: | 4.634 s | 4.6090–4.6579 s | 4.6283 s | 4.6403 s |
| CP/M 3, slice 3 | A: to K: | 2.270 s | 2.1646–2.3190 s | 2.2611 s | 2.2776 s |

### Card and transfer checks

- Setup verified all 2,681 existing files on the physical card before
  writing. A serial update replaced GREET and the marker, and another
  restored the originals. Both readbacks matched. Repeating an update
  with unchanged inputs skipped the transfer.
- A wiped card failed the marker check before any writes. For a
  one-time recovery, a reader copied only the 49 MiB `HD0.IMG` and
  verified its SHA-256 hash. ZMODEM transferred the other 14 files
  (2,651,867 bytes) and read them back in about 8½ minutes. All hashes
  matched. This exercise used a separate procedure. The normal updater
  requires an existing installation.
- One upload timed out during the pathname exchange. pySerial had
  opened the descriptor in nonblocking mode. Giving `sz` and `rz`
  blocking I/O for the transfer and restoring the flags afterwards
  resolved the failure.

## Outcome and limitations

The stock checks met the two-minute target without firmware changes.
Setup and the first serial run were performed separately on the physical
card. The runner's optional `--upload` handoff and interruption recovery
were tested on the host.

One board run printed all 11 passing Z8CTEST results but failed to return
a prompt within 15 seconds. The runner stopped sending commands and
reported incomplete cleanup. Reopening UART0 produced the expected
banner and marker. After checking the mounts and removing the two RAM
outputs, repeated runs passed. The cause remains unknown. Two
2026-12-17 `run --upload` runs at checkout `6f6b567` later verified the
physical upload and UART0 reopen path (`83,260` flash bytes written and
verified; full smoke tests and cleanup passed in 82.174 s and 83.213 s)
without reproducing the timeout.

[smoke tests]: ../../../hardware-validation.md#smoke-test
[board target]: ../../../hardware-validation.md#run-the-checks
[Peripheral tests]: ../../../hardware-validation.md#optional-tests
[comparisons between firmware builds]: ../../../hardware-validation.md#reduced-feature-builds
[runner]: ../../../../../firmware/test/run_board.py
[serial driver]: ../../../../../firmware/test/rev6/console.py
[smoke sequence]: ../../../../../firmware/test/rev6/checks.py
[Setup]: ../../../hardware-validation.md#prepare-the-card
[card manager]: ../../../../../firmware/test/rev6/media.py
[ZMODEM updater]: ../../../../../firmware/test/rev6/update.py
[reader fallback]: ../../../hardware-validation.md#update-with-a-card-reader
[Recovery]: ../../../hardware-validation.md#backups-and-recovery
[runner suite]: ../../../../../firmware/test/test_board.py
[CI classifier]: ../../../../../.github/ci/changes.py
[host rehearsal]: ../../../hardware-validation.md#rehearse-without-hardware
[debugger fixes]: interactive-host-console-and-debugger.md#firmware-fixes
[timed copy]: ../../../hardware-validation.md#time-a-cpm-file-copy
