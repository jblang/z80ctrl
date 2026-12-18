# Firmware code review

**Complete.** The firmware fixes and verification landed in `b7db0f2`.
The [review report](#outcome) records the findings, build
sizes and Rev 6 smoke tests. Paths in the original brief are relative to
`firmware/`.

## Original working rules

- Read applicable repository instructions before editing.
- Inspect each affected function and its callers before changing it. Treat the findings below as hypotheses to verify against the current source.
- Keep each stage independently reviewable. Avoid unrelated formatting or renaming.
- Preserve command names, port assignments, DMA command numbers, mailbox layouts, and existing guest-program compatibility.
- Do not modify bundled FatFs to accommodate incorrect callers.
- Do not change bus timing, interrupt behavior, or MCU register sequences unless required by a demonstrated bug.
- Tests must execute production code with mocked dependencies, not copied implementations.
- Host tests cannot prove AVR integer behavior, memory layout, or hardware timing. Retain target compilation.
- Do not flash hardware, publish changes, or introduce a new framework.
- Report unresolved design decisions rather than inventing incompatible behavior.

## 1. Establish a reproducible baseline and test runner

Inspect `platformio.ini`, `lib/avr/README.md`, and the existing tests.

Run the UART, SPI, and timer mock tests for both `ATmega1284P` and `AVR128DB64`, using the compile commands documented in their source files. Enable AddressSanitizer and UndefinedBehaviorSanitizer.

The baseline included both AVR header checks. The [verification table](#historical-review-commands-and-results) gives the commands and measured results.

Build the firmware for the Rev 6 board using the PlatformIO `rev6` environment. Record compiler version, warnings, flash usage, and static RAM usage.

Create a small, repeatable host-test runner that builds into a temporary directory and returns a failure status if any compilation or test fails. Extend the existing mocking approach; do not add a large testing dependency.

The earlier review passed all six peripheral test combinations and both header suites. A direct AVR GCC build for the Rev 6 board also linked successfully. Re-establish this baseline.

**Acceptance:** One documented command runs the host regression suite, and baseline build results are recorded.

## 2. Fix zero-length memory transfers and inclusive-range handling

Files: `lib/bus/memory.c`, `lib/emulation/filedma.c`, `src/memory.c`.

Add an immediate zero-length return to all six public memory-transfer entry points: ordinary and banked read, write, and program-memory write.

In `file_to_mem`, do not call `mem_write` when FatFs returns zero bytes. In both DMA transfer directions, explicitly handle a zero-byte request by returning `FR_OK` with a zero transferred count.

Fix `cli_fill`:

- Reject `end < start` before subtraction or any write.
- Calculate the remaining inclusive length.
- Transfer at most `sizeof buf` bytes per iteration.
- Advance the address and decrease the remaining length by the actual chunk size.

Apply the same reversed-range validation to CLI save commands where appropriate. Preserve valid existing behavior.

Required cases: lengths 0, 1, 255, 256, 257, and 512; page-boundary crossing; bank-boundary crossing; reversed ranges; file reads at EOF.

Specifically reproduce `fill 0 100 aa`, where addresses are hexadecimal. It must write exactly 257 bytes, all `0xaa`, without reading beyond the staging buffer.

**Acceptance:** Zero-byte requests invoke no hardware-transfer callbacks; chunk totals exactly match requested lengths; sanitizer tests pass.

## 3. Repair FatFs stdio and short-write handling

Files: `lib/util/ffwrap.c`, `lib/bus/memory.c`, plus write callers in BDOS, disk emulation, and XMODEM.

In `fatfs_getchar`:

- Supply a real `UINT` byte counter to `f_read`.
- Return the byte as an unsigned value promoted to `int`.
- Return `_FDEV_EOF` for a successful zero-byte read.
- Return `_FDEV_ERR` for an I/O error.

These are distinct values in the installed AVR libc; do not substitute ordinary `EOF` for both.

In `fatfs_putchar`, supply a real counter and report failure unless exactly one byte was written.

Audit write operations for the combination `FR_OK` with fewer bytes transferred than requested. This is not a successful complete write.

Fix `f_copy` so that:

- The source is closed when opening the destination fails.
- A short write produces a failure result.
- Both opened files are closed.
- A close error is reported if no earlier error occurred.
- Cleanup does not overwrite the original failure.

Apply equivalent complete-write checks to binary saving and protocol/emulation writes. Use existing error conventions or a narrowly defined helper; do not invent a FatFs result value.

Required cases: empty file, ordinary byte, byte `0xff`, read error, zero-byte write, partial write, destination-open failure, and close failure.

**Acceptance:** Scripts terminate at EOF; binary bytes are not mistaken for EOF; incomplete writes cannot report success.

## 4. Fix command parsing and argument validation

Files: `src/cli.c`, `src/cpm.c`, `src/memory.c`, `lib/emulation/filedma.c`.

Parse the complete argument vector before selecting between built-in commands, `.COM`, and `.PRG` execution. Initialize `argc` deterministically and enforce the argument-array capacity.

Keep the existing fallback order: built-in command, `.COM`, then `.PRG`.

Correct these additional issues:

- Bare `poke` must return immediately after printing usage.
- `base` must parse and validate the requested address, not inspect the old global value.
- Reject an unaligned or out-of-range base without changing `base_addr`.
- Bound `.com`/`.prg` filename suffix construction.
- Bound command-line serialization into `clibuf`.
- Validate the CP/M command-tail capacity before writing its length and contents.

Preserve argument text. If command matching needs case normalization, normalize only the command token. Confirm filename lookup behavior before changing existing assumptions.

Introduce a small checked numeric parser if useful: detect missing digits, trailing junk, overflow, and values outside the command's range. Do not silently mask invalid user input into a different valid value.

Required cases: empty input, built-in command, unknown command, `.COM` and `.PRG` launches with arguments, bare `poke`, valid/invalid base values, and maximum-length inputs.

**Acceptance:** Every execution path receives initialized arguments, invalid commands perform no memory writes, and bounded buffers remain intact.

## 5. Correct and type the device callbacks

Files: `lib/bus/io.c` and relevant declarations.

Replace the setters in the internal read table with `z8c_getlo` and `z8c_gethi`. Replace the getters in the write table with `z8c_setlo` and `z8c_sethi`.

Introduce explicit callback types:

```c
typedef uint8_t (*device_read_fn)(void);
typedef void (*device_write_fn)(uint8_t);
typedef void (*device_observe_fn)(uint8_t);
```

Internal reads return a byte. External read observers consume a byte already supplied by hardware. Represent these separately rather than hiding both signatures behind `void *`.

Preserve PROGMEM storage and AVR-compatible function-pointer loading. Do not fix type errors with casts.

Give getters defined behavior for unsupported devices and unimplemented high-byte reads. Follow the existing unassigned-port convention and document the chosen value.

**Acceptance:** A mocked read invokes only a getter; a write invokes only the corresponding setter with the supplied byte; external observers still receive captured data; target compilation accepts the typed tables.

## 6. Make disk buffering safe across state changes

File: `lib/emulation/disk.c`.

Flush dirty data before changing track, sector, drive selection, or mounted image. Inspect every path that changes those values.

Make flushing return a result. Do not clear dirty state after a failed seek, write, or incomplete write. Do not proceed with a state change that would lose ownership of unflushed data.

Introduce a small cache record containing the buffered drive identity, track, sector, valid length, and dirty state. `write_sector` should use the cache's saved location rather than the drive's current mutable position.

Validate `drive_write` state before indexing `sectorbuf`. A selected drive with `byte == 0xff` must not write beyond the buffer. Inspect the existing protocol handling before changing the intentional extra-byte behavior.

Required cases:

- Dirty track 3/sector 2 followed by step-in and step-out.
- Drive switching with dirty data.
- Unmounting the selected dirty drive.
- Seek failure, write failure, and short write.
- Data writes before a write command and after sector completion.

**Acceptance:** Data is written to its original location, failed flushes retain recoverable state, and invalid write sequences cannot access outside the buffer.

## 7. Separate XMODEM/YMODEM state from packet numbers

File: `lib/util/xmodem.c`.

Introduce explicit transfer state sufficient to distinguish:

- Waiting for initial data or YMODEM metadata.
- Receiving file data.
- Processing YMODEM end-of-file.
- Waiting for the next file.

Track whether a file is open separately from the sequence number.

Packet numbers are modulo 256. During data reception, packets zero and one are ordinary sequence values after rollover. They must not trigger metadata parsing or reopen/truncate the file.

Detect duplicates using an explicitly wrapped previous sequence number. Acknowledge a valid duplicate without writing its payload again.

Validate metadata strings within the packet payload. Preserve existing checksum/CRC support and command behavior. Close an opened file on cancellation and errors, and do not acknowledge a failed write or finalization as successful.

Required cases: 255, 256, and 257 packets; both supported block sizes; zero-filled rollover data; duplicates around rollover; corrupt packets; cancellation; short writes; empty YMODEM files; two-file YMODEM batches.

Use real checksum/CRC validation in the final regression tests.

**Acceptance:** Received content matches the sent content across rollover, each file opens once, duplicate packets do not duplicate data, and every exit path handles file ownership correctly.

## 8. Repair BDOS return values and file-cache state

File: `lib/emulation/bdos.c`.

In `fcb_openfil`, return the actual `f_open` result. Mark a filename as cached only after opening succeeds.

Track whether the cached file object is valid. A matching filename alone must not imply an open file. Include access-mode compatibility when deciding whether an existing object can serve a request.

Inspect non-void functions that fall through without returning. For functions whose results reach the guest, return the appropriate BDOS success/error value. Change genuinely side-effect-only helper functions to `void` and update declarations and callers.

Fix directory record counts by calculating and clamping in a wide integer type before assigning to `dirfcb.rc`.

Also correct assignment/comparison precedence where it converts a FatFs error code into a boolean.

Required cases: successful open, failed open followed by retry, switching files, operations after close, size-query success/failure, and file sizes around 16 KiB and 32 KiB.

**Acceptance:** Every guest-visible result is initialized, failed opens cannot create valid cache entries, and a 32 KiB file does not report an empty extent.

## 9. Validate DMA strings and return F_STAT results

File: `lib/emulation/filedma.c`.

For every string-taking command, validate that the supplied bytes contain a terminator within the permitted length before calling FatFs.

For two-string commands such as `F_RENAME` and `F_FINDFIRST`, independently validate both strings. Replace unbounded `strchr` traversal with a bounded search.

Reject malformed input with `FR_INVALID_PARAMETER`. Do not call FatFs or modify guest output buffers for rejected input.

On successful `F_STAT`, copy `FILINFO` to the output address, matching the established directory-result convention.

Audit feature guards against the bundled `FF_*` configuration names. Do not enable optional features as part of this fix. If exercising a currently disabled branch reveals a separate issue, document it or fix it with a focused test.

**Acceptance:** Valid mailbox requests remain compatible, malformed strings cannot escape the staging buffer, and successful stat requests return metadata.

## 10. Fix HEX, RTC, and TMS boundary errors

These are separate small changes and should remain separately reviewable.

In `lib/util/ihex.c`, validate the encoded length using `11 + 2 * count`, excluding permitted trailing line endings. Reject truncation and invalid hexadecimal before decoding data. Check record-type-specific constraints. Do not add unsupported extended-address functionality during this repair.

Test valid and invalid checksums, maximum-length records, truncated data/checksum fields, invalid digits, EOF records, and LF/CRLF endings.

In `lib/peripherals/rtc_ds1302.c`, change burst iteration to `i < len`. Initialize all eight clock-register bytes, including the write-protect byte, using the existing intended policy. Test zero-, one-, and eight-byte bursts with a mocked serial interface.

In `lib/peripherals/tms9918.c`, use an index wide enough for all 768 entries in `tms_multicolor_name`. Verify the complete generated table against the intended pattern, not just the first 256 bytes.

**Acceptance:** Malformed HEX records cause no memory writes; RTC burst counts are exact; the complete TMS buffer is initialized.

## 12. Restore useful diagnostics and document completion

Remove the blanket suppression of `-Wall`. Fix meaningful warnings in touched first-party code.

Where supported, enforce return-type, uninitialized-variable, and incompatible-pointer diagnostics. Keep any necessary vendor-specific suppression narrow. Do not globally suppress warnings merely to obtain a clean build.

Replace the template README with actual build instructions, configured board support, host-test commands, and known hardware-validation requirements. Distinguish tested peripheral backends from complete board configurations.

Run the complete host suite and both header-check scripts, and build the `rev6` target. Compare flash and RAM usage with the baseline. Inspect the final diff for accidental ABI, timing, or unrelated changes.

**Final handoff must include:**

- Each finding and the function that fixes it.
- Exact test/build commands and results.
- Resource-size changes.
- Any unresolved warnings or compatibility concerns.
- Hardware checks still required.
- Confirmation that existing user changes were preserved.

After each stage, report the changed files, demonstrated failure, implemented correction, and verification results. Do not describe a stage as complete solely because compilation succeeded.

## Outcome

These results describe the PlatformIO firmware before the RomWBW changes.

### December 8, 2026 documentation verification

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

- [RomWBW and CP/NET verification record](../guest-software-and-storage/romwbw-cpnet.md#verification-record)
- [Firmware builds and testing](../../../README.md)

### Historical review commands and results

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

### Findings and fixes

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

### Compatibility and hardware coverage

- The default I/O port assignments and DMA command numbers match the review
  baseline. The published File DMA mailbox is 17 bytes and the shipped CP/M
  stub mailbox is 12 bytes. Removing a two-byte field from the firmware-side
  BDOS layout made it match the shipped guest. File DMA exchanges native FatFs
  objects, so clients depend on the target's object layout and FatFs
  configuration. Enabling `FF_USE_CHMOD` for BDOS also enables the File DMA
  `F_CHMOD` and `F_UTIME` commands. Rebuilt `bdos.bin` supplies the new disk
  reset, write protection, and allocation-vector behavior. The RomWBW branch
  replaces the legacy File DMA protocol and keeps its guest software under
  `guest/`. [Guest test guide](../../../guest-tests.md)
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

### Rev 6 hardware checklist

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

   **Drive 0 passed on Rev 6.** CP/M 2.2 booted from the AltairZ80 image `cpm2.dsk`.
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
   RomWBW DMA interface. [Guest test guide](../../../guest-tests.md)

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
