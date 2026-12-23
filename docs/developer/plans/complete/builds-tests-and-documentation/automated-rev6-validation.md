# Automated Rev 6 validation

**Complete · 2026-12-16.** Ten [smoke tests] passed over UART0 on stock
Rev 6 hardware. They took 64–68 seconds each, including cleanup. The
[board target] repeats the checks with the card in the board and can update
changed guest programs over ZMODEM.

[Hardware Validation] has the current procedure. The [full plan] has more
detail on backups and recovery.

## Outcome

The checks met the two-minute target without firmware changes. We tested
`--upload` and recovery from interrupted updates on the host only. Two
physical `run --upload` runs at `6f6b567` followed on December 17. Each
wrote and verified 83,260 flash bytes, then passed the smoke test in 82.174
and 83.213 seconds.

**One unexplained timeout.** A board run printed all 11 passing Z8CTEST
results but no prompt within 15 seconds. The runner stopped and reported
incomplete cleanup. Reopening UART0 brought back the banner and marker.
After we checked the mounts and removed the two RAM output files, repeated
runs passed. The cause is unknown and the upload runs did not reproduce it.

## Original plan

Replace the manual checklist with a short, repeatable check of the latest
build on a Rev 6 z80ctrl with the 512 KiB CPU/RAM/RTC board. Each check had
to exercise a distinct feature on stock hardware. [Peripheral tests] and
[comparisons between firmware builds] stayed separate. There were two
acceptance criteria.

- Two consecutive runs finish unattended in under two minutes each, with
  the firmware installed and the card in the board.
- Interrupted card operations can be recovered without losing files.

The first design needed a card reader whenever a firmware change required
new guest programs. We added ZMODEM updates so the card could stay in the
board. A reader still handles setup, large disk replacements and firmware
that breaks ZMODEM.

## What one run verifies

The [serial driver] waits for each expected prompt before sending the next
command. The [smoke sequence] starts with the RTC so files get useful
timestamps.

Memory, CP/NET and ZMODEM checks share a 16,640-byte pattern. It contains
00h and 1Ah and varies across 130 CP/M records, so it catches truncation,
reordered records and text conversion.

| Subsystem | Evidence required for a pass |
| --- | --- |
| Monitor and FAT | Stock ports, clock divider and debugger settings. A file survives copy and rename. The temporary directory can be removed. |
| RAM and bank switching | Data survives binary and Intel HEX round trips. A write and a GREET launch at base 20000h leave the 16 bytes sampled at 02000h unchanged. |
| Debugger | The GREET breakpoint at 1000h and watched step to 1003h match the disassembly. Resuming prints one greeting. |
| Guest services | Z8CTEST, ACIATEST, CPMTEST and BDOSTEST pass. |
| SIMH | A file copied from drive A to drive B survives unmount and reboot. The new name is absent on A. |
| RomWBW and CP/NET | Both slices boot, map the FAT share to K: and copy binary data in each direction. |
| ZMODEM | Uploaded text and binary files, two RAM saves and both CP/NET copies return intact. |

Cleanup requires the monitor prompt and the expected marker. It removes
test files, checks for leftover mounts and shares and restores the debugger
and memory base.

## Card safety

- **Identity.** A marker on the card names the volume and guest version. A
  missing or mismatched marker stops the runner before it writes.
- **Setup order.** The original startup script moves aside first and the
  runner's goes in last. Retirement restores the original last.
- **Updates.** The [ZMODEM updater] compares source versions, so guest
  writes to a disk image don't trigger a replacement. It backs up the live
  files, uploads to temporary names and checks the hashes by readback before
  renaming anything. The new marker goes in last.
- **Recovery.** A journal records each rename before it happens. Recovery
  verifies both sides of an interrupted move and stops if a file has changed.
  The card reader path uses the same journal.
- **Retirement.** The runner takes a final snapshot and works backwards
  through the updates. A guest may have changed several versions of a disk,
  and this order identifies which copy is safe to remove.

## Host verification

All 33 tests in the [runner suite] and 49 CI tests passed. A separate check
interrupted every rename just before and just after the move. All 88 cases
restored the expected files.

| Operation | Interruption points |
| --- | ---: |
| Setup | 22 |
| Mounted update | 12 |
| Simulated serial update | 12 |
| Retirement after updates | 42 |

On a copy of the populated card we ran setup, wrote to the SIMH and RomWBW
disks and retired the installation. All 2,681 files and 70 directories
matched their original paths and hashes.

The [host rehearsal] passed twice on the same image. It covers the monitor,
guest suites, both disk systems and both CP/NET requesters. Clock
progression, ZMODEM and the timings below come from the board.

## Rev 6 results

The runs used checkout `21f1fc1` with the local [debugger fixes], RomWBW
`c58179c` and two copies of the AltairZ80 CP/M 2.2 system disk. The Z80 ran
at 10 MHz with UART0 at 115200 baud. The banner did not identify a commit,
so the reports record it separately from the host revision.

### Smoke tests and copy times

The ten runs had a median of 65.56 seconds and included two consecutive
pairs. One pair took 65.140 and 64.268 seconds. All ten cleaned up, and a
separate comparison matched all 60 saved downloads with the source data.

The RTC first read 07:48 when the computer read 13:17. After the runner set
it, it advanced from 13:17:26 to 13:17:29. Z8CTEST passed 11 checks and
BDOSTEST passed 13. ACIATEST passed two and skipped the unwired UART1
loopback.

Each [timed copy] moved 16,640 bytes. The interval runs from the command's
final carriage return to the next CP/M prompt, including file close. The
median and range cover all ten runs. The last two columns show one
consecutive pair.

| OS and slice | Direction | Median | Range | Run 1 | Run 2 |
| --- | --- | ---: | ---: | ---: | ---: |
| CP/M 2.2, slice 0 | K: to A: | 3.476 s | 3.4629–4.9289 s | 3.4767 s | 3.4756 s |
| CP/M 2.2, slice 0 | A: to K: | 2.763 s | 2.6861–3.1768 s | 2.7534 s | 2.7542 s |
| CP/M 3, slice 3 | K: to A: | 4.634 s | 4.6090–4.6579 s | 4.6283 s | 4.6403 s |
| CP/M 3, slice 3 | A: to K: | 2.270 s | 2.1646–2.3190 s | 2.2611 s | 2.2776 s |

### Card and transfer checks

- Setup verified all 2,681 files on the physical card before writing. One
  serial update replaced GREET and the marker, and another restored them.
  Repeating an update with unchanged inputs skipped the transfer.
- A wiped card failed the marker check before any writes. A one-time
  recovery copied the 49 MiB `HD0.IMG` with a reader and sent the other 14
  files (2,651,867 bytes) by ZMODEM. The upload and readback took about 8½
  minutes and all hashes matched. The normal updater needs an existing
  installation.
- One upload timed out while exchanging the filename because pySerial had
  left the descriptor in nonblocking mode. The runner now gives `sz` and
  `rz` blocking I/O and restores the flags afterwards.

[smoke tests]: ../../../hardware-validation.md#smoke-test
[board target]: ../../../hardware-validation.md#run-the-checks
[Hardware Validation]: ../../../hardware-validation.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/automated-rev6-validation.md
[Peripheral tests]: ../../../hardware-validation.md#optional-tests
[comparisons between firmware builds]: ../../../hardware-validation.md#reduced-feature-builds
[serial driver]: ../../../../../firmware/test/rev6/console.py
[smoke sequence]: ../../../../../firmware/test/rev6/checks.py
[ZMODEM updater]: ../../../../../firmware/test/rev6/update.py
[runner suite]: ../../../../../firmware/test/test_board.py
[host rehearsal]: ../../../hardware-validation.md#rehearse-without-hardware
[debugger fixes]: interactive-host-console-and-debugger.md#firmware-fixes
[timed copy]: ../../../hardware-validation.md#time-a-cpm-file-copy
