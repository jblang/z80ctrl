# RomWBW FAT drives

**Complete · 2026-12-12.** Commit `15b8a08` sent file requests from ZSDOS and
both RomWBW requesters through one shared BDOS service. Commit `f23d9d8`
restored the stock `NETWORK` command for mapping drives after the proposed
`FATDRV` command failed on CP/M 3.

To use it, see [Share SD card files with CP/NET]. The [full plan] has the
original prototype steps and the detailed proposal.

## Outcome

After `share C /SHARE` in the monitor and `NETWORK K:=C:[0]` in CP/M, K: reads
and writes the FAT directory. NDOS sends requests for K: to SNIOS, the resident
Z80 driver, and requests for local drives to the local BDOS. SNIOS passes each
request to the AVR as a single BDOS call. The packet send and receive opcodes,
C0h and C1h, are gone.

Through `resolve_absolute`, the shared service saved 3,166 flash and 440 static
SRAM bytes. The resident Z80 driver grew by 834 bytes.

### Decisions

| Decision | Why |
| --- | --- |
| Keep NDOS drive routing and CP/NET framing, but move framing to the Z80 | The packet version had two paths from the Z80 to the same files. One AVR handler now serves both. |
| Use stock `NETWORK`, not `FATDRV` | `FATDRV` took every nonzero CP/M 3 disk table pointer for a drive in use and refused K:. The stock command mapped it correctly. See the [CP/M 3 diagnosis][board run]. |
| Give conflicting functions their own operations | ZSDOS 99 sets the clock. CP/NET 99 truncates a file. |
| Hold one reply in SNIOS | NDOS calls SNDMSG and RCVMSG separately, sometimes with different addresses. The largest reply is 170 bytes. |
| Scan FAT once and return a slot and byte count | ZSDOS needs a sector with a timestamp slot. NDOS needs one entry, or a label, sectors and slot numbers for a full CP/M 3 search. |
| Keep temporary write protection in SNIOS and policy in the AVR | The AVR combines both, enforces them before any change and reports flush failures. |
| Acknowledge logins, locks and drive reservations locally | Drives are treated as removable and files reopen after a partial close. Locks echo the FCB because NDOS copies it back. |
| Write back only the changed FCB fields | Writing the whole tail once saved 364 flash bytes but added bus traffic to every record. |
| Find RomWBW disks by filename | `HD0.IMG` to `HD7.IMG` give the unit number and the FAT attribute gives write protection. This retired `DISKS.CFG` and its buffers. |

### Lessons

- **Replacing SNIOS alone doesn't remove packet copies.** NDOS has already
  copied the request into a packet when it calls SNDMSG. The plan was to patch
  NDOS for this reason. The final design kept NDOS's drive routing and packets,
  so that copy remains. The CP/M 3 build patches NDOS3 only to call the new
  SNIOS.
- **An exact length can be lost in the application.** The CP/M 3 requester
  returned the right last-record count for a 129-byte file, but stock `PIP`
  opened it with CR=0 and set the destination count to zero. Its copies of 0,
  128 and 129 bytes took 0, 128 and 256. Guessing the length from trailing 1Ah
  bytes would corrupt valid binaries. See [BDOS function 15].
- **Linked symbol sizes don't predict savings.** Symbols land under their
  final owner after inlining, and removed code may have other callers. Link the
  firmware without the feature to find out.

### Remaining checks at handoff

| Check | Later result |
| --- | --- |
| Banked CP/M 3, warm boot and RDATE on a board | [Passed on December 11][board run] with `NETWORK` |
| Timed copies against the packet firmware | Dropped. The [disk I/O work] took over copy timings. |
| Peak stack use | [Measured later][file service stack] for file services |

### Changes since completion

The 12-byte mailbox at FEF0h and port 07h were replaced on December 22 by the
[control interface]. The shared BDOS commands are now 50h–57h. See the [shared
BDOS service] for the current protocol.

## Original plan

Make a directory exported by the monitor available as an ordinary drive under
CP/M 2.2 and 3. A user should be able to map it with one command, run
`PIP A:=K:FILE.BIN` and still have K: at the next prompt. Local calls had to
stay on their existing path, and `RDATE` had to keep working.

The proposal inserted a direct call inside NDOS, before it built a packet, and
installed mappings with `FATDRV K:=C:`. Each step had to pass on both CP/M
versions before the packet server was removed.

| Criterion | Result |
| --- | --- |
| Copy a multi-extent file both ways with stock `PIP` and compare | Passed on the host and board |
| Local copies issue no file requests | Passed on the host |
| K: survives a warm boot | Passed on the host and board |
| Read-only exports, failed flush and retry, and a 129-byte file after remount | Passed on the host |
| Clock with and without an RTC | Passed on the host. The board has an RTC. |
| Bytes, SRAM and throughput compared with the packet version | Sizes below. Throughput wasn't compared. |

## Shared AVR implementation

Standalone BDOS and CP/NET share the two-file cache, record transfers and one
directory cursor. The cursor holds the search user, status and reply format.
CP/M 3 can reuse a directory sector already in its buffer. Calls that don't
transfer records avoid the 128-byte stack buffer.

The monitor keeps eight export paths and a read-only bitmap. Its path parser
became `resolve_absolute`, which handles repeated separators, `.` and `..`
before an export is stored.

Earlier experiments saved 174 flash bytes by dropping fast relog, 104 by
simplifying partial close and 218 by dropping lock ID and file existence checks
together.

## Numbered RomWBW disk images

Disk initialization scans for `HD0.IMG` to `HD7.IMG`. A rescan refreshes
automatic mounts, skips gaps and leaves manual mounts alone. In the stock build
this saved 744 flash and 2 static SRAM bytes. With Altair off it saved 892 and
2. With RomWBW off the size stayed at 89,126 / 3,870. See [RomWBW disk images].

## Rev 6 and Z80 size

All rows have the stock guest services with tracing off. Each delta is from the
row above.

| Change | Flash bytes | Flash delta | Static SRAM bytes | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Packet baseline (`65cdd93`) | 94,786 | — | 4,376 | — |
| First shared BDOS service | 93,292 | −1,494 | 3,968 | −408 |
| Share the filename mask, simplify export state and revise function boundaries | 92,472 | −820 | 3,949 | −19 |
| Share the offset, cache lookup and FCB update for reads and writes | 92,296 | −176 | 3,949 | 0 |
| Keep search user, status and format in the cursor | 92,072 | −224 | 3,946 | −3 |
| Share drive selection and use a protection bitmap | 91,966 | −106 | 3,939 | −7 |
| Split record and metadata dispatch and centralize protection checks | 91,964 | −2 | 3,939 | 0 |
| Derive extent fields from the last occupied record | 91,784 | −180 | 3,936 | −3 |
| Simplify export path parsing, errors and listing | 91,636 | −148 | 3,936 | 0 |
| Share `resolve_absolute` | 91,620 | −16 | 3,936 | 0 |
| Add all five [build switches], stock settings | 91,574 | −46 | 3,936 | 0 |
| Replace the disk configuration parser with numbered discovery | 90,830 | −744 | 3,934 | −2 |

Later monitor options, card assets and a boot check brought stock to 88,834 /
3,934 bytes, 5,952 flash and 442 static SRAM bytes below `65cdd93`. Much of the
SRAM saving came from the packet buffer and a second directory cursor. One
record is staged on the AVR stack.

| Z80 component | Packet baseline | Shared service | Change |
| --- | ---: | ---: | ---: |
| CP/M 2.2 resident SNIOS | 402 B | 1,236 B | +834 B |
| CP/M 3 resident NDOS3 extension including SNIOS | 2,984 B | 3,818 B | +834 B |
| Standalone ZSDOS runtime on disk | 3,645 B | 3,645 B | 0 B |

The CP/M 2.2 loader reserves five 256-byte pages for SNIOS, up from two.

### What removing the service would save

Disconnecting opcode 50h in the 91,620-byte image gave 78,480 flash and 3,928
static SRAM bytes. The 13,140 bytes of flash cover every guest's use of the
shared service, including the file and clock code used by both standalone ZSDOS
and RomWBW. FatFs, native file requests, disk images and the monitor have other
callers. An earlier link attributed about 20.3 kB to monitor sources, 14.6 kB
to FatFs and 7.5 kB to the disassembler, Intel HEX and X/YMODEM combined.

### DMA caller audit

Retiring C0h and C1h left 38 opcodes. RomWBW, ZSDOS and the shipped examples
used 18, guest tests used 15 more and only host tests used the other five. The
[full audit] lists them.

## Verification

- **Builds.** Both guest assemblers produced identical programs. Changing the
  SNIOS source replaced both packaged requesters in an incremental build.
- **Disk discovery.** Host tests covered gaps, manual mounts, read-only images
  and renames. The packaged HBIOS driver found slots 0 and 7 with the others
  empty, and four reads matched the disk.
- **Requesters.** A Z80 emulator ran both clients and stock `PIP` from the
  combo image against the production handler and image-backed FatFs. Each
  copied 16,640 bytes both ways and matched. A mapped read issued one request
  per record and one for EOF. The harness supplied the local BIOS and BDOS and
  only one memory bank, so it couldn't check bank switching.
- **Mapping.** A repeated mapping, an occupied letter and a missing export left
  the original assignment alone. After a warm boot the CCP ran `DIR K:`.
- **Standalone.** The runtime booted as user 15, created a file on A: and read
  130 records and EOF from export C.

[BDOS function 15]: https://www.bitsavers.org/pdf/digitalResearch/cpm_plus/CPM_Plus_Programmers_Guide_Jan83.pdf#page=86
[board run]: ../builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11
[build switches]: ../firmware/firmware-feature-flags.md
[control interface]: ../../../../reference/control-interface.md
[disk I/O work]: ../firmware/disk-io-optimization.md
[file service stack]: ../firmware/disassembler-and-file-service-measurements.md
[full audit]: ../firmware/firmware-feature-flags.md#dma-caller-audit
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/guest-software-and-storage/romwbw-fat-drives.md
[RomWBW disk images]: ../../../../reference/monitor-commands.md#romwbw-disk-images
[Share SD card files with CP/NET]: ../../../../guides/cpnet.md
[shared BDOS service]: ../../../../reference/bdos-service.md#shared-bdos-service-50h57h
