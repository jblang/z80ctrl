# Firmware feature flags

**Complete · 2026-12-16.** Builders can leave out individual monitor tools,
disk controllers and CP/M services. The largest saving from one switch at
`f37047b` came from turning off standalone BDOS, at 19,270 bytes of flash and
981 of static SRAM.

Many of these switches were renamed or merged on December 22. See
[feature selection] for the current names and defaults. The [full plan] has the
complete proposal and test matrix.

## Outcome

- Commits `8d1548d`, `71f5110` and `d250c87` made monitor tools, disk
  controllers and BDOS features selectable.
- `2eeb9f1` moved the font and AltairZ80 bootstrap to the SD card.
- `15b8a08` replaced the CP/NET packet service with a shared BDOS handler, so
  the proposed packet switch was no longer needed.
- X/YMODEM later became opt-in (`4e01bf1`), and CP/NET no longer needs
  standalone BDOS (`989233f`).
- `74b51b6` folded the fine-grained CP/M switches into their parent services.
  Commit `db2beb6` made the search path independent of BDOS.

Use the [reduced build checks] when changing a switch.

### Decisions

- **One environment.** All switches are overrides of `rev6`, with shared
  defaults for the AVR and host builds.
- **The same guest interface in every build.** Ports, mailbox layouts and
  function numbers don't change. A disabled operation returns an error through
  its usual entry point.
- **One switch for CP/M 3.** The two proposed switches were combined. The
  requester discovers the mode through the drive label query, which saved 13
  bytes in each resident requester.
- **Keep the host-test-only DMA commands.** Removing all five saved only 162
  bytes, and they remained part of the native guest API. See the
  [audit](#dma-caller-audit).

### Deferred and retired options

- **Smaller directory buffer, deferred.** Moving the 128-byte result to the
  stack saved 130 bytes of static SRAM in the prototype. Later [stack
  measurements] found 9,374–11,596 bytes free on stock Rev 6, so revisit this
  only if static SRAM gets tight. Check peak stack use, Search Next, extent
  limits and ZXD modification stamps.
- **`DEBUG_BENCHMARK`, retired.** The [diagnostic build] already had a
  benchmark option.

## Original proposal

Let builders omit CP/M services and monitor tools while keeping one
implementation of sequential record I/O. Each switch would guard a command or
protocol handler together with its aliases, help, persistent state and buffers.

The names below are provisional. Savings are relative to a linked Rev 6 build
with 97,294 bytes of flash and 4,397 of static SRAM. Rows marked † used an
earlier 101,316 / 4,480 build.

### CP/M options

| Proposed switch | Flash / static SRAM saved | Prototype details |
| --- | ---: | --- |
| `CPNET_EXACT_LENGTH` | 622 / 0 | Return zero for the last-record byte count. Reject a function 30 byte-count update before changing attributes or length. CP/M 3 copies could pad binary files or fail. |
| `CPNET_FULL_DIRECTORY` | 472 / 0 | Reject a `BFh` search as an invalid FCB and close the cursor. Keep the `3Fh` all-user form and report the reduced mode through function 101. |
| `CPM_WILDCARD_MUTATIONS` | 422 / 0 | Reject patterns in either rename operand on both CP/M interfaces. |
| `BDOS_SUBMIT_SCAN` | 204 / 0 | Keep flush and error handling on full and selective reset. |
| `BDOS_FULL_DIRECTORY` | 158 / 130 | Move the 128-byte result to the stack. Return each match in slot zero, mark the other slots deleted and preserve extent order. |
| `BDOS_CLOCK_SET` | 154 / 0 | Return `FFh` through the existing ZSDOS clock vector. |
| `CPM_EDITABLE_PATH` | 1,350 / 158 † | The measured build included a fixed fallback path. |
| `BDOS_INITIAL_USER_COMMAND` | 204 / 0 † | All users shared the drive’s FAT directory. |
| `CPNET_PACKETS` | 4,628 / 299 † | Keep standalone access to exports B–H while omitting the packet server, its storage and network tracing. |

### Monitor experiments

Each experiment used the † baseline.

| Experiment | Flash bytes saved | Static SRAM change in bytes |
| --- | ---: | ---: |
| Omit disassembly | 3,674 | 0 |
| Omit X/YMODEM | 2,892 | −8 |
| Omit Intel HEX | 2,582 | 0 |
| Compact help | 1,464 | 0 |
| Omit AVR-side TMS9918 support | 4,344 | −30 |
| Pack the font in flash | 684 | 0 |
| Load the font from the SD card | 2,062 | +10 |

### Other measurements

- Showing modification times in ZXD added 118 flash and 4 static SRAM bytes.
  Function 103 added 424 flash bytes for COPY and LBREXT.
- On the † baseline, linker relaxation saved 854 flash bytes, shared call
  prologues saved 5,484 and both together saved 6,442. The [compiler flag
  comparison] covers that work.
- The proposal kept compact FCB writeback and the two-file cache. See the
  [shared handler measurements].

## DMA caller audit

The audit counted 40 opcodes in the packet-based firmware, including direct
assembly calls as well as library calls.

| Bundled callers | Opcodes (hex) |
| --- | --- |
| RomWBW, standalone BDOS or shipped examples (20) | Disk `00–03`, system `10–13`, timer `16–17`, RTC/NVRAM `20–23`, FAT open/close/read `30–32`, BDOS `50`, CP/NET send/receive `C0–C1` |
| Guest tests only (15) | Floppy image info `04`, channel configuration/info `18–19`, IOX read `24`, FAT write/seek `33–34`, stat/directory operations `37–3D`, current directory `3F`, free space `41` |
| Host tests only (5) | IOX write `25`, FAT truncate `35`, sync `36`, change directory `3E`, change attributes `40` |

These savings are for omitting one host-test-only command at a time from a
build of 96,138 flash and 4,387 static SRAM bytes. Removing all five saved
**162 flash bytes and 2 static SRAM bytes**.

| Opcode | Flash saved | Static SRAM saved | Guest operation lost |
| --- | ---: | ---: | --- |
| `25` | 22 | 2 | Write an IOX chip register directly. The IOX example uses a byte channel. |
| `35` | 16 | 0 | Truncate a native FAT handle at its current position. |
| `36` | 32 | 0 | Flush a native FAT handle and keep it open. The file byte channel also supports flushing its bound handle. |
| `3E` | 28 | 0 | Change the current FAT directory through DMA. |
| `40` | 34 | 0 | Change FAT attributes through the native API. |

Test-only callers include useful public operations such as writing files,
listing directories and binding a byte channel to a FAT handle. Keep those uses
in mind before adding a switch.

## Outcome at f37047b

- **BDOS off** removed the CP/M file slots and directory cursor. Opcode `50h`
  reported the service unavailable even on discovery. Native FAT handles still
  checked for conflicts with each other and mounted images.
- **CP/NET off** freed eight 40-byte export paths. Both packaged requesters
  detected the missing service before mapping a drive.
- **Search path off** freed four directory buffers.
- **Altair off** removed the sector cache and the default 88-2SIO aliases.
- **RomWBW off** removed a 512-byte stack buffer. Disk initialization returned
  an empty unit mask and block requests reported no media.
- **Font and bootstrap on the card** used a 64-byte stack buffer for each load.
  Errors appeared on the serial console, and a failed bootstrap returned to the
  monitor.

### Rev 6 size

The switches and SD files together took stock from 90,830 to 88,834 bytes of
flash (−1,996) with no change in static SRAM. That includes 20 bytes added in
review to reject boot sectors with fewer than 128 payload bytes.

Deltas compare each build with stock at `f37047b`, which included X/YMODEM.

| Overrides | Flash bytes | Static SRAM bytes | Flash / SRAM delta |
| --- | ---: | ---: | ---: |
| None (stock) | 88,834 | 3,934 | 0 / 0 |
| `FEAT_BDOS_FAT=0` | 69,564 | 2,953 | −19,270 / −981 |
| `FEAT_CPNET_FAT=0` | 84,780 | 3,611 | −4,054 / −323 |
| `FEAT_CPNET_FAT_CPM3=0` | 87,972 | 3,933 | −862 / −1 |
| `FEAT_SIMH_FLOPPY=0` | 85,782 | 3,762 | −3,052 / −172 |
| `FEAT_ROMWBW=0` | 87,130 | 3,870 | −1,704 / −64 |
| `FEAT_BDOS_FAT_WILDCARD_MUTATIONS=0` | 88,530 | 3,934 | −304 / 0 |
| `FEAT_BDOS_FAT_SUBMIT_SCAN=0` | 88,682 | 3,934 | −152 / 0 |
| `FEAT_BDOS_FAT_CLOCK_SET=0` | 88,690 | 3,934 | −144 / 0 |
| `FEAT_BDOS_FAT_FILE_STAMP_WRITE=0` | 88,216 | 3,934 | −618 / 0 |
| `FEAT_BDOS_FAT_PATH=0` | 87,368 | 3,769 | −1,466 / −165 |
| `FEAT_BDOS_FAT_INITIAL_USER=0` | 88,630 | 3,934 | −204 / 0 |
| `FEAT_DISASM=0` | 85,156 | 3,934 | −3,678 / 0 |
| `FEAT_XYMODEM=0` | 85,784 | 3,926 | −3,050 / −8 |
| `FEAT_INTEL_HEX=0` | 86,252 | 3,934 | −2,582 / 0 |
| `FEAT_HELP_DESCRIPTIONS=0` | 87,392 | 3,934 | −1,442 / 0 |
| `FEAT_TMS9918=0` | 86,402 | 3,904 | −2,432 / −30 |
| `DEBUG_BDOS=1` | 89,870 | 3,935 | +1,036 / +1 |
| BDOS, Altair and RomWBW off | 63,668 | 2,421 | −25,166 / −1,513 |
| BDOS and Altair off | 66,528 | 2,781 | −22,306 / −1,153 |
| Six BDOS subfeatures and five monitor switches off | 72,886 | 3,731 | −15,948 / −203 |

[Sizes when each flag was introduced] compare each switch with the build just
before it. All columns are total bytes. `added_*` is the build with the new
switch and its feature still on. With its feature left on, no switch added more
than 12 bytes. The later stock figures also include [numbered RomWBW disk
images].

### Historical packet tracing

The packet-based firmware had separate flags for `bdosdbg` (`DEBUG_BDOS`) and
`netdbg` (`DEBUG_CPNET`). Making both optional saved 1,328 flash and 2 static
SRAM bytes. The shared handler later replaced packet headers with transaction,
FCB and directory-entry dumps for both guests, and retired `DEBUG_CPNET` and
`netdbg`. These sizes follow a later file and interface review.

| Trace support compiled in | Flash bytes | Static SRAM bytes |
| --- | ---: | ---: |
| Neither (stock) | 94,784 | 4,381 |
| BDOS | 95,808 | 4,382 |
| CP/NET | 95,086 | 4,382 |
| Both | 96,108 | 4,383 |

## Verification at handoff

- The host suite, both dependency error checks and seven Doxygen audit profiles
  passed. The eight guest-feature combinations matched the former preset images
  byte for byte after the flags were renamed.
- Both assemblers staged identical card files. The font and bootstrap matched
  the C arrays they replaced.
- Host tests covered missing and short font and bootstrap files, a truncated
  boot sector and reloading changed glyphs.
- In emulation, the same packaged disk passed CP/M 2.2 and CP/M 3 PIP round
  trips, RDATE and standalone record tests with the CP/M 3 extensions on and
  off.

| CP/M 3 check | Stock | `FEAT_CPNET_FAT_CPM3=0` |
| --- | --- | --- |
| Drive label query | 1 | 0 |
| Last-record byte count on opening a 129-byte file | 1 | 0 |
| Update the last-record byte count | Accepted | Rejected |

[feature selection]: ../../../../guides/custom-firmware.md#select-firmware-features
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/firmware-feature-flags.md
[reduced build checks]: ../../../hardware-validation.md#reduced-feature-builds
[stack measurements]: zmodem-stack-use.md
[diagnostic build]: ../../../measuring-performance.md#time-bus-operations
[compiler flag comparison]: avr-compiler-flags.md
[shared handler measurements]: ../guest-software-and-storage/romwbw-fat-drives.md#shared-avr-implementation
[Sizes when each flag was introduced]: firmware-feature-flags/introduction-sizes.csv
[numbered RomWBW disk images]: ../guest-software-and-storage/romwbw-fat-drives.md#numbered-romwbw-disk-images
