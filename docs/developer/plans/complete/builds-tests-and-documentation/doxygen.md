# Firmware Doxygen reference

**Complete · 2026-12-09.** Commit `ef775d0` finished the generated firmware
reference, and `bb528d9` refined its text. All six audit profiles passed
with no documentation warnings.

See [Generate the firmware reference] for current commands. The [full plan]
has the original instructions for each subsystem.

## Closeout

- **Coverage.** Every module, public function, variable and named constant
  in the five subsystems has a description. Source inventories cover local
  and conditional declarations that Doxygen does not extract.
- **Audits.** Doxygen 1.18.0 checked the six profiles below and the host
  compatibility headers. The [audit script] repeats the checks.
- **Navigation.** We generated the reference from a clean source copy and
  checked its group, declaration, source and repository links. Search found the
  three pilot symbols, `get_haltmask()`, `mem_stream_from_file()` and
  `channel_mailbox_t`. A person reviewed the generated pages.
- **Firmware.** The Rev 6 build and host regression suite passed. This host
  had no sanitizers or AVR Clang headers, so the runner skipped those checks.

The [disassembler review] fixed the negative indexed displacements found
during this work.

## Original plan

Complete the API reference for developers tracing a monitor command,
following a Z80 request or calling a firmware interface. Keep stock Rev 6 as
the default HTML and XML reference and audit conditional code separately.
The minimum was every module, public function, variable and named constant,
including private and local ones. Private functions needed descriptions when
their behavior depended on interrupts, state, timing or ownership.
A module could close once every symbol in its inventory pointed to a
verified description.

## Fixing the parser input

The pilot reported 1,846 warnings, including four stale `@file` references.
It also selected the wrong SPI branch for Rev 6 and omitted the SD write and
ioctl definitions. We fixed the input before using the warnings as a
measure of coverage.

- Adding `firmware/lib/fatfs` to `INCLUDE_PATH` and expanding
  `AVR_SPI_CLASSIC`, `_USE_WRITE`, `_USE_IOCTL` and `_USE_ISDIO` recovered
  the SPI and disk definitions. Expanding `CMD` exposed the command table.
- Expanding `DEBUG_TYPES`, `DEBUG_ENUM`, `IO_INT` and `IO_EXT` recovered
  the debugger values and device IDs. The audit compares the generated names
  with the preprocessed source, including the end markers.
- Macro expansion stays limited to the listed names. Doxygen's
  `-d preprocessor` trace shows whether an expansion worked, including table
  entries and branches inside functions that never reach the HTML.
- FatFs core sources, host mocks, guest programs and build products stay
  out of the input.

## Conditional code audits

Each audit starts from the stock settings and writes to an empty directory.
Defines are those in use at `ef775d0`.

| Audit | Changes from stock Rev 6 | What it proves |
| --- | --- | --- |
| Stock Rev 6 | None | WAIT, SPI, UART, timer and DS1302 definitions match the build. |
| Classic Rev 3/4 | `BOARD_REV=4` | The older WAIT expression and the card detect and power paths appear. |
| AVR128DB64 | Limited to the AVR drivers and chip selects | Interrupt vectors, SPI, GPIO and `cs_activate()` use the new backend. The board target was disabled. |
| DS1306 RTC | `DS1306_RTC` replaces `DS1302_RTC` | Clock and NVRAM functions link to `rtc_ds1306.c`. |
| Optional features | `BANK_BASE=0x78`, `BENCHMARK` and `SST_FLASH` | The alternate `mem_bank()` and the benchmark and flash commands appear. |
| Features disabled | No banking, RTC, video, sound or MSX keyboard | Optional definitions disappear while the core monitor and DMA paths remain. |

A function's declaration can stay visible when its feature is off. Check the
implementation location in the XML to tell whether the code is really there.

The audit script's `host` profile checks `avr_atomic.h` and `harvard.h` with
`__AVR__` undefined.

[Generate the firmware reference]: ../../../build-docs.md#generate-the-firmware-reference
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/builds-tests-and-documentation/doxygen.md
[audit script]: ../../../../audit_doxygen.py
[disassembler review]: ../firmware/disassembler-review.md
