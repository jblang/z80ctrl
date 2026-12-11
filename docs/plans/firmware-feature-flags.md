# Firmware feature flags

Rev 6 ships one stock image. `FEAT_*` switches control end-user features and
default on when their parent service and hardware are available. This includes
monitor debugging tools such as the disassembler and opcode watches.
`DEBUG_*` switches expose diagnostics for firmware developers and default
off. Both are numeric build settings in the same `rev6` environment.
[Build settings and overrides](../guides/developer.md#select-firmware-features) · [Flag definitions](../../firmware/lib/emulation/emulation_config.h)

## Guest services and diagnostics

The three FAT guest flags form a dependency chain. CP/NET defaults to the
BDOS setting, and the CP/M 3 extensions default to the CP/NET setting.
Setting a parent to zero also disables its dependents. Explicitly enabling a
child with its parent disabled produces a build error.
Altair and RomWBW can each be selected independently. Every combination
keeps the native FAT interface and the primary serial console.

| Override | What changes for the guest or monitor |
| --- | --- |
| `FEAT_BDOS_FAT=0` | Removes standalone COM launch, the utility path, CP/M file slots and directory cursor. BDOS opcode `50h` returns unavailable, including on discovery. Native FAT handles still check for conflicts with one another and with mounted images. |
| `FEAT_CPNET_FAT=0` | Removes the export commands and eight 40-byte export paths. The packaged RomWBW requesters detect the unavailable service before mapping a drive. Standalone BDOS still serves the launch directory on A: and searches the utility path. |
| `FEAT_CPNET_FAT_CPM3=0` | Exports keep ordinary searches, record I/O and network time. Exact-length operations, truncation and labeled full-directory searches are omitted. The same packaged requester discovers the label mode from firmware. |
| `FEAT_SIMH_FLOPPY=0` | Removes the 88-DISK registers and sector cache, SIMH bootstrap, monitor `boot` command and default 88-2SIO aliases. RomWBW can still mount and discover its 512-byte images. |
| `FEAT_ROMWBW=0` | Removes the RomWBW launcher, numbered-image scan and 512-byte block transfers, including their 512-byte stack buffer. Disk initialization returns an empty unit mask and block requests report no media. Altair can still use image slots for 137-byte sectors. |
| `DEBUG_BDOS=1` | Adds `bdosdbg` to trace shared BDOS transactions, file control blocks and directory entries. Requires `FEAT_BDOS_FAT`. Tracing starts off until the operator runs `bdosdbg on`. |

With both image controllers disabled, the eight slots and monitor mount
commands also disappear. Native programs can open an image as a FAT file
and seek to the bytes they need. The dependency on a controller therefore
applies only to its block or sector interface.
[DMA reference](../reference/dma-and-byte-io.md)

## Monitor and CP/M features

The six `FEAT_BDOS_FAT_*` switches refine the FAT-backed BDOS service.
Each defaults to its parent’s setting. The monitor switches can be selected
independently.

| Set to zero | Effect |
| --- | --- |
| `FEAT_DISASM` | Opcode watches print the fetched address and byte. The monitor omits `disasm` and keeps breaks, watches and stepping. |
| `FEAT_XYMODEM` | Omits serial file transfers through `xmrx` and `xmtx`. |
| `FEAT_INTEL_HEX` | Omits Intel HEX input and output. Binary load and save still work. |
| `FEAT_HELP_DESCRIPTIONS` | Lists names and operands in `help`. Dispatch, usage checks and hidden aliases retain their behavior. |
| `FEAT_TMS9918` | Omits AVR-side video detection, port observers, initialization and monitor commands. A video build also needs a board port configured with `TMS_BASE`. |
| `FEAT_BDOS_FAT_WILDCARD_MUTATIONS` | Rejects rename patterns in either name and wildcard attribute changes before changing files. Wildcard listing and deletion still work. |
| `FEAT_BDOS_FAT_SUBMIT_SCAN` | Standalone reset flushes and reports failures as usual. A successful reset returns zero, so a command processor loses the indication of pending submit files. |
| `FEAT_BDOS_FAT_CLOCK_SET` | Standalone ZSDOS function 99 returns unsupported. Clock reads, FAT timestamps and the monitor clock remain available. |
| `FEAT_BDOS_FAT_FILE_STAMP_WRITE` | Standalone function 103 returns unsupported. COPY and LBREXT lose modification-time preservation. ZXD can still read timestamps in directory listings. |
| `FEAT_BDOS_FAT_PATH` | Omits `path`, its four directory buffers, and utility searches for COMs and support files. Explicit drives and local opens remain available. |
| `FEAT_BDOS_FAT_INITIAL_USER` | Omits `cpmuser`. A standalone COM starts with user zero and can select another user itself. |

### SD-card assets

The card package supplies `/FONT.BIN` and `/SIMHBOOT.BIN`. Each text or tile
initialization reloads all 2,048 glyph bytes. Bitmap, multicolor and blank
modes skip the font. A SIMH boot loads the 256-byte bootstrap at `FF00h`.
A missing, unreadable or incorrectly sized file reports an error on the
serial console. SIMH boot returns to the monitor before running the guest.
Both paths share a 64-byte stack buffer per load and a local FatFs handle.
[Card installation](../guides/firmware-installation.md#build-and-upload-on-rev-6)

## Rev 6 size

Before these monitor and CP/M switches and the SD assets, stock used
**90,830 flash bytes and 3,934 static SRAM bytes**. With all end-user
features enabled and firmware diagnostics off, stock now uses **88,834 /
3,934 bytes** (−1,996 flash, 0 static SRAM). Both links used the same
toolchain and hardware settings. Deltas below compare each actual build
against the new stock image. Static SRAM excludes stack and heap.

At the start of final review the same stock build used 88,814 flash and
3,934 static SRAM bytes. Rejecting a boot sector with fewer than 128 payload
bytes added 20 flash bytes and zero static SRAM bytes.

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
| All eleven monitor and CP/M switches above off | 72,886 | 3,731 | −15,948 / −203 |

### Size when each flag was introduced

These earlier builds isolate the cost of adding each switch and the saving
from turning it off at that point. Both numbers in each cell are bytes of
flash / static SRAM. Each row compares builds at the same stage. The
current table above includes the subsequent disk-discovery change.
[Numbered RomWBW disk images](guest-service-cleanup.md#numbered-romwbw-disk-images)

| Switch introduced | Starting build | Same features after change | New switch off | Off versus starting build |
| --- | ---: | ---: | ---: | ---: |
| CP/M 3 extensions | 91,620 / 3,936 | 91,632 / 3,936 | 90,772 / 3,935 | −848 / −1 |
| CP/NET exports | 91,632 / 3,936 | 91,620 / 3,936 | 87,588 / 3,613 | −4,044 / −323 |
| Standalone BDOS | 91,620 / 3,936 | 91,582 / 3,936 | 72,224 / 2,955 | −19,396 / −981 |
| Altair | 91,582 / 3,936 | 91,582 / 3,936 | 88,536 / 3,764 | −3,046 / −172 |
| Altair with BDOS off | 72,224 / 2,955 | 72,224 / 2,955 | 69,246 / 2,783 | −2,978 / −172 |
| RomWBW | 91,582 / 3,936 | 91,574 / 3,936 | 89,126 / 3,870 | −2,456 / −66 |
| RomWBW with BDOS and Altair off | 69,246 / 2,783 | 69,242 / 2,783 | 65,508 / 2,421 | −3,738 / −362 |

Moving the label query into firmware for the CP/M 3 switch also reduced each
packaged resident requester by 13 bytes. When CP/NET became optional, the
record-sized build used 90,758 / 3,935 bytes. After the BDOS switch it used
90,720 / 3,935, and the standalone-only BDOS configuration used 87,550 /
3,613. Turning BDOS off in the latter saved another 15,326 flash and 658
static SRAM bytes. Removing the separate block-DMA override changed neither
flash nor static SRAM in the stock, RomWBW-disabled and native-only builds.

### Historical packet tracing

The packet-based firmware had separate flags for `bdosdbg` (`DEBUG_BDOS`)
and `netdbg` (`DEBUG_CPNET`). Making both optional took stock from 96,162
flash / 4,383 static SRAM bytes to 94,834 / 4,381 (−1,328 / −2).
The following comparison was measured after the subsequent file and
interface review. The shared BDOS handler now traces both guests through
`DEBUG_BDOS`. Removing the packet server retired `DEBUG_CPNET` and `netdbg`.

| Trace support compiled in | Flash bytes | Static SRAM bytes |
| --- | ---: | ---: |
| Neither (stock) | 94,784 | 4,381 |
| BDOS | 95,808 | 4,382 |
| CP/NET | 95,086 | 4,382 |
| Both | 96,108 | 4,383 |

## Proposed flags

| Proposed flag | Default | Work needed before enabling configuration |
| --- | --- | --- |
| `FEAT_BDOS_FAT_FULL_DIRECTORY` | On | The earlier prototype returned a single matching file in slot zero and saved 158 flash and 130 static SRAM bytes by moving a sector to the stack. The current standalone directory sector includes modification stamps used by ZXD. Specify what a reduced sector returns and test ZXD, Search Next, extent limits and peak stack use. CP/M 3 labeled searches already have a separate switch. |
| `DEBUG_BENCHMARK` | Off | Proposed name for the legacy `BENCHMARK` developer command. The existing handler uses the retired timer API and fails to compile when enabled. Port the timing code and verify its readings on a board before exposing it as a supported flag. |

The SD-card font replaces the earlier packed-font and embedded-font proposals.

### AVR compiler and linker settings

On the 101,316-byte baseline, linker relaxation saved 854 flash bytes,
shared call prologues saved 5,484 and the combined link saved 6,442. On
the 92,472-byte shared BDOS build, the combined link used 87,364 flash
bytes (−5,108) with static SRAM at 3,949 bytes in both builds. Stock
retains its existing flags. Measure record-loop throughput on a Rev 6
before adopting a setting that changes call overhead.

## Verification and remaining work

Both guest assemblers staged identical card files. The packaged font and
bootstrap match the retired C arrays byte for byte. The host tests check
changed glyphs on repeated text and tile initialization, zero font opens in
the other modes, boot placement at FF00h, and missing and short assets, and a truncated boot-sector payload.

Before moving the assets, the eight guest-feature selections reproduced the former preset firmware
images byte for byte, including after the feature flags were renamed.
Making the trace default explicit also reproduced the starting stock image
byte for byte (90,830 flash / 3,934 static SRAM, change 0 / 0).
The host suite, both dependency error checks and seven Doxygen audit profiles
passed. In emulation the same packaged disk passed CP/M 2.2 and CP/M 3 PIP
round trips, RDATE and standalone record tests with the CP/M 3 extensions on
and off. The drive label query returned 1 with extensions and 0 without
them. An exact-length open on a 129-byte file gave the same two results.
Only the full build accepted the last-record byte-count update.

For any new flag, build stock, the single change and combinations that
share its code. Record linked flash and static SRAM and check the map for
removed handlers, strings and buffers. Run the affected mocks and the same
packaged guests with the flag on and off. Check discovery, failure before
mutation, and interactions with file handles and mounted images.
[Host and guest tests](../guides/developer.md#run-the-host-tests)

Board comparisons remain open. Use the same Rev 6, card and Z80 clock for
stock and reduced builds. Exercise enabled functions with BDOSTEST, CPNTEST,
ZXD and stock PIP. Compare contents across a 130-record alternating copy and
time it through final close. The warm loop should add no FAT opens, directory
reads, metadata lookups or syncs. On a board with video, replace the font between text and tile
initializations and verify that the changed glyphs appear. Boot a SIMH
disk with the packaged bootstrap.
[Hardware checklist](../guides/developer.md#validate-on-hardware)

Investigate additional end-user feature flags and firmware developer debug flags in a separate follow-up.
