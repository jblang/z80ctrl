# BDOS and CP/NET service reference

This page is for anyone changing the ZSDOS runtime or the RomWBW CP/NET
requester. It describes the file service they share on the AVR and what each
one returns to CP/M programs. To see how the code fits together, start with
the [standalone ZSDOS runtime] or the [RomWBW port]. To run CP/M programs, see
[CP/M programs from the SD card] or [CP/NET file sharing].

Requests use the CTRL and DATA ports. The [control interface reference] covers
the basic transaction.

## Shared BDOS service (50h–57h)

Standalone ZSDOS and the CP/NET requester use the same commands.
One resident client owns these settings for the session. The
firmware chooses the context from the active launch.

| Command (hex) | Operands | Reply |
| --- | --- | --- |
| 51 | FCB address (2 bytes) | None |
| 52 | DMA address (2 bytes) | None |
| 53 | Temporary write-protection mask (1), error mode (1) | None |
| 54, 55 | None | Sequential read or write result |
| 56, 57 | None | Random read or write result |
| 50 | Function byte (1), argument word (2) | Result |

Select an FCB address before using file functions and a DMA address
before transferring a record. DMA starts at 0080h. Starting either
setter invalidates that field until the high byte arrives. Command 53h
updates both the temporary write-protection mask and the standalone error
mode synchronously without DMA. The firmware reads the live FCB on each
request. Each record contains 128 bytes. Neither selected address advances
automatically.

For command 50h, always write three bytes: the function number (decimal
unless marked) followed by a little-endian 16-bit argument word (pad unused
bytes with zero).

| Function | Client | Argument word (`lo`, `hi`) |
| --- | --- | --- |
| 13 | Both | Unused (reset drive and address settings) |
| 14 | Both | Drive (`0–7`), `0` |
| 15, 22 | Both | User (`0–31` for standalone; unused for CP/NET), `0` |
| 16, 19, 23, 30, 35, 40 | Both | Unused |
| 17 | Both | User, current drive (CP/NET only; `0` for standalone) |
| 18 | Both | User (CP/NET only; `0` for standalone), `0` |
| 24, 29 | Both | Unused (login vector / effective read-only vector) |
| 27 | Standalone | Unused (validates current drive on AVR; ALV stays on Z80) |
| 36 | CP/NET | Unused (set random record; standalone runs on Z80) |
| 37 | Both | Drive mask in `lo` (`A:`–`H:`), `0` (reset selected drives) |
| 39 | CP/NET | Drive mask in `lo` (`A:`–`H:`), `0` (close selected drives' files and searches) |
| 48, 98 | CP/NET | Unused (flush or close cached files) |
| 99 | CP/NET | Unused (truncate at FCB random record) |
| 101 | CP/NET | Drive (`0–7`), `0` (directory label check; returns `01h` or `04FFh`) |
| 103 | Standalone | Packed FAT timestamp address (2 bytes, little-endian) |
| 105 | CP/NET | CP/M 3 clock address (2 bytes, little-endian) |

Each call returns three DATA bytes. The first two contain the
little-endian BDOS result word. The third gives directory bytes
(0, 32 or 128), zero for other calls. A record caller normally reads
just the first byte. Read the second after FFh to check for an
extended error. Unavailable services and unknown functions return
FF 00 00. Unset or invalid required addresses, FCB or DMA buffers wrapping past
FFFFh, file or search calls issued while a disk reset is pending (until
Function 13 or 37 succeeds), and missed grants return FF 01 00. Never retry an
uncertain write.

## Standalone ZSDOS

Applications enter at 0005h with the function in C and its operand in DE. Use
the matching seven-byte runtime header `Z8ZS`, revision 08h and a little-endian
load address. The bootstrap loads at F0FDh, the ZSDOS header at F100h, the CALL
5 target at F106h and the BIOS jump table at FF00h.

The I/O byte at `0003h` selects an ACIA number (0–3) for each device. The
default `54h` routes the console to ACIA0 and the other three devices to ACIA1;
`E4h` maps console, reader, punch and list to ACIA0–3 respectively.

```mermaid
---
config:
  packet:
    bitsPerRow: 8
    bitOrder: descending
    bitWidth: 76
---
packet-beta
    accTitle: Standalone ZSDOS IOBYTE at 0003h
    0-1: "CON (ACIA 0–3)"
    2-3: "RDR (ACIA 0–3)"
    4-5: "PUN (ACIA 0–3)"
    6-7: "LST (ACIA 0–3)"
```

BDOS functions 7 and 8 read and write `0003h`. ZSDOS keeps one buffered input
byte per console, including across changes to `0003h`. Attach the required
directions before starting a program; a request for a detached direction waits
indefinitely.

Console I/O, DMA and user selection, BDOS identification, function 36 record
arithmetic and the fixed-disk vector run on the Z80. ZSDOS functions 98 and 99
call the native synchronous RTC commands `13h` (`GET_RTC`) and `17h` (`SET_RTC`)
directly, within the shared date range of 2000–2077. Their buffer holds six
packed-BCD bytes in year, month, day, hour, minute, second order. They return
01h on success or FFh on failure. Function 102 returns FFh. For 103 the runtime
sends the address of a four-byte little-endian FAT date and time pair after
selecting the FCB. See [Direct launch settings] for user-facing file-date
behavior.

Function 32 selects user numbers 0–31 and queries the current user with `FFh`.
All users share the selected drive's FAT root. Ordinary directory searches
return the requested user number in each file entry. All-user searches
enumerate the root once and return user 0 in the file entries.

| File or record result | Meaning |
| --- | --- |
| 0 | Success. |
| 1 | End of file on record I/O. |
| 2 | Sequential write limit. |
| 4 | Unwritten random extent. |
| 6 | Random record outside the supported range. |
| `FFh` | No matching entry, filesystem error, or invalid secondary buffer. |

Search First (17) and Search Next (18) copy a 128-byte directory sector to DMA
and return the matching slot in A. Slots 0–2 hold file extents or unused
entries marked E5h. Slot 3 holds their modification timestamps. Search returns
FFh when it reaches the end of the directory.

The 15-byte CP/M 2.2 disk parameter block describes virtual geometry.

| DPB offset | Value |
| --- | --- |
| +0–1 | SPT 64 records of 128 bytes per track. |
| +2, +3, +4 | BSH 6, BLM 63, EXM 3. |
| +5–6 | DSM 1023, for 1,024 blocks of 8 KiB. |
| +7–8 | DRM 1023, for 1,024 directory slots. |
| +9, +10 | AL0 `F0h`, AL1 0, reserving four directory blocks. |
| +11–12, +13–14 | CKS 0, OFF 0. |

The standalone and CP/NET allocation vectors are 128 bytes with one bit per
block, most significant bit first. The first byte is `F0h`, reserving the four
directory blocks, and the remaining bytes are zero. The CP/NET DPB adds a byte
at +15 with PSH 0. In both interfaces, an open FCB and a directory entry number
8 KiB blocks relative to the file. Each file starts at block 4. Unused words
and blocks beyond DSM are reported as zero.

Standalone directory searches return up to 256 sectors. Each 64 KiB physical
extent uses one of three file slots, and an empty file uses one slot. The
fourth entry starts with 21h. For file slot `n` (0–2), the AVR supplies the FAT
write date and time at offset `5 + 10*n` within that entry. Before returning to
the caller, the runtime replaces those four bytes with the little-endian CP/M
day count (day 1 is 1978-01-01) and BCD hour and minute. Missing or invalid
dates yield zeros. Creation and access stamps are unavailable. Exact-name file
operations can reach files beyond the search limit. File creation and growth
use FAT's space and directory capacity and retain the per-file CP/M size limit.
FAT short writes report disk-full errors.

- [ZSDOS runtime and DPB]
- [BDOS dispatch]
- [BDOS file operations]

## RomWBW SNIOS replies

NDOS routes mapped drives to SNIOS and local drives to the local BDOS. SNIOS
translates CP/NET packets on the Z80 into [shared BDOS request] calls on the
AVR. Keep both requesters in sync with firmware when updating an older
[combo disk].

NDOS passes a request address in BC to SNDMSG. SNIOS submits at most one shared
BDOS call, saves the reply in 170 bytes of resident Z80 memory and copies it to
the address in BC on RCVMSG. A new send replaces the pending reply. An empty
receive or a wrapping address returns FFh. A successful receive consumes the
reply. The largest reply contains the header, one status byte, a 36-byte FCB
and a 128-byte record.

| Packet offset | Field | Use |
| --- | --- | --- |
| +0 | `fmt` | Request `00h`, response `01h`. |
| +1 | `did` | Destination node. Send to `00h`. Replies target requester `FEh`. |
| +2 | `sid` | Source node. Server replies use `00h`. |
| +3 | `fnc` | Function number, echoed in the reply. |
| +4 | `siz` | Payload length minus one, `00h–FFh` for 1–256 bytes. |
| +5 onward | `msg` | Function-specific payload. |

Use one request and one receive at a time. The server drops packets with an
unexpected request format or destination. A guest restart discards a pending
reply. Send one zero payload byte for calls without an argument. Payload
offsets in the tables are relative to `msg` (packet +5).

An ordinary status uses zero for success and an opcode-specific logical result
such as `FFh` for a missing file or directory entry. An extended error has
exactly two payload bytes, `FFh` and a reason code. Common reasons are `01h`
for disk I/O, `02h` for a read-only drive, `03h` for a read-only file, `04h`
for a drive-select error, `08h` for an existing destination file and `09h` for
invalid FCBs or malformed requests. Other functions receive a local success
acknowledgment.

### File and search functions

An ordinary file request has user 0–15 at +0 and the 36-byte FCB at +1–36, with
drive 1–8 in the FCB. The FCB portion of a reply begins at +1. Packet sizes
below give the payload length in bytes. The header's `siz` byte is one less.

All accepted user numbers share the selected export's FAT root. Ordinary search
replies put the requested user number in the returned file entry. All-user
searches enumerate the root once with user 0 in the file entries.

| Function numbers (decimal) | Request payload | Reply on success |
| --- | --- | --- |
| 15, 16, 22, 99 | User and FCB, with either no trailing bytes or eight password or reserved bytes | Status and FCB (37 bytes). Open, close, make, and truncate at the random record. |
| 19, 30 | User and FCB | Status (one byte). Delete and set attributes. |
| 23 | User and FCB, with either no trailing bytes or eight password or reserved bytes | Status (one byte). Rename. |
| 35, 36 | User and FCB | Status and FCB (37 bytes). Compute size and set random record. |
| 20, 33 | User and FCB | Status, FCB, and 128-byte record at +37–164. A logical error or EOF returns only status and FCB. |
| 21, 34, 40 | User, FCB, and 128-byte record at +37–164 | Status and FCB (37 bytes). Write sequential, random, or random with zero fill. |
| 17 | Current drive at +0, user at +1, FCB at +2–37 | Directory slot and 32-byte entry for regular search. FCB drive `3Fh` selects the current drive and scans all network users. FCB drive `BFh` starts a CP/M 3 full directory scan. |
| 18 | Placeholder at +0 and user at +1 | Continue the saved search. Regular results use the same format as 17. Exhaustion returns one `FFh` byte. |
| 42, 43 | User, FCB, and two-byte little-endian file ID at +37–38 | Status and FCB (37 bytes). SNIOS acknowledges the call and echoes the FCB. |

Both requesters retain the client drive byte when copying an FCB reply. They
copy the filename through the current-record byte for regular open and
sequential I/O, and also copy the random record bytes for random I/O, compute
size, and set random record. The special open mode selected by filename
attribute f5' without f6' returns zero in the random record field. Lock and
unlock requests use file ID zero for every file. The requester translates
temporary names on the way to the server and restores the application's
original FCB spelling on the way back.

CP/M 3 requests the exact final-record byte count by setting FCB +32 to `FFh`
on open. It sets the count with function 30 by setting the high bit of the
sixth filename byte and passing the count at FCB +32. Zero represents a full
record when the file is nonempty. The file's length changes within its final
record. Ordinary writes transfer a complete record. A partial final read pads
the transfer with `1Ah`.

CP/M 3 file-date function 102 echoes the FCB with zero date fields. A CP/M 3
full search returns the slot and 128-byte sector when the sector changes, and a
single slot byte for subsequent entries in the current sector. The first slot
of the first sector is the label, whose entry starts with `20h` and has `01h`
at offset 12. The other slots in the first sector and all four slots in later
sectors can hold file entries. The 256-sector limit leaves 1,023 slots for file
extents, with one entry per 64 KiB physical extent and one for an empty file.

### Server and drive functions

Drive operands at payload +0 use zero-based server drives 0–7.

| Function (decimal unless prefixed) | Request payload | Reply on success |
| --- | --- | --- |
| 13 | Placeholder | Status. Flush and reset all export drives and clear temporary write protection. |
| 14, 28 | Drive | Status. Check mount or set temporary protection for the requester. |
| 24, 29 | Placeholder | Two-byte login or effective read-only vector. |
| 27, 31 | Drive | 128-byte allocation vector or 16-byte DPB. |
| 37 | Two-byte little-endian drive mask | Status. Close selected drives' files and searches and clear their temporary protection. |
| 38 | Two-byte little-endian drive mask | Local success (`DRV_ACCESS` acknowledged in SNIOS). |
| 39 | Two-byte little-endian drive mask | Status. Forwards the drive mask low byte to the AVR (`DRV_FREE`) to release selected files and searches. |
| 46 | Drive | Fixed three-byte little-endian count of 65,280 usable 128-byte records (`00 FF 00`). |
| 48, 98 | Placeholder or flag byte | Status. Sync or close the cached files on exported drives. |
| 64 | Eight password bytes | Local success. |
| 65 | Placeholder | Local success. |
| 70 | Compatibility byte | Local success (acknowledged in SNIOS). All closes release the FAT handle, and later I/O reopens the file from the FCB. |
| 71 | Placeholder | 23-byte record. +0 temporary drive, +1 server status, +2 server ID, +3 maximum requesters (1). The temporary drive is FFh. Other bytes are zero. |
| 101 | Drive | One label byte, `01h` for a directory label with file dates and passwords disabled. |
| 105 | Placeholder | Five-byte clock value. Two-byte day count (1 = January 1, 1978) followed by BCD hour, minute, and second. Unavailable time returns five zero bytes. |
| 106 | Eight password bytes | Status. Accept the default-password call on a passwordless server. |

The effective write-protection vector combines the mount policy with the
requester's temporary protection. Reset and reinitialization can clear
temporary protection. The monitor’s `share` command lists each export’s policy.
Failed closes leave the old export and retain file state for a retry.
Initialization and shutdown use the SNIOS entry vectors. Both flush the shared
file service.

- [Resident driver]
- [BDOS command declarations]
- [Guest export test]
- [CP/NET reference manual]
- [NDOS3 source]

[Direct launch settings]: ../guides/cpm-on-fat.md#file-dates
[ZSDOS runtime and DPB]: ../../guest/zsdos.asm
[BDOS dispatch]: ../../firmware/lib/emulation/bdos/bdos.c
[BDOS file operations]: ../../firmware/lib/emulation/bdos
[shared BDOS request]: #shared-bdos-service-50h57h
[combo disk]: ../developer/romwbw-port.md#cpnet-client-archives
[Resident driver]: https://github.com/jblang/RomWBW/blob/860bd9e2969a3dbe47c06a99e360d0d5e6f3855e/Source/CPNET/z80ctrl/snios.asm
[BDOS command declarations]: ../../firmware/lib/emulation/bdos/bdos.h
[Guest export test]: ../../guest/test/cpntest.asm
[CP/NET reference manual]: https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf
[NDOS3 source]: https://github.com/durgadas311/cpnet-z80/blob/master/src/ndos3.asm
[standalone ZSDOS runtime]: ../developer/zsdos-runtime.md
[RomWBW port]: ../developer/romwbw-port.md
[CP/M programs from the SD card]: ../guides/cpm-on-fat.md
[CP/NET file sharing]: ../guides/cpnet.md
[control interface reference]: control-interface.md
