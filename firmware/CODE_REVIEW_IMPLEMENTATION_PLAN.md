# Code review implementation and delegation plan

Use this document as the implementation brief. For a less capable model, assign one numbered stage at a time and review its diff and test results before assigning the next.

Fix the correctness issues identified in the z80ctrl firmware review, then introduce small abstractions that prevent those issues from recurring.

Work in `/Users/jblang/repos/z80ctrl/firmware`. Preserve the existing user changes to `.vscode/c_cpp_properties.json` and `../.clang-format`.

## Working rules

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

Run:

```sh
python3 test/avr/check_gpio_headers.py
python3 test/avr/check_peripheral_headers.py
```

Build the configured rev6 firmware and record compiler version, warnings, flash usage, and static RAM usage.

Create a small, repeatable host-test runner that builds into a temporary directory and returns a failure status if any compilation or test fails. Extend the existing mocking approach; do not add a large testing dependency.

The earlier review passed all six peripheral test combinations and both header suites. A direct AVR GCC rev6 build also linked successfully. Re-establish this baseline rather than assuming it remains valid.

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

## 11. Consolidate abstractions after the fixes pass

Perform these changes only after the preceding behavior has regression coverage.

Consolidate command metadata into one source of truth containing name, usage, handler, and argument constraints. Preserve aliases and conditional compilation.

Consider a count-based memory-transfer iterator that handles page and bank boundaries centrally. Preserve program-memory reads, bus ownership requirements, and intentional guest-address wrapping. Use byte-pointer arithmetic rather than arithmetic on `void *`.

Reuse bounded numeric parsing, string construction, and complete-write helpers where they eliminate duplicated validation. Keep error presentation in CLI code where practical.

Measure flash and RAM changes. Avoid dynamic allocation and heavyweight generic interfaces.

**Do not replace the DMA protocol with firmware-owned handles in this implementation.** That is a useful future design, but changing raw FatFs object exchange requires a versioned protocol and coordinated guest updates. Document a migration proposal separately.

**Acceptance:** Refactoring preserves tested behavior and public interfaces, reduces duplicated rules, and has measured resource costs.

## 12. Restore useful diagnostics and document completion

Remove the blanket suppression of `-Wall`. Fix meaningful warnings in touched first-party code.

Where supported, enforce return-type, uninitialized-variable, and incompatible-pointer diagnostics. Keep any necessary vendor-specific suppression narrow. Do not globally suppress warnings merely to obtain a clean build.

Replace the template README with actual build instructions, configured board support, host-test commands, and known hardware-validation requirements. Distinguish tested peripheral backends from complete board configurations.

Run the complete host suite, both header-check scripts, and the rev6 target build. Compare flash and RAM usage with the baseline. Inspect the final diff for accidental ABI, timing, or unrelated changes.

**Final handoff must include:**

- Each finding and the function that fixes it.
- Exact test/build commands and results.
- Resource-size changes.
- Any unresolved warnings or compatibility concerns.
- Hardware checks still required.
- Confirmation that existing user changes were preserved.

After each stage, report the changed files, demonstrated failure, implemented correction, and verification results. Do not describe a stage as complete solely because compilation succeeded.
