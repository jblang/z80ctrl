# Guest service board tests

**Complete · 2026-12-17.** Both RomWBW slices passed the 130-record
round trip and warm boot checks. [Hardware Validation](../../../hardware-validation.md#run-the-checks)
replaces the manual checklist for routine board tests.

## Original plan

Exercise the shared BDOS service on a physical board with standalone
ZSDOS programs and both RomWBW requesters. Copy 130 records across a
16 KiB extent boundary in each direction, check warm boots and compare
the files after close and remount. Check file dates, guest handoff,
floppy writes, the debugger and the available peripherals. Use the
same board, card and clock for performance comparisons.

## Outcome

The [December 11 run](#hardware-run-on-2026-12-11) exposed a CP/M 3
drive mapping failure. The replacement disk used NETWORK in place of
FATDRV. Both packaged requesters then returned all 16,640 bytes through
the shared BDOS service at `f37047b`. A separate [first opcode fetch
fix](../firmware/romwbw-boot-hang.md#first-opcode-fetch) resolved the
occasional silent hang on relaunch.

The [runner](automated-rev6-validation.md#what-one-run-verifies) added
in `68d95cf` boots both slices, times both PIP directions on each and
checks the returned files. The manual runs also covered warm boots,
read-only exports, short files, [CPNTEST](../../../guest-tests.md#cpntest--exported-drive-dma)
and [DSKTEST](../../../guest-tests.md#dsktest--altair-88-disk).

We rechecked 396 saved downloads from 66 successful UART0 smoke runs
across several builds on December 16–17. All matched, including the 132
files returned by PIP. Each report recorded four copy times and successful
cleanup. The other 34 local reports covered 30 bus benchmark runs and
four failed attempts involving a serial transfer, a missing prompt, a
missing card marker and an incomplete timing batch. See the
[original ten runs](automated-rev6-validation.md#smoke-tests-and-copy-times)
and the [later FatFs checks](../guest-software-and-storage/fatfs-upgrade.md#board-verification)
for results by build.

Both fixtures contain 130 records. For byte offset `i` starting at zero,
the manual `EXTENT.BIN` used `(37 * i + i // 128) % 256`. The
[runner](../../../../../firmware/test/rev6/media.py) uses
`(37 * i + i // 256) % 256` for `DATA.BIN`. Compare each result with
its own source. The hashes differ.

### Remaining checks

- [Guest files and disk discovery](../guest-software-and-storage/guest-files-and-disk-discovery.md)
  verified editor persistence, CP/M 2.2 CPNETSTS and read-only slot renaming
  using DTR resets and ZMODEM readback.
  [Optional tests](../../../hardware-validation.md#optional-tests) cover
  battery retention, wired UART1 and video. [Loose ends](../../loose-ends/iox-hardware-validation.md)
  also covers the expander.
- [Disk I/O optimization](../../firmware-optimization/disk-io-optimization.md#pip-automation-still-needed)
  covers repeated standalone reads and copies through close. We dropped
  the comparison with the retired packet firmware (`65cdd93`, RomWBW
  `db674da`). Current changes use a matched stock build as the baseline.
- Use [targeted board checks](../../../hardware-validation.md#reduced-feature-builds)
  when changing feature switches. The stock runs did not exercise the
  reduced builds. [Release verification](../../../ci-and-releases.md#verify-a-guest-release)
  covers the fresh checkout and extracted ZIP.

## Board and host checks on December 12–16

The December 12 Rev 6 logs record 11 native, 13 BDOS and eight floppy
passes, CPNTEST success, two ACIA passes and a loopback skip. Both slices
read a network file and the clock. These local logs
(`guest/build/rev6-hardware-nhNiGY/session.log` and `final-run.log`)
predate the selector changes in `828a0df`. They do not establish the
behavior of the current IOX hardware interface.

At `828a0df`, the staged card passed `integration-all` on the host.
The [published RomWBW commit](https://github.com/jblang/RomWBW/commit/c58179c357aa2ac28471c0d1de763cabd63b2d17)
matched the pin and the card manifest. The ROM, disk, runtime, ZSDOS
source and license matched the local build inputs or outputs. Both
installed requesters matched their builds and user 4 archives. This run
did not verify a fresh recursive checkout or an extracted release ZIP.

On December 16 the [GREET debugger check](interactive-host-console-and-debugger.md#rev-6-serial-tests)
passed on Rev 6 with HALT enabled. The silent breakpoint at 1000h,
watched step to 1003h and single greeting on resume all matched the
[walkthrough](../../../../guides/monitor.md#debugging).

## Hardware run on 2026-12-11

The stock Rev 6 build at `f37047b` used 88,834 bytes of flash and 3,934
bytes of static SRAM. AVRDUDE verified the flash by readback. The board ran
at 10 MHz (`clkdiv=2`) with RomWBW `4ac3cc1`. The populated SD card used
`/GSVTEST` for the suites and a manual slot 0 mount of
`/ROMWBW/GSVTEST.IMG` with `/ROMWBW/GSVTEST.ROM`. Slot 7 contained the
read-only test image. The original ROM and disk were preserved.

| Check | Observed result |
| --- | --- |
| RAM and native guest | The boundary readback was `55 AA AA AA AA AA 66`. All 15 native DMA checks passed. |
| Guest suites | CPMTEST launched. BDOSTEST passed 13 checks, CPNTEST printed `CPNTEST PASS` and DSKTEST passed eight checks. ACIATEST passed nine checks and skipped the wired receive-flush check in its default mode. |
| Standalone applications | MBASIC wrote the requested line as user 3. Native CAT displayed it as user 0 and also displayed record padding after the CP/M end-of-text byte. COPY verified the 130-record file. ZXD showed the preserved June 12, 2024 date and the extracted archive member's October 8, 1989 date. |
| Runtime and paths | A file path was rejected as an export and the previous export survived. An invalid directory-local runtime was rejected. Moving it aside let CPMTEST launch with the root runtime. GREET then ran. |
| RomWBW 2.2 | FATDRV mapped K:, accepted the repeated mapping and rejected both an occupied letter and an absent export. The 130-record PIP copy took about 5.1 seconds from K: to A: and 2.7 seconds back to K:. Warm boot retained access. RDATE and WDATE agreed to one second. |
| Banked CP/M 3 | Slice 3 booted and RDATE worked. On two boots, including after an AVR reset, the packaged FATDRV reported `Drive letter already assigned` for K:. DIR and TYPE reported `Invalid Drive`. The original packaged mapper failed this check. |
| AltairZ80 image | The disposable system disk booted. A copy of STAT ran after unmount and reboot. The truncated disk returned to the monitor. Missing and 255-byte bootstraps produced diagnostics. The restored bootstrap booted CP/M. |
| Monitor and peripherals | Intel HEX loaded at 0100h and read back as `11 22 33 44`. GREET disassembled and ran. The first debugger attempt produced no breakpoint/watch messages. This board has no TMS9918A fitted. |

**CP/M 3 diagnosis.** After FATDRV loaded NDOS3, the stock
`NETWORK K:=C:[0]` utility mapped the same letter to the same export.
CPNETSTS showed one remote assignment. TYPE read the file and the mapping
survived Ctrl+C. The CP/M 3 BIOS table has a DPH pointer for every drive
letter. An unassigned RomWBW unit has value FFh in the two bytes immediately
before its DPH (unit, slice). The removed FATDRV treated a nonzero DPH pointer
as an occupied drive. This explains the false rejection. The stock NETWORK
path took about 6.2 seconds to copy the extent to A: and 2.1 seconds to
copy it back to K:. [Original mapper](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPNET/z80ctrl/fatdrv.asm) ·
[BIOS drive table](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/drvtbl.z80) ·
[RomWBW unit fields](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPM3/diskio.z80)

**Media and restart checks.** A manual writable mount in slot 7 survived
RomWBW startup. After unmounting it and starting RomWBW again, the
read-only HD7 image returned. PIP on CP/M 2.2 could read the read-only
export. Its attempted write reported an NDOS error and left no destination.
Restoring write access let PIP create a fresh file. One direct RomWBW
relaunch after leaving banked CP/M 3 produced no boot prompt within
45 seconds. Ctrl+Y returned to the monitor and an AVR reset allowed a
fresh boot. The first HBIOS banner also had missing characters and a zero
calendar date. Later boots printed a complete banner and the correct date.

**Serial verification.** After an AVR reset, host readback gave identical
SHA-256 hashes for the 16,640-byte original, BACK22.BIN, BACK3.BIN and
DATED.BIN (`411fba6808165b1e25d241118ae9cc55a4fe940a6057c0f120203e8023911fbf`).
The restored 337,568-byte floppy and 256-byte AltairZ80 bootstrap matched their
host originals. TAIL.BIN was 256 bytes and its first 129 bytes matched
SHORT.BIN. A separate 33,792-byte XMODEM upload using 128-byte packets
and subsequent download matched byte for byte. TD advanced the RTC by two
minutes, the monitor read the new time, and the original board time was
restored and verified.

**Hardware scope.** The powered RTC advanced and passed the guest set,
monitor readback and restore checks. Battery retention is outside this
run. Video and wired UART1 loopback are skipped because this board has no
TMS9918A and no loopback cable is available. After the card was removed,
remounted on the computer and returned to the board, BACK22.BIN and BACK3.BIN
still matched the original. With HALT detection disabled, the debugger
retry produced no prompt within 45 seconds and required an AVR reset.
The offline HD7-to-HD5 rename and CP/M 2.2 CPNETSTS table display have
also yet to be exercised.

**Replacement disk.** The rebuilt combo image contains CPNETLDR and NETWORK
in user 0 on slice 0, and the z80ctrl NDOS3 and NETWORK in user 0 on slice 3.
The packaged COM and SPR files were extracted from both slices and compared
byte for byte with their build inputs and corresponding user-4 archive
members. FATDRV is absent from both slices and archives. The card copy at
`/ROMWBW/HD1.IMG` passed SHA-256 readback. RomWBW discovered it as unit 2
(`Z8CDSK1:`). Fresh boots of `2.0` and `2.3` loaded CPNETLDR and NDOS3,
respectively. On both slices, `NETWORK K:=C:[0]` mapped the export,
`TYPE K:HELLO.TXT` read it before and after a Ctrl+C warm boot, and PIP
copied the 130-record fixture from K: to A: and back. Serial readback of
NET0.BIN and NET3.BIN matched the host original byte for byte. One launch
returned to the monitor with `breaking due to halt key` before the boot
prompt. A reset and retry succeeded. Later relaunches for a separate CP/M 2.2
CPNETSTS inspection timed out before the boot menu. The replacement-disk transcript is in
`guest/build/network-check/hardware.log`.

During the replacement-disk test, `romwbw /ROMWBW/GSVTEST.ROM` launched
`v3.7.0-dev.24, 2026-12-11`. At that point bare `romwbw` still loaded
the previous `v3.7.0-dev.23, 2026-12-06` ROM. It reported both Z8CRTC
and Z8CDSK as `NOT PRESENT` with the new firmware.

**Card layout after testing.** The dev.24 ROM and pristine combo disk are
installed as `/ROMWBW/ROMWBW.ROM` and `/ROMWBW/HD0.IMG`. The old default
pair and test disks HD1 and HD7 are in `/BACKUP/WBW001/`. All four backups
matched their pre-installation SHA-256 hashes, and both installed files
matched the build. After reinsertion, bare `romwbw` loaded dev.24 and listed
`Z8CDSK0:` as disk unit 1, the only SD-backed disk. CP/M 2.2 booted from
`1.0` and banked CP/M 3 from `1.3`. Both loaded their packaged requester,
mapped K: with `NETWORK K:=C:[0]` and read `HELLO.TXT` from the read-only
export. The first launch returned to the monitor with a halt-key message
during the banner. A reset and retry reached the boot menu. See the local
transcript in `guest/build/network-check/default-boot.log`.

The local run directory is `guest/build/board-prep-f37047b/`. It contains
the raw UART transcript in `board.log`, the programmer output in
`upload.log`, the serial comparison and RTC results in `transfers.log`, and the pre-test
card manifest in `verified.sha256`.
