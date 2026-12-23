# Firmware Doxygen reference

## Closeout

Completed on 2026-12-09 in `ef775d0`, with editorial refinement in `bb528d9`.

- Corrected parser configuration, source scope, navigation, and generated enums.
- Documented all five subsystems, using source inventories for local and
  conditional declarations as well as the generated API reference.
- Verified all six firmware audit profiles and the host compatibility headers
  with Doxygen 1.18.0. The final audit passed with zero documentation warnings.
- Generated and audited the reference from a clean source copy. Checked group,
  declaration, source, and repository links and the three pilot search entries.
  Human review covered the generated pages and subsequent presentation changes.
- Rev 6 build and host regression suite passed. Sanitizers and AVR Clang header
  checks were unavailable on this host and were skipped by the runner.
- Generation and audit procedures are retained in the developer guide and
  [Doxygen audit script](../../../../audit_doxygen.py).

The [disassembler review](../firmware/disassembler-review.md) resolved the issue with
negative indexed displacements.

## Original scope

Complete the generated API reference for developers tracing a monitor command,
following a Z80 request, or calling a firmware interface. The stock Rev 6 build
remains the default HTML and XML reference. Generate separate audit builds for
conditional code. Use the [developer guide](../../../build-docs.md#generate-the-firmware-reference)
for the generation command and output location.

## 1. Fix the pilot's input and navigation

A fresh run with Doxygen 1.18.0 reported 1,846 warnings, including four stale
`@file` references. It also selected the AVR128DB64 SPI branch in the Rev 6
build and omitted the SD write and ioctl definitions. Address parser and
navigation problems before treating the warning log or symbol list as a
coverage inventory. [Doxyfile](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/Doxyfile)

- Correct the stale `@file` names in `avr_spi.c`, `harvard.h`, `strutil.c`,
  and `strutil.h`. Use file descriptions and Doxygen references to connect
  the five existing groups to their public headers and implementation files.
  Start with startup → command table → handler, and /WAIT → I/O dispatch →
  DMA mailbox. [Generated home page source](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/doxygen-main.dox)
- Match the default flags to the stock build, including the AVR branches in
  `harvard.h` and `avr_atomic.h`. Keep macro expansion narrow. A trial with
  `firmware/lib/fatfs` on `INCLUDE_PATH` and `AVR_SPI_CLASSIC`, `_USE_WRITE`,
  `_USE_IOCTL`, and `_USE_ISDIO` added to `EXPAND_AS_DEFINED` recovered the
  expected SPI and disk definitions. Adding `CMD` to `EXPAND_AS_DEFINED`
  exposed the command table entries in Doxygen's preprocessor trace.
  Recheck vector names and generated channel handlers before using the
  symbol list. [PlatformIO configuration](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/platformio.ini)
- Expand `DEBUG_TYPES`, `DEBUG_ENUM`, `IO_INT`, and `IO_EXT` through
  `EXPAND_AS_DEFINED`. In a Doxygen 1.18.0 trial this recovered all six
  debugger values plus `DEBUGCNT`. It also recovered all device IDs,
  including `DEV_INVALID` (20 in stock Rev 6, 21 with the optional features,
  and 15 with the features disabled). Enable `WARN_IF_UNDOC_ENUM_VAL` to
  flag missing descriptions on values the parser recognizes.
- For each bus configuration, derive the expected debugger names from
  `DEBUG_TYPES` and preprocess `io_devices.h` with the configuration's
  defines and both row macros emitting their `id` argument. Append the
  respective sentinels. Compare these ordered lists with the corresponding
  `enumvalue/name` entries in the compound XML for `z80.h` and `io.h`.
  Check that the rendered documentation explains each value, including
  both sentinels. [Debugger definitions](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/bus/z80.h) ·
  [Device rows](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/bus/io_devices.h) · [Device enum](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/bus/io.h)
- Keep the firmware's FatFs configuration, disk adapter, and SD driver in
  scope. Keep vendored FatFs core sources, host mocks, guest programs, and
  build products out of the input. Capture each clean run's warnings and
  compare `xml/index.xml` with the source inventory for that configuration.
  Inspect the compound XML or HTML for descriptions and source locations.

## 2. Document interface contracts by subsystem

The minimum coverage is every in-scope module, every public function, and
every variable and named constant, including those with private or local scope.

Build a per-file inventory before annotating each subsystem. Start with the
C sources and headers under `firmware/src`, `firmware/include`, and
`firmware/lib`, applying the exclusions in step 1. Walk the declarations,
function bodies, macro definitions, and conditional branches. Record the
module and each required symbol, its enclosing scope and configuration where
relevant, and the location that explains it. Include public inline functions
defined in headers. For a shared comment, associate each covered name with it.
For example, track `req` and `got` separately inside `mem_stream_from_file()`
so a reviewer can find the distinction between bytes requested and bytes
read. [Memory stream implementation](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/bus/memstream.c)

- Give each module a description of its responsibility and link it from its
  subsystem group. Document every public function and shared type in its
  owning header, with parameters, return values, and any caller obligations.
- Document variables and constants at their declarations or definitions.
  Include globals, file-scope statics, local variables, struct fields, enum
  values, register aliases, and macros used as constants. A shared comment
  or table can cover related entries when it explains each entry's role.
  For locals that Doxygen does not extract, put the explanation in source
  comments where readers can see it in context.
- Document private functions at their definitions when their complexity or
  importance warrants it. Prioritize callbacks, helpers, and ISRs whose
  behavior depends on interrupt context, state, timing, or ownership.

Audit one subsystem at a time. Check interface descriptions against callers
and use the matching tests to confirm behavior. [Handlers and matching tests](../../../firmware-architecture.md#handlers-and-matching-tests)

| Subsystem | What to verify in the source and rendered reference |
| --- | --- |
| Monitor | Trace `main()` through `cli_start()` and command dispatch. Explain who owns `argv`, how argument counts are checked, and where built-in dispatch ends and guest launch begins. Link to the existing command syntax. [Monitor command reference](../../../../reference/monitor-commands.md) |
| Z80 bus and memory | Cover bus acquisition and release, debugger stop conditions, port assignment, and banked transfers. For `get_haltmask()`, replace the pilot's one-line description with the meaning of the `RESET` and `HALT` bits. For `mem_stream_from_file()`, describe scratch-buffer ownership and size, the writer callback and its bus requirements, short-read behavior with and without `require_exact`, and the meaning of `transferred` on failure. [Bus sources](https://github.com/jblang/z80ctrl/tree/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/bus) |
| Emulated devices | Trace DMA framing and bus handoff through completion. For `channel_mailbox_t`, render all eight byte offsets and directions, status values, valid channel and backend-unit ranges, and the different meanings of `0xff` on input and output. Check packed mailbox widths, buffer addresses, handle lifetime, mount cleanup, and returned status for DMA, FAT, block and floppy access, BDOS, and CP/NET. [DMA wire reference](../../../../reference/control-interface.md) · [Guest calling conventions](../../../../reference/guest-assembly.md) |
| AVR and peripherals | Start with the existing driver contracts. Check when UART operations block, what timer callbacks may do in interrupt context, when SPI speed and chip selects change, and how RTC, SD, IOX, video, sound, and flash operations affect board state. [AVR driver interfaces](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/avr/README.md) |
| Utilities | Cover parser inputs, buffer and length conventions, error reporting, and partial-transfer behavior in Intel HEX, X/Ymodem, the disassembler, and FatFs wrappers. [Utility sources](https://github.com/jblang/z80ctrl/tree/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/util) |

## 3. Audit conditional code

Start each run from the common Doxygen settings and write into an empty output
directory. Use the stock profile as the baseline. Replace mutually exclusive
defines and retain the parser settings across runs. Inspect the implementation
location in the XML for functions whose declarations stay visible with the
feature disabled. Use Doxygen's `-d preprocessor` trace to inspect conditional
includes, generated table entries, and branches inside function bodies.

| Audit | Changes from stock Rev 6 | Representative checks |
| --- | --- | --- |
| Stock Rev 6 | Use the `rev6` flags from PlatformIO. | `GET_WAIT` reads the Rev 5/6 WAIT signal, `SPI_MASTER` uses `SPCR`, `USART0_RX_vect` and `TIMER0_COMPA_vect` are present, and `rtc_get_date()` links to the DS1302 implementation. `xm_transmit()` uses the source's 1 KiB transmit path. |
| Classic Rev 3/4 | Use `BOARD_REV=4` for the shared Rev 3/4 branches. | `GET_WAIT` shows the Rev 3/4 expression and the MMC source includes its IOX card-detect and power-control paths. |
| AVR128DB64 backend | Limit input to `firmware/lib/avr` and `chipsel.c`/`.h`. Select `__AVR_AVR128DB64__` in place of `__AVR_ATmega1284P__`. The NG board target is disabled and has no bus definition in the current firmware. | Check `USART2_RXC_vect`, `TCA0_OVF_vect`, SPI0 register access, GPIO latch reads, and the AVR128DB64 definition of `cs_activate()`. |
| DS1306 RTC | Replace `DS1302_RTC` with `DS1306_RTC` and keep `USE_RTC`. | `rtc_get_date()` and NVRAM functions link to `rtc_ds1306.c`. The `date` handler and RTC DMA dispatch still appear. |
| Optional features | Replace `BANK_PORT` with `BANK_BASE=0x78`. Enable `BENCHMARK` and `SST_FLASH`. | Check the `mem_bank()` implementation, the `bench`, `erase`, and `flash` handlers and table entries, and `sst_write()`. |
| Features disabled | Remove `BANK_PORT`, `USE_RTC`, `DS1302_RTC`, `TMS_BASE`, `SN76489_PORT`, and `MSX_KEY_BASE`. | Check that gated command entries and runtime definitions for banking, RTC, and video are absent and that the core monitor and DMA paths remain visible. |

Review the host branches of the two firmware compatibility headers directly
with `__AVR__` undefined. In `avr_atomic.h`, account for the saved interrupt
state in `avr_atomic_enter()` and both loop variables in `AVR_ATOMIC_BLOCK`.
In `harvard.h`, check the host program-memory definitions and map each alias
to its host behavior. Enter these symbols and their source comment locations
in the same per-file inventory. [Atomic helper](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/avr/avr_atomic.h) ·
[Program-memory compatibility](https://github.com/jblang/z80ctrl/blob/caa4612a4eb213c5dfc5aa997d7928455c481e94/firmware/lib/util/harvard.h)

## 4. Verify and close the plan

- From a clean checkout, generate the stock reference. Open the home page
  and follow links into all five groups, from group entries to declarations
  and source, and back to the developer and guest references. Check that
  HTML search finds the three pilot symbols and their entries contain the
  audited contracts. Check the active definitions in each audit build.
- Close each module when every required inventory entry points to its
  verified description, including source comments for locals and host-only
  branches, and the generated enum names and descriptions pass the checks
  in step 1. Resolve malformed comments and unresolved references. Review
  any remaining undocumented private functions for complexity or importance.
- Run `python3 docs/check_links.py` and the firmware build and host checks
  if the implementation changes firmware files. Record the tested Doxygen
  version, generation and audit commands, output locations, and covered
  configurations in the [developer guide](../../../build-docs.md#generate-the-firmware-reference).
