# Firmware review verification

The firmware code review is complete. The findings and Rev 6 smoke tests below
describe the PlatformIO firmware before the RomWBW changes. The host regression
tests execute production code with mocked dependencies.

## December 8, 2026 documentation verification

The firmware and guest source baseline was 3228010. The root rev6 command
reported 87,894 of 131,072 flash bytes and 3,761 of 16,384 static RAM bytes
with Atmel AVR 5.3.0 and AVR GCC 7.3.0. The host runner passed all C mocks
using GCC without sanitizers. Clang was unavailable, so the AVR header
checks were skipped on this run. All ten standard guest targets assembled
with z80asm 1.8 and SjASMPlus 1.24.1 and matched the checked-in binaries.
The tutorial's greet.asm also assembled to identical output with both
tools. On a fresh FAT image, the existing Z80 prototype loader printed
the expected greeting for greet and hello world, and the standalone
cpmhello.com printed its BDOS success line. The dmaprobe example from
docs/reference/dma-and-byte-io.md also assembled to identical bytes with
both tools and printed DMA OK through the same prototype loader.

Open SIMH 4.1 (`4d383732`) booted the `cpm2.dsk` from Peter Schorn's
CP/M 2.2 archive with `app.dsk` on drive `B:`. The walkthrough's `LS A:`,
`LS B:`, and `SURVEY` commands ran successfully. The supplied `B:FAC`
printed `120` for `5`, and Ctrl+C returned to the CP/M prompt.
WordMaster opened `FAC.SPL` and `SPL.TXT`, paged in both directions, and
returned to CP/M after `Q`. `SPL FAC` and Link-80 produced `FACNEW.COM`
on drive `B:`, and the rebuilt program printed `120` for `5`.

No physical console was attached for this run. The implementation record
contains the earlier Rev 6 guest, RomWBW, and CP/NET results. The build
guide covers the build, upload, and test commands.

- [RomWBW and CP/NET verification record](../../firmware/ROMWBW_CPNET.md#verification-record)
- [Firmware builds and testing](build-and-test.md)

## Historical review commands and results

Run the Python commands from `firmware` with Python 3 and Clang with sanitizer
and AVR target support. Run the PlatformIO and Git commands from the repository
root. Set `AVR_INCLUDE_DIR` if the AVR headers are outside
`~/.platformio/packages/toolchain-atmelavr/avr/include`.

| Command | Result |
| --- | --- |
| `ASAN_OPTIONS=detect_leaks=0 python3 test/run_host_tests.py` | Passed six AVR peripheral mocks, fourteen host suites for the Rev 6 configuration, and both header checks |
| `python3 test/avr/check_gpio_headers.py` | Passed ATmega1284P and AVR128DB64 |
| `python3 test/avr/check_peripheral_headers.py` | Passed UART, SPI, timer, and chip-select syntax checks for both MCUs |
| `pio run -e rev6 -v` | Clean build through the root shim with `-Wall` and zero warnings |
| `pio run --project-dir firmware -e rev6 -v` | Clean build with zero warnings and an identical `firmware.hex` |
| `git -c core.whitespace=cr-at-eol diff --check` | Passed with the existing CRLF assembly files |

Verification used Python 3.14.10, Clang 22.1.8, PlatformIO Core 6.2.0, the
Atmel AVR platform 5.3.0, and AVR GCC 7.3.0. LeakSanitizer was disabled in the
sandbox. AddressSanitizer and UndefinedBehaviorSanitizer both ran. AVR GCC
treats return-type, uninitialized, possibly uninitialized, and incompatible
pointer-type diagnostics as errors. No vendor warning suppression was needed.

| Firmware build for Rev 6 | Flash | Static RAM |
| --- | ---: | ---: |
| Review baseline (`3d8fb54`) | 67,470 / 131,072 bytes (51.5%) | 3,311 / 16,384 bytes (20.2%) |
| After disk retry fix | 71,918 / 131,072 bytes (54.9%) | 2,954 / 16,384 bytes (18.0%) |
| Change from baseline | +4,448 bytes | −357 bytes |
| RomWBW + CP/NET + `z8cfat` (Phase 5, before rebase) | 85,118 / 131,072 bytes (64.9%) | 3,773 / 16,384 bytes (23.0%) |

The disk retry fix adds 36 bytes of flash compared with `7c79ea2`. Static RAM is
unchanged and excludes runtime stack use.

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

- The default I/O port assignments and DMA command numbers match the review
  baseline. The published File DMA mailbox is 17 bytes and the shipped CP/M
  stub mailbox is 12 bytes. Removing a two-byte field from the firmware-side
  BDOS layout made it match the shipped guest. File DMA exchanges native FatFs
  objects, so clients depend on the target's object layout and FatFs
  configuration. Enabling `FF_USE_CHMOD` for BDOS also enables the File DMA
  `F_CHMOD` and `F_UTIME` commands. Rebuilt `bdos.bin` supplies the new disk
  reset, write protection, and allocation-vector behavior. The RomWBW branch
  replaces the legacy File DMA protocol and keeps its guest software under
  `guest/`. [Guest test guide](guest-tests.md)
- FAT16 round-trips exercised BDOS I/O and File DMA metadata, timestamps, and
  interleaved searches using the bundled FatFs. ZDE 1.7 startup was also tested
  in a Z80 simulator. Tests on a Rev 6 board confirmed ZDE command-line loading,
  File DMA (`dmacheck` v2), and HEX loading (correct payload and a
  sentinel unchanged across deliberately malformed records).
- The disk mock covers latched seek and write errors during a flush, a failed rewind,
  and a seek clipped by a full volume. A temporary FAT16 test with the bundled
  FatFs injected one block read failure and one block write failure in separate
  runs. The retry persisted the original sector in both runs. The adjacent bytes
  and a same-named image in a different directory were unchanged.
- The review preserved the existing editor configuration and the local
  PlatformIO upload port, monitor port, baud rate, line ending, and raw mode.

## Rev 6 hardware checklist

Use an SD card with copies of the disk images and files you want to test.

1. From the repository root, upload with `pio run -e rev6 -t upload --upload-port PORT`.
   Open the serial console at 115200 baud and confirm that the monitor starts
   and `dir` lists the SD card.
2. Run `haltkey ^Y` in the monitor, then `boot CPMTEST.DSK` using a writable copy
   of a known-good CP/M disk image. In CP/M, use `PIP CHECK.TXT=SOURCE.TXT` with
   a file already on the image. If a second test disk is mounted, also copy a
   file to it and switch between the drives. Once CP/M returns to its prompt,
   use Ctrl+Y to enter the monitor. Run `unmount 0`, boot the same image again,
   and confirm the saved contents with `TYPE CHECK.TXT`.

   **Drive 0 passed on Rev 6.** SIMH CP/M 2.2 booted from `cpm2.dsk`.
   `PIP TEST.TXT=EX.SUB` created a file that survived `unmount 0` and a second
   boot of the same image. `TYPE TEST.TXT` displayed the same contents as
   `TYPE EX.SUB`.

   **Drive 1 passed on Rev 6.** `PIP B:TEST.TXT=A:EX.SUB` copied the file to
   `tp3.dsk`. CP/M could still list drive A after `unmount 1` and reported a
   bad sector when it tried to read the unmounted drive B. After `mount 1 tp3.dsk`,
   `TYPE B:TEST.TXT` displayed the same contents as before unmounting.

3. Run `base 0`, `poke fffd 55`, `poke 10003 66`, `fill fffe 10002 aa`, and
   `dump fffd 10003`. The first seven bytes on the row starting at `0FFFD`
   should be `55 AA AA AA AA AA 66`.

   **Passed on Rev 6.** The dump showed all five fill bytes across the `FFFF`
   to `10000` boundary, with `55` and `66` intact on either side.

4. Receive a 33,792-byte file in XMODEM 128-byte mode with `xmrx RX128.BIN`
   (264 packets) and a 263,168-byte file in XMODEM-1K mode with `xmrx RX1K.BIN`
   (257 packets). Both transfers pass packet numbers 255, 0, and 1. Use `xmtx`
   to send each file back in XMODEM-1K mode and compare it byte for byte with the
   original. Both sizes are multiples of 1,024, so the return transfer needs no
   padding. Also run `xmrx` without a filename and send a YMODEM batch containing
   `YMDATA.BIN` (1,024 bytes) and `EMPTY.BIN` (0 bytes). Check both names with
   `dir`. Send both files back with `xmtx`, using Minicom's XMODEM receive for
   each. Compare `BACKYM.BIN` with `YMDATA.BIN` and confirm `BACKEMPTY.BIN` is
   zero bytes.

   **Both XMODEM upload block sizes passed on Rev 6.** `BACK128.BIN` matched
   `TEST128.BIN` across all 33,792 bytes, and `BACK1K.BIN` matched `TEST1K.BIN`
   across all 263,168 bytes. Both matches include the zero-filled packet at
   rollover.

   **YMODEM batch smoke test passed on Rev 6.** Both filenames appeared in `dir`.
   After `loadbin`, the monitor dump matched all 1,024 original bytes of
   `YMDATA.BIN` and the following 384 bytes retained the `FF` fill. Loading
   `EMPTY.BIN` left all 352 dumped bytes at `FF`.

5. Run a known `.COM` with arguments using the `bdos.bin` that matches the
   firmware on the SD card. Confirm that the application sees its arguments
   and can read and write a file. Use the native guest test guide for the
   RomWBW DMA interface. [Guest test guide](guest-tests.md)

   **Direct `.COM` launch passed on Rev 6.** The board tester confirmed that
   launching with arguments and FAT-backed file I/O worked.

6. If a DS1302 is fitted, set a known date and time with
   `date yy mm dd wd hh mm ss`, then run `date` twice to verify the fields and
   that the seconds advance. If a TMS9918A is fitted, use a temporary build
   with `tms_init(TMS_MULTICOLOR)` in `src/z80ctrl.c` and run
   `tmsdump 3800 3aff`. The 768 bytes should be six groups of four identical
   32-byte rows, from `00`–`1f` through `a0`–`bf`. Restore the regular firmware
   after this check.

   **DS1302 passed on Rev 6.** The board tester confirmed RTC operation. The
   TMS9918A multicolor result comes from the host regression, which verified all
   768 entries.

7. If you have a scope or logic analyzer, check the Z80 clock during execution
   at `clkdiv 10` (2 MHz) and watch `/BUSREQ` and `/BUSACK` during a monitor
   memory operation. Confirm that the Z80 releases the bus before the AVR
   asserts the memory strobes.

   **Bench timing measurements were waived for this review.** The host suite's
   passing timer and I/O checks were accepted for this pass. Physical clock and
   bus timing remain unmeasured.
