# Guest service cleanup

The packet-based integration had two paths from the Z80 to the same FAT
files. This round kept the packaged NDOS drive routing and moved CP/NET
framing into SNIOS, the resident Z80 driver. Standalone ZSDOS and both
RomWBW requesters now use the same AVR BDOS handler. A mapped read takes
one BDOS DMA submission per 128-byte record. Reads from a local image
follow the usual CP/M disk path. [Guest service enhancements](guest-service-enhancements.md)

## From a mapped drive to the FAT directory

The monitor exports a directory, for example with `share C /SHARE`.
CPNETLDR on CP/M 2.2 or NDOS3 on CP/M 3 installs the matching requester.
On either slice, the stock `NETWORK K:=C:[0]` command records the mapping
in NDOS. When an application reads K, NDOS
routes the request to SNIOS. When it reads a local drive, NDOS passes the
call to local BDOS. [CP/NET setup](../guides/cpnet.md)

ZSDOS and SNIOS submit opcode `50h` with the drive, user, operand and data
address in the 12-byte mailbox at `FEF0h`. The AVR resolves the drive,
performs FAT I/O, advances the file control block (FCB) and reports status.
Standalone A names the launch directory and supports utility-path lookup. Outside a standalone
launch, A names export A and opens stay within the selected export. The
shared service replaces AVR packet send and receive (`C0h` and `C1h`).
Install the firmware, revision-05h ZSDOS runtime, ROM and matching combo
image together. [Shared BDOS interface](../reference/dma-and-byte-io.md#shared-bdos-service-0x50)

| Guest responsibility | Why it belongs there |
| --- | --- |
| Drive assignment | NDOS decides whether a CALL 5 operation goes to the local BDOS or an export. Its resident table holds K → server 0, drive C. NETWORK changes this table. A local-only copy issues no export record requests. |
| Operation numbers and arguments | The same number can mean different things to the two operating systems. ZSDOS 99 means set the six-byte calendar. CP/NET 99 means truncate a file. The guests select distinct wire operations. Sequential read, write and most file calls use their BDOS numbers directly. |
| Send and receive | NDOS calls SNDMSG and later RCVMSG, sometimes with different addresses. SNIOS checks the header and payload bounds, keeps one reply, echoes the function, fills in the node IDs and length, and copies it to the receive destination. The largest reply is 170 bytes for the header, status, 36-byte FCB and one 128-byte record. Each mapped record needs one AVR submission. |
| Directory results | The AVR scans FAT once. ZSDOS needs a sector with a timestamp slot. NDOS accepts a single entry for ordinary searches and needs a label, sectors and slot numbers for a full CP/M 3 search. The shared service returns a slot and byte count. SNIOS uses the count as the reply size. |
| Drive metadata and protection | SNIOS supplies fixed geometry and holds the temporary read-only mask. The AVR validates the export, combines the mask with monitor policy, enforces writes and reports flush failures. |
| Clock and successful no-ops | RDATE needs a five-byte clock reply from function 105. Login, logoff, password settings, drive reservation and record locks succeed locally. Locks echo the FCB because NDOS copies it back. The file-date query echoes an FCB with empty stamps. Other unrelated commands receive a zero status. |

[Resident driver](https://github.com/jblang/RomWBW/blob/63e655c268066c95edfd38fc4c713f67d316aa43/Source/CPNET/z80ctrl/snios.asm) · [Shared handler](../../firmware/lib/emulation/bdos.c)

## Shared AVR implementation

Standalone BDOS and CP/NET now share the two-file cache, record-transfer
code and one directory cursor. BDOS keeps the drive number for selective
reset. The cursor owns the search user, status and reply format and returns
an entry or sector with its slot and length. CP/M 3 can reuse a sector
already in DMA. Record calls derive direction and positioning from opcode
flags. Metadata calls avoid the 128-byte stack buffer. BDOS checks drive
protection before any mutation, including exact-length updates.

The monitor keeps eight export paths and a read-only bitmap. Its path
parser became the general FatFs utility `resolve_absolute`, which resolves a
relative name against the current directory into a caller-sized buffer.
The resolver collapses repeated separators and handles `.` and `..` before
storing the export. A guest still looks up a drive directly in the table.

Earlier experiments saved 174 flash bytes by dropping fast relog, 104 by
simplifying partial close and 218 by dropping lock-ID and file-existence
checks together. Drives are treated as removable, files reopen after a
partial close and SNIOS acknowledges locks locally. Writing back the full
FCB tail once saved 364 flash bytes but increased guest-bus traffic on
ordinary record transfers. The shared handler keeps compact FCB writeback.

## Numbered RomWBW disk images

The AVR disk driver now discovers RomWBW images by filename. Disk initialization
scans `/ROMWBW/HD0.IMG` through `HD7.IMG` and uses the digit as the unit.
A rescan refreshes automatic mounts, skips gaps and preserves manual mounts.
FAT’s read-only attribute protects an image. This retires `DISKS.CFG` and
its line and file buffers on the initialization stack. Stock saved 744 flash
and 2 static SRAM bytes. With Altair off the change was 88,532 → 87,640
flash and 3,764 → 3,762 static SRAM (−892 / −2). With RomWBW off both links
used 89,126 / 3,870 bytes. [SD card layout and migration](../guides/romwbw.md#prepare-the-sd-card)

## Rev 6 and Z80 size

The starting stock image at `65cdd93` used 94,786 flash bytes and 4,376
static SRAM bytes. The table distinguishes shared-service changes from later
feature-selection and disk-discovery changes. All rows include the same
stock guest services with tracing off. Deltas are from the preceding row.

| Change | Flash bytes | Flash delta | Static SRAM bytes | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Packet baseline | 94,786 | — | 4,376 | — |
| First shared BDOS service | 93,292 | −1,494 | 3,968 | −408 |
| Share the filename mask, simplify export state and revise AVR function boundaries | 92,472 | −820 | 3,949 | −19 |
| Share the offset, cache lookup and FCB update for reads and writes | 92,296 | −176 | 3,949 | 0 |
| Keep search user, status and format in the cursor | 92,072 | −224 | 3,946 | −3 |
| Share drive selection and use a protection bitmap | 91,966 | −106 | 3,939 | −7 |
| Split record and metadata dispatch and centralize protection checks | 91,964 | −2 | 3,939 | 0 |
| Derive extent fields from the last occupied record | 91,784 | −180 | 3,936 | −3 |
| Simplify monitor export path parsing, errors and listing | 91,636 | −148 | 3,936 | 0 |
| Share `resolve_absolute` | 91,620 | −16 | 3,936 | 0 |
| Stock after all five build switches | 91,574 | −46 | 3,936 | 0 |
| Replace RomWBW image configuration parser with numbered discovery | 90,830 | −744 | 3,934 | −2 |

The shared-service work through `resolve_absolute` saved **3,166 flash and
440 static SRAM bytes**. Through numbered disk discovery, stock saved
**3,956 flash and 442 static SRAM bytes**. The subsequent monitor options,
SD-card assets and boot check brought stock to **88,834 / 3,934 bytes**,
a total saving of **5,952 flash and 442 static SRAM bytes** from `65cdd93`. Retiring the AVR packet buffer and second FAT
directory cursor accounts for much of the SRAM reduction. One record is
staged on the AVR stack. Peak stack use still needs measurement.
[Feature selection and sizes](firmware-feature-flags.md#rev-6-size)

| Z80 component | Packet baseline | Current | Change |
| --- | ---: | ---: | ---: |
| CP/M 2.2 resident SNIOS | 402 B | 1,236 B | +834 B |
| CP/M 3 resident NDOS3 extension including SNIOS | 2,984 B | 3,818 B | +834 B |
| Standalone ZSDOS runtime on disk | 3,645 B | 3,645 B | 0 B |

The SPR and RSX headers give resident sizes before disk padding. The CP/M 2.2
loader reserves five 256-byte pages for SNIOS, up from two. SNIOS occupies Z80 RAM and consumes no AVR flash.

### What removing a DMA entry point saves

An experimental link disconnected opcode `50h` in the 91,620-byte image.
It used **78,480 flash bytes and 3,928 static SRAM bytes**. The difference
of **13,140 flash bytes**
measures code the linker could discard once every guest lost access to the
shared service. This experiment includes file and clock operations used by
standalone ZSDOS as well as RomWBW.
FatFs, native file DMA, disk images and the monitor all have independent
callers.

The earlier ELF attributed about 20.3 kB of linked symbols to monitor
source files, 14.6 kB to the FatFs module and 7.5 kB to disassembly, Intel
HEX and X/YMODEM combined. Those decimal figures count identifiable symbols
under their final owner after link-time inlining. They describe where code
and data landed. Removing a module can give a different saving because of
shared callers and compiler decisions.

## DMA caller audit

Of the 38 remaining DMA opcodes, RomWBW, the standalone runtime or shipped
examples use 18. Fifteen more have bundled guest regression callers. Five
have host tests as their only in-tree callers. External guest binaries may
use any documented opcode. This inventory counts calls by opcode, including
RomWBW assembly that bypasses the native guest wrappers. For example,
RomWBW uses disk init, disk write and RTC set even though no bundled program
calls the corresponding `z8c_disk_init`, `z8c_disk_write` or `z8c_rtc_set`
wrapper.

| Bundled callers | Opcodes (hex) |
| --- | --- |
| RomWBW, standalone BDOS or shipped examples | Disk `00–03`, system `10–13`, timer `16–17`, RTC/NVRAM `20–23`, FAT open/close/read `30–32`, BDOS `50` |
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

The savings cover only the guest entry points. Bundled tests also exercise
public operations such as writing files, enumerating directories and
binding a byte channel to a FAT handle. [DMA reference](../reference/dma-and-byte-io.md) ·
[Guest calls](../reference/guest-assembly.md)

## Verification and remaining work

- Built the Rev 6 firmware, both guest assembler variants, the RomWBW ROM,
  client archives and combo image. The two assemblers produced byte-identical
  native guest artifacts. A SNIOS source change replaced both packaged
  requesters in an incremental image build.
- Host tests checked gaps, manual mount precedence, read-only images and rescans
  after renames. The packaged HBIOS driver discovered slots 0 and 7 with
  the intervening slots empty. Four reads through the firmware
  matched the corresponding sectors of the packaged combo disk.
- Extracted the clients and stock PIP from the installed combo image. A Z80
  emulator ran them against the production BDOS handler and image-backed
  FatFs. CP/M 2.2 and 3 each copied a 16,640-byte binary from K to A and
  back with a byte-for-byte match. A direct mapped read issued one request
  per record and one for EOF. Local-only copies issued zero mapped record
  requests. The harness supplied local BIOS/BDOS services and one memory bank.
- The 2.2 loader installed from a fresh start. After warm boot, the actual
  CCP listed the test file with `DIR K:`. A repeated mapping, an occupied
  letter and a missing export preserved the original assignment. The CP/M 3
  requester initialized and mapped K through its packaged RSX.
- The packaged standalone runtime booted with user 15, created a file on
  launch drive A and read 130 records plus EOF from export C. The host suite
  also covered read-only errors, failed flush and retry, a 129-byte file
  across remount and the clock with and without an RTC.
- **Exact length depends on the application.** The packaged CP/M 3 requester
  returned a last-record byte count of 1 for a 129-byte file and accepted an
  exact-length update through function 30. Stock PIP opened with CR=0 and
  set the destination byte count to zero. Its copies of 0, 128 and 129 bytes
  occupied 0, 128 and 256 bytes respectively. Inferring the source length
  from trailing 1Ah bytes would corrupt valid binaries.
  [Digital Research BDOS function 15](https://www.bitsavers.org/pdf/digitalResearch/cpm_plus/CPM_Plus_Programmers_Guide_Jan83.pdf#page=86)

On a Rev 6, boot the packaged `HD0.IMG` from disposable media. Verify
bank switching and warm boot under CP/M 3, read the physical RTC with
RDATE, and time sustained PIP transfers in both directions with the same
card and clock as the packet baseline.
[Hardware checklist](../guides/developer.md#validate-on-hardware)
