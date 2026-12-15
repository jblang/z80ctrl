# Firmware feature flags

The [firmware installation guide](../../guides/firmware-installation.md#select-firmware-features)
lists the supported switches, defaults and build commands. The
[implementation outcome](#outcome-at-f37047b) and [Rev 6 sizes](#rev-6-size)
at `f37047b` predate the current ACIA, IOX and DMA interfaces.

## Compare stock and reduced builds on Rev 6

Start with a stock Rev 6 build so you have something to measure each
switch against. Try each override on its own, then try combinations
where two features use some of the same code. Keep the toolchain and
board settings the same. Record the flags and the linked flash and
static SRAM totals in bytes. For each reduced build, look in the link
map to see whether any handlers, strings or buffers for the features
you disabled are still there.

1. Use the [board fixtures](guest-service-board-tests.md#prepare-the-board-and-disposable-card)
   with the same board, card, Z80 clock and packaged guests. Run stock first,
   then repeat with `FEAT_CPNET_FAT_CPM3=0`. Compare the label query, file
   operations and RDATE with the [earlier emulator results](#verification-at-handoff).
   Verify that rejected updates leave the file intact.
2. Run BDOSTEST, CPNTEST, ZXD and stock PIP where supported. Compare the
   130-record copies byte for byte and time both directions through final
   close. Check the [warm copy test](../firmware-architecture.md#follow-a-cpm-file-copy)
   for extra filesystem operations and measure peak stack use during transfers.
3. Repeat the [bootstrap and video checks](guest-service-board-tests.md#boot-media-monitor-and-video)
   for builds that change either feature. Record equipment-dependent skips.

## Decide which additional flags justify their cost

| Proposed flag | Default | Work needed before enabling configuration |
| --- | --- | --- |
| `FEAT_BDOS_FAT_FULL_DIRECTORY` | On | Revisit the [standalone directory prototype](#cpm-options). Check that ZXD can still read modification stamps. Test Search Next, extent limits and peak stack use. |
| `DEBUG_BENCHMARK` | Off | Proposed name for the legacy `BENCHMARK` developer command. The existing handler uses the retired timer API and fails to compile when enabled. Port the timing code and verify its readings on a board before exposing it as a supported flag. |

## Original proposal

The proposal aimed to let builders omit CP/M services and monitor tools
while keeping one implementation of sequential record I/O. It called for
shared AVR and host defaults, numeric overrides in a custom PlatformIO
environment and separate changes for CP/M, monitor tools and FatFs.

Each switch would guard the command or protocol handler together with its
aliases, help strings, persistent state and buffers. Guests would keep the
same ports, mailbox layout and function numbers across builds. Disabled
operations would return errors through their existing entry points.
[Original configuration](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/platformio.ini) · [Command table](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/src/cli_commands.h) · [Dispatch mock](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/test/cli_mock_test.c)

### CP/M options

These prototypes used provisional names and the packet-based CP/NET
interface. Savings are bytes relative to a linked Rev 6 build with 97,294
bytes of flash and 4,397 bytes of static SRAM. Rows marked † used an
earlier 101,316 / 4,480 build. A later stock build with an empty startup
path and tracing disabled used 94,786 / 4,376.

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

The proposed packet switch reserved DMA commands C0h/C1h. With packets
disabled, SEND and RECV would leave guest memory untouched. The requester
would detect the surviving FFh sentinel and report a receive error.
Tests would check buffer guards, reply lengths, capability reporting and
cursor cleanup. [Bundled requester](https://github.com/jblang/RomWBW/blob/4ac3cc131f08d57a5c80c020a02b6eab0b804abf/Source/CPNET/z80ctrl/snios.asm) · [DMA dispatch](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/lib/emulation/dma.c) · [CP/NET](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/lib/emulation/cpnet.c)

### Monitor experiments

Each experiment used the † baseline. The proposed font modes were embedded
by default, packed in flash or read from the SD card.

| Experiment | Flash bytes saved | Static SRAM change in bytes |
| --- | ---: | ---: |
| Omit disassembly | 3,674 | 0 |
| Omit X/YMODEM | 2,892 | −8 |
| Omit Intel HEX | 2,582 | 0 |
| Compact help | 1,464 | 0 |
| Omit AVR-side TMS9918 support | 4,344 | −30 |
| Pack the font in flash | 684 | 0 |
| Load the font from the SD card | 2,062 | +10 |

### Other design measurements

- Displaying modification times in ZXD added 118 flash and 4 static SRAM
  bytes. Function 103 added 424 flash bytes for COPY and LBREXT. An earlier
  read-only prototype added 1,114 flash and 8 static SRAM bytes.
- The proposal kept compact FCB writeback and the two-file cache. The
  [shared-handler measurements](complete/romwbw-fat-drives.md#shared-avr-implementation)
  cover the fast-relog, partial-close, lock-check and writeback experiments.
- On the † baseline, linker relaxation saved 854 flash bytes, shared call
  prologues saved 5,484 and the combined link saved 6,442. These were
  separate compiler experiments.

### Proposed test coverage

The original matrix included packet service with both CP/M 3 extensions
disabled, standalone exports with tracing, and each font mode. Host mocks
would exercise failed flushes, malformed requests, copied FCBs, mounted
images and write protection. Guest tests would compare both assemblers,
check exact lengths at 0, 128 and 129 bytes, save and rename a file in an
editor, and exercise both local and utility-path lookup.

### DMA caller audit

The audit counted 40 opcodes in the packet-based firmware. It included
direct assembly calls as well as guest library calls. For example, RomWBW
used disk init, disk write and RTC set directly.

| Bundled callers | Opcodes (hex) |
| --- | --- |
| RomWBW, standalone BDOS or shipped examples (20) | Disk `00–03`, system `10–13`, timer `16–17`, RTC/NVRAM `20–23`, FAT open/close/read `30–32`, BDOS `50`, CP/NET send/receive `C0–C1` |
| Guest tests only (15) | Floppy image info `04`, channel configuration/info `18–19`, IOX read `24`, FAT write/seek `33–34`, stat/directory operations `37–3D`, current directory `3F`, free space `41` |
| Host tests only (5) | IOX write `25`, FAT truncate `35`, sync `36`, change directory `3E`, change attributes `40` |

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
the guest entry points only. [DMA reference](../../reference/dma-and-byte-io.md) ·
[Guest calls](../../reference/guest-assembly.md)

## Outcome at f37047b

The implementation used one `rev6` environment. It grouped the two CP/M 3
prototypes under one switch. The packaged requester discovered the mode
through the drive label query, saving 13 bytes in each resident requester.

- Disabling BDOS removed the CP/M file slots and directory cursor. Opcode
  `50h` reported the service unavailable even on discovery. Native FAT
  handles still checked for conflicts with each other and mounted images.
- Omitting CP/NET freed eight 40-byte export paths. Both packaged requesters
  detected the missing service before mapping a drive. Omitting the utility
  path freed four directory buffers.
- Omitting Altair removed the sector cache and the default 88-2SIO aliases
  used at this revision. Omitting RomWBW eliminated a 512-byte stack buffer.
  Disk initialization then returned an empty unit mask and block requests
  reported no media.
- The font and AltairZ80 bootstrap moved to the SD card. Each load used a
  64-byte stack buffer and a local FatFs handle. Asset errors appeared on
  the serial console and a failed bootstrap returned to the monitor.

### Rev 6 size

Before the monitor and CP/M switches and SD assets, stock used 90,830
flash and 3,934 static SRAM bytes. With the same toolchain and hardware
settings, the net change was −1,996 flash and 0 static SRAM bytes. This
includes 20 flash bytes added during final review to reject boot sectors
with fewer than 128 payload bytes.

Deltas compare each linked build with the stock row at `f37047b`.
That build included X/YMODEM. Static SRAM excludes stack and heap.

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

#### Size when each flag was introduced

These earlier builds isolate the cost of adding each switch and the saving
from turning it off at that point. Both numbers in each cell are bytes of
flash / static SRAM. Each row compares builds at the same stage. The
stock comparison above includes the subsequent disk-discovery change.
[Numbered RomWBW disk images](complete/romwbw-fat-drives.md#numbered-romwbw-disk-images)

| Switch introduced | Starting build | Same features after change | New switch off | Off versus starting build |
| --- | ---: | ---: | ---: | ---: |
| CP/M 3 extensions | 91,620 / 3,936 | 91,632 / 3,936 | 90,772 / 3,935 | −848 / −1 |
| CP/NET exports | 91,632 / 3,936 | 91,620 / 3,936 | 87,588 / 3,613 | −4,044 / −323 |
| Standalone BDOS | 91,620 / 3,936 | 91,582 / 3,936 | 72,224 / 2,955 | −19,396 / −981 |
| Altair | 91,582 / 3,936 | 91,582 / 3,936 | 88,536 / 3,764 | −3,046 / −172 |
| Altair with BDOS off | 72,224 / 2,955 | 72,224 / 2,955 | 69,246 / 2,783 | −2,978 / −172 |
| RomWBW | 91,582 / 3,936 | 91,574 / 3,936 | 89,126 / 3,870 | −2,456 / −66 |
| RomWBW with BDOS and Altair off | 69,246 / 2,783 | 69,242 / 2,783 | 65,508 / 2,421 | −3,738 / −362 |

When CP/NET became optional, the record-sized build used 90,758 / 3,935
bytes. After the BDOS switch it used 90,720 / 3,935, and standalone BDOS
alone used 87,550 / 3,613. Turning BDOS off in the latter saved another 15,326 flash and 658
static SRAM bytes. Removing the separate block-DMA override changed neither
flash nor static SRAM in the stock, RomWBW-disabled and native-only builds.

#### Historical packet tracing

The packet-based firmware had separate flags for `bdosdbg` (`DEBUG_BDOS`)
and `netdbg` (`DEBUG_CPNET`). Making both optional took stock from 96,162
flash / 4,383 static SRAM bytes to 94,834 / 4,381 (−1,328 / −2).
The following comparison was measured after the subsequent file and
interface review. FatFs errors followed the guest’s BDOS error mode in
every build. The shared BDOS handler later replaced packet header tracing
with transaction, FCB and directory-entry dumps for both guests. Removing
the packet server retired `DEBUG_CPNET` and `netdbg`.

| Trace support compiled in | Flash bytes | Static SRAM bytes |
| --- | ---: | ---: |
| Neither (stock) | 94,784 | 4,381 |
| BDOS | 95,808 | 4,382 |
| CP/NET | 95,086 | 4,382 |
| Both | 96,108 | 4,383 |

### Verification at handoff

The eight guest-feature combinations reproduced the former preset images
byte for byte after the flag rename. Making the tracing default explicit
also produced an identical stock image. The host suite, both dependency
error checks and seven Doxygen audit profiles passed.

Both assemblers staged identical card files. The font and bootstrap matched
the retired C arrays byte for byte. Host tests verified that text and tile
initialization reloaded changed glyphs, other modes skipped the font and
the bootstrap loaded at `FF00h`. They also covered missing and short files
and a truncated boot-sector payload.

In emulation, the same packaged disk passed CP/M 2.2 and CP/M 3 PIP round
trips, RDATE and standalone record tests in both builds.

| CP/M 3 check | Stock | `FEAT_CPNET_FAT_CPM3=0` |
| --- | --- | --- |
| Drive label query | 1 | 0 |
| Last-record byte count on opening a 129-byte file | 1 | 0 |
| Update the last-record byte count | Accepted | Rejected |
