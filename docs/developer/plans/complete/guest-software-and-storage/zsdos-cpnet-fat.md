# CP/M FAT directory enhancements

**Complete · 2026-12-12.** Commit `c856134` replaced the standalone BDOS stub
with ZSDOS 1.1 and improved file handling for `.COM` programs and RomWBW's
CP/NET clients. The board checks were finished later. A build from a fresh
checkout wasn't recorded, and the speed comparison with the packet firmware was
dropped.

To use it, see [CP/M programs from the SD card]. The [full plan] has the
complete behavior lists.

## Outcome

Standalone programs can find utilities on a search path. ZXD shows FAT
modification times, and COPY and LBREXT preserve them. Two files stay open at
once, so a copy can alternate 128-byte reads and writes without reopening
either.

Firmware grew by 6,980 flash and 615 static SRAM bytes over `b178968`. The
ZSDOS runtime takes 3,645 bytes and leaves room for a 61,437-byte `.COM`.

### Decisions

| Decision | Why |
| --- | --- |
| Handle the console, drive and user state and record arithmetic on the Z80, and FAT on the AVR | The record gives no separate reason. ZSDOS kept its entry points, flags, clock vectors and file-stamp hooks. |
| Convert timestamps on the Z80 | Doing it on the AVR passed the same 186 calendar cases but cost 242 more flash bytes. The runtime was the same size either way. |
| Support only modification times | ZXD, COPY and LBREXT need nothing else. FILEDATE and DATSWEEP need a DateStamper database, which belongs on a disk image. |
| Keep A: on the launch directory, even for a program found on the path | The record gives no reason. An open without a drive letter tries the selected drive first and then the path. |
| Open files found through the path read-only, even from a copied FCB | The record states the rule but not the reason. An explicit drive bypasses the path. |
| Show the same directory to every user number | An all-user search then lists it once. |
| List only files whose names survive conversion to 8.3 | The record gives no reason. Exact opens can still reach files beyond the listing limit. |
| Report a fixed 8 MiB drive | It avoids scanning the directory and free space. FAT decides whether a write fits. |
| Manage exports only from the monitor | It removed the guest commands and saved 594 flash bytes. |
| Look up mounted image names on demand | It saves a filename buffer in every slot. |
| Accept one CP/NET client and acknowledge its locks | A single client needs no lock table. |

### Rules to keep

- **Interleaved calls must not share state.** A program can make a native
  request between two sequential BDOS reads. ZSDOS kept its drive, user, FCB
  and buffer address outside the common mailbox so that they survived.
- **Two paths can name one file.** Size, close, rename and conflict checks must
  resolve both to the same open file.
- **Check a wildcard rename before starting.** Look for existing destinations
  and for sources that would get the same name.
- **Update the firmware, runtime, ROM and clients together.** They share one
  protocol.

### Checks left at handoff

| Check | Later result |
| --- | --- |
| Reject a stale runtime, run a program and return | [Passed on December 11][board run]. An invalid runtime was rejected. |
| Save and rename in an editor | [Passed on December 17][editor check], after a reset instead of a remount on a computer |
| Read and set the RTC. Preserve dates with ZXD, COPY and LBREXT. | [Passed on December 11][board run] |
| Share files under CP/M 2.2 and banked CP/M 3 and read the time | [Passed on December 11][board run], after a replacement disk switched to `NETWORK` |
| Time sequential reads and two-file copies | Moved to the [disk I/O work]. The comparison with packet firmware was dropped. |
| Build from a fresh recursive checkout and check the release package | Not recorded. The [control interface plan] has the current release checks. |

The proposed drive redirector became the [shared BDOS service]. The
[FatFs upgrade] and [build switches] had their own plans.

### Changes since completion

The CP/NET packet opcodes were replaced by the shared BDOS service on
December 11. The mailbox at FEF0h and port 07h were replaced by the [control
interface] on December 22. The [BDOS reference] has the current behavior.

## Original plan

Replace the BDOS stub with the GPL-licensed ZSDOS 1.1 and improve files for
both standalone programs and RomWBW's CP/NET clients. Put sequential reads and
two-file copies on Rev 6 first. Implement the BDOS behavior those programs
use. Disk checkers, raw sector tools and DateStamper databases were out of
scope.

## Rev 6 size

The stock build at `c856134` used 94,786 flash and 4,376 static SRAM bytes.
Each delta compares two adjacent experimental builds with the same toolchain.
Link the current firmware again before relying on one.

| Comparison | Flash bytes | Static SRAM bytes | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Packed-BCD RTC baseline (`aaa748c`) | 87,792 | 3,761 | — | — |
| FatFs flush and timestamp fixes (`b178968`) | 87,806 | 3,761 | +14 | 0 |
| Integration build before the mailbox | 96,788 | 4,389 | — | — |
| Fixed mailbox | 96,190 | 4,383 | −598 | −6 |
| Directory modification stamps for ZXD | 96,308 | 4,387 | +118 | +4 |
| Modification time writes for COPY and LBREXT | 96,732 | 4,387 | +424 | 0 |
| Monitor-only export management | 96,138 | 4,387 | −594 | 0 |
| Semicolon-separated monitor path | 95,848 | 4,383 | −290 | −4 |
| Drive letters and mounted image listing | 96,162 | 4,383 | +314 | 0 |
| Optional BDOS and CP/NET tracing, both off | 94,834 | 4,381 | −1,328 | −2 |
| [File and interface review] | 94,784 | 4,381 | −50 | 0 |
| Runtime filename `zsdos.bin` | 94,788 | 4,383 | +4 | +2 |
| Empty startup path | 94,786 | 4,376 | −2 | −7 |

## Verification

These checks ran before the board tests, with RomWBW `db674da`.

| Area | Result |
| --- | --- |
| Applications | MBASIC 5.29 wrote a text file. ZXD 2.1 and 2.2 showed FAT times. COPY 1.73 preserved 2000-02-29 23:59 on a verified 80 KiB copy. LBREXT 3.6 restored 1989-10-08 from `RCP.LBR`. |
| Calendar | 186 cases passed, covering leap years, the 2100 exception, invalid fields and directory sector boundaries. |
| File I/O | The two-file loop crossed extents with no FAT opens, directory reads, metadata lookups or syncs. Regressions covered copied FCBs, path order, aliases, rename collisions, read-only exports, short writes, flush retries and empty mounted images. |
| Builds | Rev 6 and the sanitized host suite passed, including FAT16 images. Clang checked both AVR targets. Both guest assemblers produced identical programs. |
| Guest suites | All 58 checks in five suites passed in the emulator. |
| RomWBW | Both ROMs and the combo image were rebuilt. Clients extracted from slices 0 and 3 matched their archives. A changed transport replaced both clients in an existing image. |

[BDOS reference]: ../../../../reference/bdos-service.md#standalone-zsdos
[board run]: ../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11
[build switches]: ../firmware/firmware-feature-flags.md
[control interface]: ../../../../reference/control-interface.md
[control interface plan]: ../../firmware-features/control-interface.md#release-checks
[CP/M programs from the SD card]: ../../../../guides/cpm-on-fat.md
[disk I/O work]: ../firmware/disk-io-optimization.md
[editor check]: guest-files-and-disk-discovery.md#outcome
[FatFs upgrade]: fatfs-upgrade.md
[File and interface review]: ../firmware/firmware-feature-flags.md#historical-packet-tracing
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/guest-software-and-storage/zsdos-cpnet-fat.md
[shared BDOS service]: romwbw-fat-drives.md
