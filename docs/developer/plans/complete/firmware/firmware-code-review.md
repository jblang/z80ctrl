# Firmware code review

**Complete · 2026-12-07.** Commit `b7db0f2` landed the fixes for nine groups
of firmware defects, with host regression tests and Rev 6 smoke tests. The
fixes added 4,448 bytes of flash and saved 357 bytes of static SRAM.

These results predate the RomWBW port. See [Firmware builds] for current
commands. The [full plan] has the original instructions and acceptance checks
for each stage.

## Outcome

Several of the defects could lose data or report success after a failure.
[Findings and fixes](#findings-and-fixes) lists each one with the functions
that correct it.

Three rules from this review still apply.

- **`FR_OK` does not mean a complete write.** FatFs can return it after
  writing fewer bytes than requested. Check the byte count, close both files
  and report the first error.
- **Cached data belongs to its original location.** Save the drive, track and
  sector with the buffer. A failed flush must keep the dirty data and block
  the change that would lose it.
- **Packet numbers are not protocol state.** XMODEM numbers wrap at 256, so
  packets 0 and 1 also occur in the middle of a file.

### Limits

- Physical clock and bus timing were not measured. The bench check was waived
  and the passing host timer and I/O checks were accepted instead. To do it,
  run at `clkdiv 10` (2 MHz) and capture CLK, /BUSREQ and /BUSACK during a
  monitor memory operation. The Z80 must release the bus before the AVR asserts
  the memory strobes.
- The 768-entry TMS9918A table was checked on the host only. To check it on a
  board, build with `tms_init(TMS_MULTICOLOR)` in `src/z80ctrl.c` and run
  `tmsdump 3800 3aff`. Expect six groups of four identical 32-byte rows, from
  `00`–`1f` through `a0`–`bf`. Restore the regular firmware afterward.
- LeakSanitizer was off in the sandbox.

The original brief also asked for shared abstractions once the fixes had
tests. That stage became the [refactoring plan].

## Original plan

Treat each finding from an earlier review as a hypothesis, reproduce it, fix
it and add a regression test. The brief set these limits.

- Preserve command names, ports, DMA command numbers, mailbox layouts and
  existing guest programs. Report design questions instead of inventing
  incompatible behavior.
- Don't modify FatFs to suit incorrect callers. Don't change bus timing,
  interrupts or register sequences without a demonstrated bug.
- Tests run the production code with mocked dependencies. Host tests can't
  prove AVR integer behavior, memory layout or timing, so keep the target
  build.

The work was done when one command ran the host suite, each finding named its
fix and test, and the size change was recorded.

## Findings and fixes

| Area | Finding and code that fixes it |
| --- | --- |
| Memory transfers | Zero-length transfers and range errors. `mem_read`, `mem_write`, `mem_write_P`, their banked variants, `mem_iterate` and `mem_iterate_banked`, and `file_to_mem`/`mem_to_file` handle empty transfers and page and bank boundaries. `cli_fill`, `cli_savehex`, and `cli_savebin` check inclusive ranges before transferring. |
| FatFs writes and stdio | FatFs stdio confused EOF with data, and short writes could report success. `fatfs_getchar` and `fatfs_putchar` check the byte counts. `f_copy` preserves the first error and closes both files. `ffw_write_exact` and `ffw_write` propagate short writes through `mem_savebin`, File DMA, `bdos_readwrite`, `write_sector`, and `xm_receive`. |
| Monitor command parsing | Incomplete argument parsing and unchecked input. `cli_dispatch` and `cli_readline` bound arguments and lines. `parse_hex`, `cli_base`, `cli_poke`, and `cli_fill` validate memory arguments. `filename_with_suffix`, `cli_runcom`, `cli_runprg`, `file_dma_save_cli`, and `bdos_build_command_tail` bound guest launches. `cli_assign` checks all operands, and `cli_halt`, `cli_haltkey`, and `cli_breakwatch` match their keywords case-insensitively. |
| Device I/O | Read and write callbacks were reversed for the z80ctrl data ports. `iorq_dispatch` separates internal read replies, external observers, and writes. `z8c_getlo`/`z8c_gethi` and `z8c_setlo`/`z8c_sethi` handle their respective directions. Unassigned reads return `0xff`. |
| Disk buffering | Dirty sectors could be written at the drive’s new position, and a transient disk error could block later flushes. `write_sector` flushes to the cached drive, track, and sector. `seek_sector` rewinds the same open image after a latched I/O error and verifies the seek reached the requested offset. `drive_select`, `drive_control`, `drive_sector`, and `unmount_image` preserve dirty data when a flush fails. `drive_write` checks sector state and bounds. `cli_boot` checks that a requested image mounted. |
| XMODEM and YMODEM | XMODEM rollover could reopen a receive file or duplicate data. `xm_receive` tracks protocol state independently of packet numbers. `receive_packet`, `parse_ymodem_header`, `open_receive_file`, and `finish_receive_file` check packet integrity, bounds, and file lifetime. |
| CP/M BDOS | BDOS cached failed or incompatible opens, misreported extent sizes, and returned incomplete metadata. `fcb_openfil`, `close_cached_file`, `bdos_search`, `extent_records`, `bdos_size`, and `bdos_dma_execute` track valid state and return results. `bdos_readwrite` handles record bounds, clipped seeks, and zero-filled gaps. `bdos_attributes`, `bdos_terminate`, and `write_allocation_vector` support the rebuilt guest stub. `load_cpm_image` checks COM/runtime memory ranges, and `bdos_build_command_tail` supplies the terminator used by ZDE. |
| File DMA | File DMA could pass unterminated strings to FatFs and leave `F_STAT` metadata unwritten. `read_dma_string` and `file_dma_execute` check each input string, preserve the search pattern across `FINDNEXT`, and copy successful stat results. The dispatcher uses the bundled FatFs feature guards. `F_UTIME` reads the supplied timestamp, and `F_GETCWD` reserves room for the terminator. |
| HEX, RTC, and TMS9918A | HEX records could be decoded from truncated or extra input. `read_ihex_line`, `ihex_to_bin`, and `load_ihex` enforce record lengths, hexadecimal digits, checksums, and EOF fields. `rtc_write_burst` clocks the requested length and `rtc_set_date` sets all eight bytes. `tms_multicolor_name` fills all 768 entries. |
| Build diagnostics | Enabling `-Wall` first exposed eleven warnings. `literal` separates the table index from the token length, `operand` combines the immediate word as unsigned, and `disasm` returns the written length. `cli_mkdir` and `mem_loadbin` check results directly. `cli_xmtx`, `mem_savebin`, `cli_date`, `sio_unattach`, and `sio_status` drop unused locals. |

## Compatibility and hardware coverage

- **Interfaces.** Port assignments and DMA command numbers match the baseline.
  Removing a two-byte field from the firmware's BDOS mailbox made it match the
  12 bytes used by the shipped guest. The File DMA mailbox stayed at 17 bytes.
- **File DMA.** It exchanged native FatFs objects, so clients depended on the
  target's object layout and FatFs settings. Enabling `FF_USE_CHMOD` for BDOS
  also enabled `F_CHMOD` and `F_UTIME`. The RomWBW branch replaced this
  protocol with handles owned by the firmware.
- **Host FAT16 tests.** Round trips covered BDOS I/O, File DMA metadata,
  timestamps and interleaved searches with the bundled FatFs. Injected read
  and write failures showed that a retry saved the original sector and left
  its neighbors alone. The disk mock also covers a failed rewind and a seek
  clipped by a full volume.

### Rev 6 results

| Check | Result |
| --- | --- |
| CP/M 2.2 disks | Files copied to drives 0 and 1 survived unmounting. CP/M still listed drive A after drive 1 was unmounted and reported a bad sector for B. |
| Memory fill | `fill fffe 10002 aa` wrote five bytes across the bank boundary and left the bytes on either side intact. |
| XMODEM | A 33,792-byte file in 128-byte packets and a 263,168-byte file in 1 KiB packets matched after passing packet numbers 255, 0 and 1. Both included a zero-filled packet at rollover. |
| YMODEM batch | A 1,024-byte file matched and an empty file loaded no bytes. |
| Direct `.COM` launch | Arguments and FAT file I/O worked, including ZDE. |
| File DMA and HEX | `dmacheck` v2 passed. Malformed HEX records left a sentinel unchanged. |
| DS1302 | The board tester confirmed that the clock works. |

## Size

| Rev 6 build | Flash (bytes) | Static SRAM (bytes) |
| --- | ---: | ---: |
| Baseline (`3d8fb54`) | 67,470 | 3,311 |
| After the disk retry fix | 71,918 | 2,954 |
| Change | +4,448 | −357 |
| With RomWBW, CP/NET and `z8cfat`, before the rebase | 85,118 | 3,773 |

The disk retry fix accounts for 36 flash bytes over `7c79ea2`. Static SRAM
excludes the stack.

## Verification

- The host suite passed six AVR peripheral mocks, 14 Rev 6 suites and the
  header checks for both AVR targets. AddressSanitizer and
  UndefinedBehaviorSanitizer ran.
- Clean builds from the root and `firmware/` had no warnings with `-Wall` and
  produced identical images. AVR GCC now treats return-type, uninitialized
  variable and incompatible pointer warnings as errors.
- The tools were Python 3.14.10, Clang 22.1.8, PlatformIO Core 6.2.0, Atmel AVR
  5.3.0 and AVR GCC 7.3.0.

**Follow-up on December 8.** At `3228010` the Rev 6 build used 87,894 flash and
3,761 static SRAM bytes. The host mocks passed with GCC. Sanitizers and header
checks did not run because Clang was missing. All ten guest programs matched
the checked-in binaries with z80asm 1.8 and SjASMPlus 1.24.1. Open SIMH 4.1
(`4d383732`) ran the documentation's CP/M 2.2 walkthrough, including rebuilding
the SPL factorial program. No board was attached. The [RomWBW and CP/NET
record] has the earlier board results.

[Firmware builds]: ../../../firmware-build.md
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/firmware-code-review.md
[refactoring plan]: firmware-refactoring.md
[RomWBW and CP/NET record]: ../guest-software-and-storage/romwbw-cpnet.md#verification-record
