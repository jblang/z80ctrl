# CP/M FAT directory enhancements

**Complete.** Commit `c856134` integrated ZSDOS and the packet-based
CP/NET requesters. See [guest service enhancements](#outcome)
for application tests and [guest service cleanup](romwbw-fat-drives.md#outcome)
for the subsequent change to shared BDOS requests.

Standalone CP/M programs and RomWBW already have access to FAT directories.
Replace the standalone BDOS stub with the GPL-licensed ZSDOS 1.1 runtime
and improve file handling for both standalone programs and RomWBW’s CP/NET
requesters. Prioritize sequential reads and two-file copies on the Rev 6.

Let standalone programs find utilities and support files on a configurable
path, display FAT modification times in ZXD, and preserve them with COPY.
Keep RomWBW file sharing and network time working through the shared DMA mailbox.
Implement the BDOS behavior those applications exercise. Disk checkers, raw
sector utilities, and DateStamper databases belong on disk images.

The integration tests on `platformio` used RomWBW revision `db674da`.

## Follow-up checks at integration

Use a Rev 6 and disposable media for the board checks. Record the firmware,
ROM, card, and clock used so the throughput figures can be reproduced.
[Hardware Validation](../../../hardware-validation.md)

| Check | Acceptance criterion |
| --- | --- |
| Standalone launch and return | The monitor rejects a stale runtime. A matching COM runs, returns to the monitor, and leaves the system able to complete a native DMA call and boot RomWBW. |
| Save and rename | An editor can save an existing file through its temporary-file and rename sequence. The edited contents survive remounting the card. |
| Clock and file dates | Read and set the physical RTC. Use ZXD to display a known FAT modification time, COPY to preserve it, and LBREXT to restore an archive member’s time. Verify contents and times after remount. |
| RomWBW file sharing | Under both CP/M 2.2 and banked CP/M 3, map a monitor export, copy in both directions, compare the contents, and read network time. |
| Sequential I/O | Measure warm sequential reads and alternating source reads and destination writes on the same card at the same clock. Include the final close in copy timings. |
| Release package | Publish `db674da` on the RomWBW fork before publishing the parent pin. Build from a fresh recursive checkout and check the ROM, both disk-image requesters, `zsdos.bin`, adapted source, and license in the release package. |

## Design and scope

### Launch programs and find their files

- Keep the normal CP/M 2.2 `CALL 5` entry point. The Z80 handles console I/O,
  typeahead, buffered line editing and retyping, the I/O byte, drive and user
  selection, DMA-address selection, and random-record arithmetic. The AVR
  handles FAT files and directories. Preserve ZSDOS identification, entry
  points, configuration flags, clock vectors, and file-stamp hooks.
- Find `zsdos.bin` in the launch directory, then the SD root. Validate the
  revision-4 header, load address, image lengths, and available memory before
  launching the COM. Skip directories when looking for an executable or
  runtime. On warm boot, return to the monitor and report file-close failures.
  Package the adapted source and license under `/ZSDOS/SOURCE`.
- Keep `A:` bound to the launch directory, even for a COM found elsewhere.
  Use monitor exports for standalone drives `B:`–`H:`. Honor login and
  read-only vectors, selective reset, submit-file detection, and ZSDOS error
  handling. [Standalone guide](../../../../guides/cpm-on-fat.md) · [BDOS interface](../../../../reference/dma-and-byte-io.md#standalone-zsdos)

| Monitor setting | Behavior to preserve |
| --- | --- |
| `path` | Start empty. Accept up to four absolute directories of 39 characters each. For example, `path /ZSDOS;/TOOLS` searches those directories in order. Use `path ;` to clear the list or put a setting in `/AUTOEXEC.Z8C` to apply it at startup. |
| Program and support-file lookup | Try a built-in, a local COM, a local PRG, then a COM on the path. An unqualified exact BDOS open tries the selected drive, then the path. A path hit stays read-only even if the program copies its file control block (FCB). An explicit drive bypasses the path. Network opens stay on their export. |
| `cpmuser` | Accept standalone users 0–31 and CP/NET users 0–15. All users of a drive see the same directory. Enumerate it once for an all-user search. Treat `_USERS.CPM` as an ordinary name. |
| `share` and `unshare` | Let the monitor assign, list, and remove exports. For example, `share C /WORK ro` exports a directory read-only. RomWBW can map it to a local letter such as `K:`. |
| `mount` and `unmount` | Accept image slots 0–7 or drive letters A–H, in either case, with an optional colon. Bare `mount` lists the letters, FAT short filenames, and access modes. |

[Monitor command reference](../../../../reference/monitor-commands.md) · [RomWBW sharing guide](../../../../guides/romwbw.md#share-sd-card-files-with-cpnet)

### Translate CP/M file operations to FAT

- Keep two FAT files open so a copy can alternate 128-byte reads and writes
  without reopening either file. Skip redundant seeks and write back only
  changed FCB fields. Handle extent transitions, EOF, unwritten random
  extents, zero-fill writes, short writes, and disk-full errors. Pad a short
  final read with `1Ah`. Honor the CP/M 3 last-record byte count on request.
- Report extents, record counts, allocation words, and read-only, system,
  and archive attributes. Give standalone and network searches independent
  cursors. List files whose FAT names round-trip through CP/M 8.3 naming.
  Skip subdirectories. Exact opens can reach files beyond the listing limit.
- Resolve alternate path spellings to the same open file for size, close,
  rename, and conflicts with native FAT handles. Preserve buffered writes and
  allow a failed close to be retried. Before a wildcard rename, check for
  existing destinations and for sources that would resolve to the same name.
  Honor file and export protections for delete, rename, attribute, and date
  changes.
- Protect mounted images through both native and CP/M interfaces, including
  empty images with no starting cluster. Retrieve each image’s short name on
  demand for `mount`, preserving its file position and saving a buffer per slot.
- Report fixed 8 MiB geometry and 65,280 usable 128-byte records on CP/NET.
  Avoid directory and free-space scans for capacity queries. FAT determines
  whether a write fits. [Shared filesystem](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/lib/emulation/cpmfs.c) · [Native FAT access](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/lib/emulation/fat.c)

### Support dates that applications use

| Application or caller | Required result |
| --- | --- |
| ZXD | Display FAT modification time to the minute. Return three file entries and one CP/M 3-style timestamp entry per standalone directory sector, allowing 768 visible extents. Pass FAT date words to the Z80 for conversion. |
| COPY and LBREXT | Preserve a source modification time or restore an archive member’s time through ZSDOS function 103. Convert to FAT date words on the Z80. |
| Standalone clock calls | Read and set six packed-BCD fields through functions 98 and 99. Reject invalid dates and preserve the caller’s buffer on a failed read. Ordinary FAT writes use the board clock. |
| RomWBW network time | Return a CP/M day count and BCD time for CP/NET function 105. Return five zero bytes when the clock is unavailable. |

The file-date scope is standalone modification time. Function 102 and CP/NET
file-date requests return unsupported. FILEDATE and DATSWEEP’s date-based
backup need a DateStamper database. Creation and access timestamps would
also require a separate application case. [File dates](../../../../guides/cpm-on-fat.md#file-dates) · [Guest clock adapter](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/lib/emulation/cpmclock.c)

### Keep the RomWBW requesters compatible

- Serve one passwordless requester. Handle login, logout, flush, drive
  release, status, temporary-drive selection, and selective reset. Reset
  clears the requester’s temporary write protection and preserves the
  monitor’s read-only setting.
- Return individual entries for ordinary searches. For CP/M 3 full searches,
  return a directory label and complete sectors, followed by slot numbers
  within each sector. This leaves room for 1,023 file extents.
- Accept the bundled FCB layouts, exact-length opens, partial close and
  reopen, truncate at the random record, and optional password or reserved
  fields. Acknowledge lock and unlock after validating the requester, file,
  and ID zero. A single requester needs no record-lock table.
- Check packet format, destination, and length. Distinguish EOF and lookup
  misses from read-only, invalid-FCB, and destination-exists errors. Support
  separate send and receive buffers and let the requester detect a missing
  reply. [CP/NET packet and function reference](https://github.com/jblang/z80ctrl/blob/c85613464de575eaa5f49e24ad3b0eb4752d1b76/docs/reference/dma-and-byte-io.md#cpnet-packet-exchange-0xc00xc1)

### Ship firmware and guest code together

Use one 12-byte mailbox at `FEF0h–FEFBh` for native DMA, standalone BDOS,
and RomWBW. Reading port `07h` returns `A5h`. Writing an opcode submits
the request. CP/NET passes a packet pointer. Standalone BDOS uses opcode
`50h` and keeps its drive, user, FCB operand, and record-buffer address
below the mailbox so an intervening native call preserves them. This
replaces the address-selection sequence, private BDOS port, and guest
export-management commands. [Wire reference](../../../../reference/dma-and-byte-io.md) · [Guest assembly reference](../../../../reference/guest-assembly.md)

Upgrade the firmware, DMA-using programs, standalone runtime, ROM, and both
requesters together. The polled HBIOS disk, serial, timer, and RTC paths use
the mailbox directly. Interrupt-enabled builds stage requests in private
buffers. Track changes from driver source through ROMs and from requester
source through client archives, affected slices, and the combo disk image.
[RomWBW build guide](../../../romwbw-port.md#build-the-rom-and-disk-image)

## Follow-up decisions

- **Simpler RomWBW drive mapping.** Prototype a resident redirector and
  compare its installation, mapping, compatibility, throughput, and firmware
  size with the packaged CP/NET clients before deciding whether to replace
  them. [RomWBW FAT drives](romwbw-fat-drives.md)
- **FatFs upgrade and configurable builds.** Track the library upgrade and
  permanent feature switches independently so their size and application
  effects can be measured separately. [FatFs upgrade](fatfs-upgrade.md) · [Firmware build options](../firmware/firmware-feature-flags.md)

## Outcome

The project retired this plan in `90899f6`. The packaged runtime and both requesters passed the integration checks below. CP/NET used opcodes `C0h` and `C1h` until the subsequent switch to shared BDOS requests. [Board results](../builds-tests-and-documentation/guest-service-board-tests.md) · [CP/M filesystem implementation](https://github.com/jblang/z80ctrl/blob/828a0dff4ac102f12bf12418f658b66f0c7c3d2b/firmware/lib/emulation/cpmfs.c)

### Rev 6 size

The stock Rev 6 build at `c856134` uses **94,786 flash bytes and 4,376 static
SRAM bytes**. Against the FatFs baseline at `b178968` (87,806 / 3,761), the
increase is **+6,980 flash and +615 static SRAM**. On the Z80, the runtime
occupies 3,645 bytes including its header and permits a 61,437-byte COM.

Use the measurements below when revisiting a tradeoff. Each delta compares
two adjacent experimental builds with the same toolchain and options except
for the change under test. The figures describe those builds. Measure a
fresh link before estimating the effect of changing the current firmware.

| Rev 6 comparison | Flash bytes | Static SRAM bytes | Flash delta | SRAM delta |
| --- | ---: | ---: | ---: | ---: |
| Packed-BCD RTC baseline (`aaa748c`) | 87,792 | 3,761 | — | — |
| FatFs flush and timestamp fixes (`b178968`) | 87,806 | 3,761 | +14 | 0 |
| Integration build used for the mailbox comparison | 96,788 | 4,389 | — | — |
| Fixed mailbox | 96,190 | 4,383 | −598 | −6 |
| Directory modification stamps for ZXD | 96,308 | 4,387 | +118 | +4 |
| Modification-time writes for COPY and LBREXT | 96,732 | 4,387 | +424 | 0 |
| Monitor-only export management | 96,138 | 4,387 | −594 | 0 |
| Semicolon-separated monitor path | 95,848 | 4,383 | −290 | −4 |
| Drive letters and mounted-image listing | 96,162 | 4,383 | +314 | 0 |
| Optional BDOS and CP/NET tracing, both disabled | 94,834 | 4,381 | −1,328 | −2 |
| [File and interface review](../firmware/firmware-feature-flags.md#historical-packet-tracing) | 94,784 | 4,381 | −50 | 0 |
| Runtime filename `zsdos.bin` | 94,788 | 4,383 | +4 | +2 |
| Empty startup utility path | 94,786 | 4,376 | −2 | −7 |

Keep timestamp conversion on the Z80. An alternative that reused the CP/NET
day-count routine on the AVR passed the same 186 calendar cases but used
96,974 / 4,387 bytes, **+242 flash and 0 static SRAM** against the
96,732 / 4,387 build. Both guest runtimes occupied 3,645 bytes.

### Verification and follow-up at handoff

| Area | Verified before the board run |
| --- | --- |
| Application behavior | MBASIC 5.29 wrote a text file. ZXD 2.1 and 2.2 displayed FAT modification times. COPY 1.73 preserved 2000-02-29 23:59 on a byte-verified 80 KiB copy. LBREXT 3.6 restored 1989-10-08 from RCP.LBR. The packaged runtime passed 186 calendar cases covering leap years, the 2100 exception, invalid fields, and directory-sector boundaries. |
| File I/O | The two-file test crossed extents with zero FAT opens, directory reads, metadata lookups, or syncs inside the warm loop. Host regressions covered copied FCBs, path precedence, alias conflicts, wildcard rename collisions, read-only exports, short writes, flush retries, and empty mounted images. Native system calls interleaved with sequential BDOS I/O preserved the BDOS context. |
| Builds and diagnostics | The Rev 6 build and sanitized host suite passed, including real FAT16 image tests. Clang checked both AVR targets. Both guest assemblers produced identical binaries. All 58 checks in five emulated guest suites passed using monitor-prepared scratch exports. BDOSTEST exercises the installed CALL 5 entry point. CPMTEST checks runtime identity, layout, clock and stamp hooks, DMA state, and record arithmetic. |
| Packaged RomWBW clients | Both ROM variants and the combo image rebuilt. Emulation exercised disk detection, reads, timer, and CP/NET transfers. The CP/M 2.2 and 3 clients extracted from slices 0 and 3 matched the rebuilt archives. Changing the transport in a disposable build replaced both archived clients in the existing image. |
| Optional diagnostics | Independent `DEBUG_BDOS` and `DEBUG_CPNET` switches include `bdosdbg` transaction, FCB, and directory dumps or `netdbg` packet tracing. Both default off. Markdown links and all seven Doxygen audit profiles passed, including the optional commands. |

[Guest test suites](../../../guest-tests.md) · [Firmware build configuration](https://github.com/jblang/z80ctrl/blob/d250c877cded3136f45b9c764b2206bd3bf5769d/firmware/platformio.ini)

The remaining board and release checks at handoff are listed in the [integration checklist](#follow-up-checks-at-integration).
