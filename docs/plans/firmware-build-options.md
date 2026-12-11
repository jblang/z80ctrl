# Firmware build options

Let builders choose the CP/M compatibility features and monitor tools they use. Stock `rev6` keeps today's application behavior. A smaller build can make different tradeoffs without editing handlers or maintaining a fork. Give priority to ordinary application I/O, especially sequential records and alternating source/destination copies.

## Configuration

- Add one small firmware configuration header with documented numeric defaults. Accept `-DNAME=0` and `-DNAME=1` overrides and use `#if NAME` so zero disables a feature. Reuse existing hardware settings such as `TMS_BASE` and `USE_RTC` for their existing purposes. Keep the stock definitions shared between PlatformIO and the host test build.
- Document a custom PlatformIO environment inheriting `env:rev6` and its complete `build_flags` list, with only the desired overrides appended. For example, adding `-DCPNET_EXACT_LENGTH=0` selects record-sized CP/NET files. Provide a tested small example and a table of defaults in the developer guide. Keep both repository-root and firmware-directory builds usable. [Build configuration](../../firmware/platformio.ini) · [Build guide](../guides/developer.md#build-rev-6)
- Compile out each feature at its command, protocol handler or data-owner boundary. Remove associated strings, persistent state and scratch buffers when unused. Keep a single copy of normal record I/O. Preserve the port numbers, mailbox layout, CP/NET function numbers and the packaged guest runtime across profiles. For an unavailable function, return the documented error through the existing entry point.
- Land the CP/M options first. Add the independently useful monitor options in a second change. Use separate before/after measurements for a FatFs upgrade and for feature switches.

## CP/M options

The figures below are **bytes saved by disabling one feature** in earlier linked Rev 6 experiments. Most used a 97,294-byte flash / 4,397-byte static SRAM baseline. Entries marked † used an earlier 101,316 / 4,480 build. With an empty startup path and tracing disabled, the stock Rev 6 build uses **94,786 flash bytes and 4,376 static SRAM bytes**. Rebuild each switch on the implementation revision before publishing size estimates. Combined savings require a combined link.

| Proposed option, stock default on | Flash / static SRAM saved | Contract when disabled |
| --- | ---: | --- |
| `CPNET_EXACT_LENGTH` | 622 / 0 | Ordinary 128-byte record reads and writes continue. Return zero for the requested last-record byte count on open and in directory replies. Reject an explicit function 30 byte-count update before changing attributes or length. Copies through CP/M 3 may pad a binary file or report failure. |
| `CPNET_FULL_DIRECTORY` | 472 / 0 | Reject an explicit `BFh` full-sector search with the invalid-FCB reply and close its search state. Keep ordinary searches and the `3Fh` all-user entry form. Make the function 101 label response consistent with the reduced directory view. |
| `CPM_WILDCARD_MUTATIONS` | 422 / 0 | Reject wildcard renames and wildcard attribute updates before changing any file. Keep exact-name operations, wildcard listing and deletion on both interfaces. |
| `BDOS_SUBMIT_SCAN` | 204 / 0 | Full and selective reset still flush and report errors. Successful resets return zero without scanning for pending dollar-prefixed submit files. A command processor relying on that indication loses batch-file detection. |
| `BDOS_FULL_DIRECTORY` | 158 / 130 | Return each matching entry in slot zero and mark its three neighbors deleted. Preserve Search Next, extent order and the current enumeration limit. The prototype moved a 128-byte result to the stack. Measure peak stack usage as well as static SRAM before claiming usable memory savings. |
| `BDOS_CLOCK_SET` | 154 / 0 | The built-in ZSDOS clock service returns `FFh` for set. Keep RTC reads, the monitor's date command, FAT modification times and the existing guest clock vector. Exercise builds with and without RTC hardware support. |
| `CPM_EDITABLE_PATH` | 1,350 / 158 † | Omit the monitor’s `path` command and utility-directory search. Local COM and drive lookups still work. The figure is historical and includes a fixed fallback in the measured build. Remeasure against the empty startup path. |
| `BDOS_INITIAL_USER_COMMAND` | 204 / 0 † | Start standalone COM files as user zero and omit `cpmuser`. Applications can still select a user. All users still see the drive's FAT directory. |
| `CPNET_PACKETS` | 4,628 / 299 † | Omit the network SEND/RECV server, its packet storage and `netdbg`. Keep export management and standalone BDOS access to drives B–H through those mappings. This profile is for standalone users. |

With `CPNET_PACKETS=0`, compile out network-only subfeatures even if their defaults are on. Keep the standalone portion of tracing independently available. Reserve DMA commands C0h/C1h in the dispatcher. With packets disabled, consume SEND and RECV without touching guest memory. The bundled requester writes an FFh sentinel before RECV and reports a network receive error if it survives. Test that path and guard bytes around the packet buffer. For packet-enabled builds, preserve reply lengths, capability reporting and cursor cleanup for every disabled extension. [Bundled requester](../../guest/RomWBW/Source/CPNET/z80ctrl/snios.asm) · [DMA dispatch](../../firmware/lib/emulation/dma.c) · [CP/NET](../../firmware/lib/emulation/cpnet.c) · [Wire reference](../reference/dma-and-byte-io.md)

## Other measured options

These independent monitor experiments used the † baseline above. Each proposed default preserves the existing Rev 6 interface.

| Build choice | Flash / static SRAM saved | Implementation and impact |
| --- | ---: | --- |
| Omit monitor disassembly | 3,674 / 0 | Omit `disasm` and make opcode watches print the raw address and byte. Retain breakpoints, watches and stepping. |
| Omit monitor X/YMODEM | 2,892 / 8 | Omit `xmrx` and `xmtx`. SD-card transfers remain available. |
| Omit Intel HEX | 2,582 / 0 | Omit `loadhex` and `savehex`. Keep binary load/save. Verify any automatic file dispatch uses the same setting. |
| Compact monitor help | 1,464 / 0 | Print names and arguments. Preserve command lookup and the visibility of hidden aliases without retaining description strings. |
| Omit AVR-side TMS9918 support | 4,344 / 30 | Document the existing `TMS_BASE` choice. Build and exercise a serial-only configuration. |
| TMS font storage | 684 / 0 packed, or 2,062 flash saved with **10 more SRAM bytes** for SD | Keep the embedded font as default. Offer mutually exclusive packed-flash and SD-file modes only for TMS-enabled builds. Verify all 2,048 glyph bytes. Package the SD asset at `/FONT.BIN` and keep the serial monitor usable if it is missing or short. |

Use a command-table guard together with the handler, callers and dispatch mock for each monitor switch. Apply the same flag to aliases and command help. Put the user-visible command availability and font setup in the permanent references when shipped. [Command table](../../firmware/src/cli_commands.h) · [Dispatch mock](../../firmware/test/cli_mock_test.c) · [Monitor commands](../reference/monitor-commands.md)

## Implemented trace switches

`DEBUG_BDOS` includes `bdosdbg` and BDOS transaction, FCB and directory-entry dumps.
`DEBUG_CPNET` includes `netdbg` and packet header tracing. Both default to off.
Ordinary FatFs error reporting follows the guest’s BDOS error mode in every build.
These are independently linked Rev 6 builds after the file and interface review. [Build instructions](../guides/developer.md#build-rev-6)

| Trace support compiled in | Flash bytes | Static SRAM bytes |
| --- | ---: | ---: |
| Neither (stock) | 94,784 | 4,381 |
| BDOS | 95,808 | 4,382 |
| CP/NET | 95,086 | 4,382 |
| Both | 96,108 | 4,383 |

## Measurements that affect the design

- **Optional file dates.** Stock standalone searches now show modification times in ZXD (+118 flash, +4 static SRAM). Standalone function 103 preserves modification times for COPY and LBREXT (+424 flash, +0 static SRAM). Treat its write support as a candidate for a separate build switch. Function 102 and network file dates remain unimplemented. A separate read-only modification-time prototype for the guest interfaces added 1,114 flash and 8 static SRAM bytes against its contemporary date-disabled build. Stock ZXD displayed a populated Modified column. Measure any additional file-date interface independently and verify it with an application that uses it. A configuration using date entries in full directory sectors must declare that dependency. FAT write timestamps and guest RTC reads stay independent.
- **Already simplified.** Historical cuts measured 174 flash bytes for fast relog, 104 for partial-close handling, and 218 for dropping lock ID and file-existence validation together. The current implementation treats drives as removable, reopens after partial close and checks file existence using ID zero. Those numbers are historical and the retired implementations have no build switches. Keep the current two-file cache and compact FCB writeback in all profiles. A full FCB-tail writeback once saved 364 flash bytes at the cost of extra guest-bus traffic on ordinary reads and writes.
- **Toolchain settings.** On the † baseline, linker relaxation alone saved 854 flash bytes, shared call prologues saved 5,484, and the combined link saved 6,442. Treat these as a separate AVR build experiment. Time the record loop on a Rev 6 before adopting flags that change call overhead. Exclude these figures from feature savings.

## Validation and publication

1. Build stock Rev 6, each single switch away from its default, all proposed CP/M switches off, and a mixed build with packet service on and both CP/M 3 extensions off. Also build packet service off with editable standalone exports and tracing enabled, and each font mode with video enabled. In clean builds record flash, static SRAM, toolchain, flags and the actual combined sizes. Check the link map for disabled handlers, strings and buffers. A stock build should pay no per-record configuration cost.
2. Run the full host suite at stock settings. Parameterize affected mocks to run each enabled and disabled contract, including profile interactions, failed flushes, malformed requests, copied FCBs, mounted images and write protection. Compare the guest binaries from both assemblers. Use the same stock guest binary against the firmware variants. [Host and guest checks](../guides/developer.md#run-the-host-tests)
3. Run standalone `bdostest`, network `cpntest` where packets are enabled, a stock PIP copy/verify and a ZXD listing. Verify exact byte lengths with 0-, 128- and 129-byte inputs. Exercise an editor's save/rename sequence and local-only lookup and a configured utility path. Check that disabled functions fail without partial file changes. [Standalone guide](../guides/cpm-on-fat.md) · [CP/NET guide](../guides/cpnet.md)
4. For stock and small builds, repeat the alternating 130-record test and compare file contents. Require zero extra FAT opens, directory reads, metadata lookups and syncs inside that transfer. Measure sustained copy throughput on the same board and card, including final close. Publish the tested settings, measured sizes and application tradeoffs in the developer guide. [Hardware checklist](../guides/developer.md#validate-on-hardware)

## DMA caller audit

Of the 40 remaining DMA opcodes, RomWBW, the standalone runtime or shipped
examples use 20. Fifteen more have bundled guest regression callers. Five
have host tests as their only in-tree callers. External guest binaries may
use any documented opcode. This inventory counts calls by opcode, including
RomWBW assembly that bypasses the native guest wrappers. For example,
RomWBW uses disk init, disk write and RTC set even though no bundled program
calls the corresponding `z8c_disk_init`, `z8c_disk_write` or `z8c_rtc_set`
wrapper.

| Bundled callers | Opcodes (hex) |
| --- | --- |
| RomWBW, standalone BDOS or shipped examples | Disk `00–03`, system `10–13`, timer `16–17`, RTC/NVRAM `20–23`, FAT open/close/read `30–32`, BDOS `50`, CP/NET send/receive `C0–C1` |
| Guest tests only | Floppy image info `04`, channel configuration/info `18–19`, IOX read `24`, FAT write/seek `33–34`, stat/directory operations `37–3D`, current directory `3F`, free space `41` |
| Host tests only | IOX write `25`, FAT truncate `35`, sync `36`, change directory `3E`, change attributes `40` |

Isolated Rev 6 links against 96,138 flash and 4,387 static SRAM bytes gave
the following savings for omitting individual host-test-only commands.
Removing all five together measured **162 flash bytes and 2 static SRAM
bytes** (95,976 / 4,385). All five remain part of the native guest API.

| Opcode | Flash saved | Static SRAM saved | Guest operation lost |
| --- | ---: | ---: | --- |
| `25` | 22 | 2 | Write an IOX chip register directly. The IOX example uses a byte channel. |
| `35` | 16 | 0 | Truncate a native FAT handle at its current position. |
| `36` | 32 | 0 | Flush a native FAT handle and keep it open. The file byte channel also supports flushing its bound handle. |
| `3E` | 28 | 0 | Change the current FAT directory through DMA. |
| `40` | 34 | 0 | Change FAT attributes through the native API. |

Test-only callers include useful public operations such as writing files,
enumerating directories and binding a byte channel to a FAT handle. Keep
those uses in mind when deciding on build switches. The measurements cover
the guest entry points only. [DMA reference](../reference/dma-and-byte-io.md) ·
[Guest calls](../reference/guest-assembly.md)
