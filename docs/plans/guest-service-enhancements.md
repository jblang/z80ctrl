# Guest service enhancements

The integration completed at `c856134` replaced the standalone BDOS stub with
the GPL-licensed ZSDOS 1.1 runtime. Standalone programs could find utilities,
copy files across extents and preserve FAT modification times. RomWBW CP/M 2.2
and CP/M 3 could use monitor exports and read network time. Both guests used
the new fixed DMA mailbox. At this stage CP/NET still sent packets to the AVR.
The subsequent cleanup preserved those application behaviors while changing
how the requester submits file operations. [Guest service cleanup](guest-service-cleanup.md)

## Standalone launch and drive selection

The monitor looks for `zsdos.bin` in the launch directory and then the SD
root. It validates the runtime header, load address, image lengths and space
for the COM before launch. The integration used header revision 04h.
Applications enter ZSDOS through CP/M 2.2 `CALL 5`. Console I/O, line
editing, the I/O byte, drive and user selection, DMA address selection and
random-record arithmetic run on the Z80. The AVR serves file operations.
Programs retain the ZSDOS identification, configuration, clock vectors and
file-stamp hooks. Warm boot returns to the monitor and reports close failures.
[Standalone guide](../guides/cpm-on-fat.md)

| Setting | Application behavior |
| --- | --- |
| Drives and exports | Standalone A: names the launch directory, including when the COM was found on the utility path. B: through H: use monitor exports. Under RomWBW, a local letter can map to any export. The monitor owns export creation, read-only policy and removal. |
| Utility path | The path starts empty and holds up to four absolute directories of 39 characters each. The monitor tries a built-in command, local COM, local PRG, then a COM on the path. An unqualified exact BDOS open searches the selected drive and then the path. A path hit stays read-only if the program copies its file control block (FCB). Explicit drives and network opens bypass the path. |
| User number | `cpmuser` sets the initial standalone user. ZSDOS accepts 0–31 and CP/NET accepts 0–15. All users on a drive share one FAT directory. An all-user search enumerates it once and treats `_USERS.CPM` as an ordinary file. |
| Disk images | `mount` and `unmount` accept slots 0–7 or letters A–H. The mount listing shows the letter, FAT short filename and access mode. |

## File and directory operations

Two cached FAT files let a copy alternate 128-byte reads and writes across
extent boundaries without reopening either file. The record path skips
redundant seeks and writes back only changed FCB fields. A short final read
is padded with `1Ah`. Random I/O distinguishes an unwritten extent from EOF
and supports zero-fill writes. A short write or failed flush reaches the
caller, and a failed close can be retried.

Searches enumerate files representable as CP/M 8.3 names, including record
counts, allocation words and read-only, system and archive attributes.
Subdirectories are skipped. An exact open can reach files beyond the listing
limit. For network drives, ordinary searches return individual entries.
CP/M 3 full searches supply a label and sectors with room for 1,023 extents.
The requester also supports exact-length opens and truncation. Fixed 8 MiB
geometry reports 65,280 usable records without a free-space scan. FAT decides
whether a write fits.

Open-file checks recognize alternate spellings of the same path and conflicts
with native handles and mounted images, including empty images without a
starting cluster. The monitor retrieves mounted filenames on demand without
changing the image position. Wildcard rename checks for colliding destinations
before changing files. Export and file protections apply to mutations.
[CP/M filesystem](../../firmware/lib/emulation/cpmfs.c) · [Monitor commands](../reference/monitor-commands.md)

## Clock and file dates

| Application or caller | Required result |
| --- | --- |
| ZXD | Display FAT modification time to the minute. Return three file entries and one CP/M 3-style timestamp entry per standalone directory sector, allowing 768 visible extents. Pass FAT date words to the Z80 for conversion. |
| COPY and LBREXT | Preserve a source modification time or restore an archive member’s time through ZSDOS function 103. Convert to FAT date words on the Z80. |
| Standalone clock calls | Read and set six packed-BCD fields through functions 98 and 99. Reject invalid dates and preserve the caller’s buffer on a failed read. Ordinary FAT writes use the board clock. |
| RomWBW network time | Return a CP/M day count and BCD time for CP/NET function 105. Return five zero bytes when the clock is unavailable. |

ZSDOS function 102 returns unsupported. FILEDATE and DATSWEEP’s date-based
backup require a DateStamper database. Disk checkers and raw-sector utilities
also require a disk image. [File dates](../guides/cpm-on-fat.md#file-dates)

## Fixed DMA mailbox

The integration placed the 12-byte mailbox at `FEF0h–FEFBh`. Reading port
`07h` returns `A5h`, and writing an opcode submits the request. Native DMA
and polled HBIOS drivers used it directly. Interrupt-enabled HBIOS builds
staged their requests in private buffers. Standalone BDOS used opcode `50h`
and kept its context below the mailbox across intervening native calls.
CP/NET used `C0h` and `C1h` for packet send and receive. The current wire
reference describes the replacement shared service.
[DMA and byte I/O](../reference/dma-and-byte-io.md)

## Rev 6 size

At `c856134` the stock image used **94,786 flash bytes and 4,376 static SRAM
bytes**, up **6,980 flash and 615 static SRAM** from the FatFs baseline at
`b178968`. The 3,645-byte standalone runtime permits a 61,437-byte COM.
Each delta below compares adjacent builds within the indicated experiment.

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
| File and interface review, including [optional tracing](firmware-feature-flags.md#historical-packet-tracing) | 94,784 | 4,381 | −1,378 | −2 |
| Runtime filename `zsdos.bin` | 94,788 | 4,383 | +4 | +2 |
| Empty startup utility path | 94,786 | 4,376 | −2 | −7 |

Timestamp conversion stayed on the Z80. An alternative that reused the CP/NET
day-count routine on the AVR passed the same 186 calendar cases but used
96,974 / 4,387 bytes, **+242 flash and 0 static SRAM** against the
96,732 / 4,387 build. Both guest runtimes occupied 3,645 bytes.

## Verification and remaining work

| Area | Verified before the board run |
| --- | --- |
| Application behavior | MBASIC 5.29 wrote a text file. ZXD 2.1 and 2.2 displayed FAT modification times. COPY 1.73 preserved 2000-02-29 23:59 on a byte-verified 80 KiB copy. LBREXT 3.6 restored 1989-10-08 from RCP.LBR. The packaged runtime passed 186 calendar cases covering leap years, the 2100 exception, invalid fields, and directory-sector boundaries. |
| File I/O | The two-file test crossed extents with zero FAT opens, directory reads, metadata lookups, or syncs inside the warm loop. Host regressions covered copied FCBs, path precedence, alias conflicts, wildcard rename collisions, read-only exports, short writes, flush retries, and empty mounted images. Native system calls interleaved with sequential BDOS I/O preserved the BDOS context. |
| Builds and diagnostics | The Rev 6 build and sanitized host suite passed, including real FAT16 image tests. Clang checked both AVR targets. Both guest assemblers produced identical binaries. All 58 checks in five emulated guest suites passed using monitor-prepared scratch exports. BDOSTEST exercises the installed CALL 5 entry point. CPMTEST checks runtime identity, layout, clock and stamp hooks, DMA state, and record arithmetic. |
| Packaged RomWBW clients | Both ROM variants and the combo image rebuilt. Emulation exercised disk detection, reads, timer, and CP/NET transfers. The CP/M 2.2 and 3 clients extracted from slices 0 and 3 matched the rebuilt archives. Changing the transport in a disposable build replaced both archived clients in the existing image. |

The packet build also passed the Markdown link check and all seven Doxygen
audit profiles. On a Rev 6, the
remaining application checks are an editor save and rename across remount,
RTC read and set, and the ZXD, COPY and LBREXT timestamp cases. Check rejection
of a stale runtime and confirm that native DMA and a RomWBW boot still work
after returning from a COM. Record the card and Z80 clock for sequential
reads and alternating copies, including the final close.
[Guest tests and hardware checks](../guides/developer.md#guest-test-suites)

The release check needs a fresh recursive checkout and a published RomWBW
revision matching the parent pin. Verify the ROM, both requesters in the
combo image, `zsdos.bin`, and its adapted source and license under
`/ZSDOS/SOURCE`. Track the FatFs upgrade separately so changes in library
size and behavior can be measured independently.
[RomWBW build guide](../guides/romwbw.md#build-the-rom-and-disk-image) · [FatFs upgrade](fatfs-upgrade.md)
