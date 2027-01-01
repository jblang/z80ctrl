# Guest service board tests

**Complete · 2026-12-17.** Both RomWBW slices passed the 130-record round
trip and warm boot checks through the shared BDOS service. [Hardware
Validation] replaces the manual checklist for routine board tests.

The [full plan] has the complete narrative of the December 11 run.

## Outcome

The [December 11 run](#hardware-run-on-2026-12-11) exposed a CP/M 3 drive
mapping failure in FATDRV. The replacement disk used the stock NETWORK
command instead. Both packaged requesters then returned all 16,640 bytes at
`f37047b`. A separate [first opcode fetch fix] resolved the occasional silent
hang on relaunch.

The [runner] added in `68d95cf` now boots both slices, times both PIP
directions and checks the returned files. The manual runs also covered warm
boots, read-only exports, short files, [CPNTEST] and [DSKTEST].

On December 16–17 we rechecked 396 downloads from 66 successful smoke runs
across several builds. All matched, including 132 files returned by PIP. The
other 34 reports covered 30 bus benchmarks and four failed attempts
involving a serial transfer, a missing prompt, a missing card marker and an
incomplete timing batch. See the [original ten runs] and the [FatFs checks]
for results by build.

### Remaining checks

- [Guest files and disk discovery] later verified an editor, CP/M 2.2
  CPNETSTS and renaming a read-only disk image.
- [Optional tests] cover battery retention, wired UART1 and video. The
  [I/O expander checks] are open.
- [Disk I/O optimization] took over the standalone read and copy timings. We
  dropped the comparison with the retired packet firmware (`65cdd93`, RomWBW
  `db674da`).
- The stock runs did not exercise [reduced builds].

## Original plan

Exercise the shared BDOS service on a board with standalone ZSDOS programs
and both RomWBW requesters. Copy 130 records across a 16 KiB extent boundary
in each direction, check warm boots and compare the files after close and
remount. Check file dates, guest handoff, floppy writes, the debugger and the
available peripherals. Use the same board, card and clock for timings.

The manual and automated fixtures differ, so compare each result with its own
source. For byte offset `i`, the manual `EXTENT.BIN` used
`(37 * i + i // 128) % 256`. The [fixture generator] uses
`(37 * i + i // 256) % 256` for `DATA.BIN`.

## Board and host checks on December 12–16

- **December 12, Rev 6.** 11 native, 13 BDOS and eight floppy checks passed,
  along with CPNTEST and two ACIA checks. The ACIA loopback was skipped. Both
  slices read a network file and the clock. The first of two scripted runs
  marked the SIMH reboot check as failed, although STAT ran from the copied
  file and printed the same result as in the second run, which passed every
  check. The cause was not recorded. These runs predate the selector changes in
  `828a0df` and say nothing about the current IOX interface.
- **Host at `828a0df`.** The staged card passed `integration-all`. The ROM,
  disk, runtime and both requesters matched their builds and the published
  [RomWBW commit]. This did not verify a fresh recursive checkout or an
  extracted release ZIP.
- **December 16, Rev 6.** The [GREET debugger check] passed with HALT
  enabled.

## Hardware run on 2026-12-11

The stock Rev 6 build at `f37047b` used 88,834 bytes of flash and 3,934 bytes
of static SRAM, verified by readback. The board ran at 10 MHz with RomWBW
`4ac3cc1`.

| Check | Observed result |
| --- | --- |
| RAM and native guest | The boundary readback was `55 AA AA AA AA AA 66`. All 15 native DMA checks passed. |
| Guest suites | BDOSTEST passed 13 checks, DSKTEST eight and ACIATEST nine. CPNTEST passed and CPMTEST launched. ACIATEST skipped the wired receive-flush check. |
| Standalone applications | MBASIC wrote a line as user 3 and native CAT displayed it as user 0, with record padding after the end-of-text byte. COPY verified the 130-record file. ZXD showed the preserved June 12, 2024 date and an archive member's October 8, 1989 date. |
| Runtime and paths | An invalid export left the previous one in place. An invalid runtime in the current directory was rejected, and removing it let CPMTEST use the root copy. |
| RomWBW 2.2 | FATDRV mapped K:, accepted a repeated mapping and rejected an occupied letter and an absent export. PIP took about 5.1 s from K: to A: and 2.7 s back. Access survived a warm boot. RDATE and WDATE agreed to one second. |
| Banked CP/M 3 | Slice 3 booted and RDATE worked. **FATDRV failed** with `Drive letter already assigned` for K: on two boots. |
| AltairZ80 image | The system disk booted and a copy of STAT ran after a remount. A truncated disk and missing or short bootstraps gave diagnostics. |
| Monitor | Intel HEX loaded at 0100h and read back as `11 22 33 44`. GREET ran. The first debugger attempt produced no breakpoint or watch messages. |

**CP/M 3 diagnosis.** The CP/M 3 BIOS table has a disk parameter header (DPH)
pointer for every drive letter. An unassigned RomWBW unit has FFh in the two
bytes just before its DPH, which hold the unit and slice. FATDRV treated any
nonzero pointer as an occupied drive, so it rejected free letters. The stock
`NETWORK K:=C:[0]` mapped the same drive correctly and survived a warm boot. It
copied the extent to A: in about 6.2 s and back in 2.1 s. See the [original
mapper], [BIOS drive table] and [RomWBW unit fields].

**Returned files.** After a reset, the original and three returned copies had
the same SHA-256 hash
(`411fba6808165b1e25d241118ae9cc55a4fe940a6057c0f120203e8023911fbf`).
BACK22.BIN and BACK3.BIN still matched after the card was read on the
computer. A 129-byte file came back as 256 bytes with its contents intact. A
33,792-byte XMODEM round trip matched byte for byte.

**Media.** PIP on CP/M 2.2 could read a read-only export. A write reported an
NDOS error and left no file. A manual mount in slot 7 survived RomWBW startup,
and the default image returned after it was unmounted.

**Restart problems.** One relaunch after CP/M 3 gave no boot prompt within 45
seconds and needed an AVR reset. Two launches of the replacement disk returned
to the monitor with a halt-key message and worked on retry. Relaunches for a
CPNETSTS check also timed out. The first HBIOS banner had missing characters
and a zero date. With HALT detection off, a debugger retry gave no prompt
within 45 seconds.

**Clock.** The RTC advanced and passed the guest set, monitor readback and
restore checks.

**Not covered.** This board has no TMS9918A or UART1 loopback cable, and the
run did not test RTC battery retention.

**Replacement disk.** The rebuilt combo disk put CPNETLDR and NETWORK on
slice 0 and NDOS3 and NETWORK on slice 3, with FATDRV removed. The installed
files matched their builds and archives. On both slices NETWORK mapped K:, a
file read worked before and after a warm boot and the 130-record fixture
returned intact.

**Installed files.** RomWBW `v3.7.0-dev.24, 2026-12-11` and the new combo
disk became the defaults. The new firmware could not use the previous dev.23
ROM, which reported Z8CRTC and Z8CDSK as `NOT PRESENT`. The originals and test
disks went to `/BACKUP/WBW001/` on the card with matching hashes. After
reinsertion both slices booted, loaded their requester and read a file from
the read-only export.

### Lessons

- A nonzero DPH pointer does not mean a CP/M 3 drive is in use. Use the stock
  NETWORK command, which handles this correctly.
- Update the firmware and ROM together. The dev.23 ROM could not find
  the new firmware's devices.
- When a launch fails, capture UART1 as well as UART0. These runs recorded only
  UART0, and the [boot investigation][unexpected exits] later found that a byte
  on UART1 could trigger the halt key.

### Logs

| Log | Contents |
| --- | --- |
| [board.log] | December 11 UART transcript, including the FATDRV failure, first HBIOS banner and unresponsive launches |
| [upload.log] | December 11 build and programmer output |
| [transfers.log] | Hashes of the returned files and the RTC set and restore |
| [verified.sha256] | Card contents before testing |
| [hardware.log] | Replacement disk on both slices, a halt during the banner and three launches with no output |
| [default-boot.log] | Final card layout, including the halt-key exit and the retry |
| [session.log] | December 12 guest suites |
| [verify.log] | Both scripted runs on December 12 |

In `board.log` and `hardware.log`, `GSVTEST.ROM` is the dev.24 ROM,
`GSVTEST.IMG` the first test disk, `HD1.IMG` the replacement disk, `HD0.IMG`
the old default disk and `HD7.IMG` the read-only image. In `default-boot.log`,
`HD0.IMG` is the replacement disk after installation.

For reading in Git, the copies drop carriage returns and trailing spaces and
show other control and non-ASCII bytes as `\xNN`. [originals.sha256] has the
hashes and paths of the raw files, which remain untracked under `guest/build/`
on the original machine.

[Hardware Validation]: ../../../hardware-validation.md#run-the-checks
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/guest-service-board-tests.md
[first opcode fetch fix]: ../firmware/romwbw-boot-hang.md#first-opcode-fetch
[unexpected exits]: ../firmware/romwbw-boot-hang.md#unexpected-halt-key-exits
[runner]: automated-rev6-validation.md#what-one-run-verifies
[CPNTEST]: ../../../guest-tests.md#cpntest--exported-drive-dma
[DSKTEST]: ../../../guest-tests.md#dsktest--altair-88-disk
[original ten runs]: automated-rev6-validation.md#smoke-tests-and-copy-times
[FatFs checks]: ../guest-software-and-storage/fatfs-upgrade.md#board-verification
[Guest files and disk discovery]: ../guest-software-and-storage/guest-files-and-disk-discovery.md
[Optional tests]: ../../../hardware-validation.md#optional-tests
[I/O expander checks]: ../../builds-tests-and-documentation/alternate-hardware-checks.md#io-expander-and-peripherals
[Disk I/O optimization]: ../firmware/disk-io-optimization.md#pip-automation-still-needed
[reduced builds]: ../../../hardware-validation.md#reduced-feature-builds
[fixture generator]: ../../../../../firmware/test/rev6/media.py
[RomWBW commit]: https://github.com/jblang/RomWBW/commit/c58179c357aa2ac28471c0d1de763cabd63b2d17
[GREET debugger check]: interactive-host-console-and-debugger.md#rev-6-serial-tests
[original mapper]: https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPNET/z80ctrl/fatdrv.asm
[BIOS drive table]: https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/drvtbl.z80
[RomWBW unit fields]: https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/diskio.z80
[board.log]: guest-service-board-tests/board.log
[upload.log]: guest-service-board-tests/upload.log
[transfers.log]: guest-service-board-tests/transfers.log
[verified.sha256]: guest-service-board-tests/verified.sha256
[hardware.log]: guest-service-board-tests/hardware.log
[default-boot.log]: guest-service-board-tests/default-boot.log
[session.log]: guest-service-board-tests/session.log
[verify.log]: guest-service-board-tests/verify.log
[originals.sha256]: guest-service-board-tests/originals.sha256
