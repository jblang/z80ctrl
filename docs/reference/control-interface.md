# Control interface reference

Native Z80 programs ask the AVR for services through two I/O ports. CTRL
(05h) selects a command and DATA (06h) carries its operands and results.
This page gives the byte sequences for discovery, timers, RTC, block disks,
GPIO, SPI and FAT files, along with the PRG file format. The [assembly
library] wraps most of them in routines you can call.

It describes control interface revision 2. That number is separate from the
board revision. Use firmware, native programs, ZSDOS and RomWBW from the same
package or build, including both CP/NET requesters.

- For the ports used by the emulated serial, disk and SIMH devices, see the
  [I/O port reference].
- For the file service behind ZSDOS and CP/NET, see the [BDOS service
  reference].

## Control transactions

1. Write 01h to CTRL and check that reading CTRL returns 10h (16 decimal),
   the length of the reply. Read the first three DATA bytes and require
   5Ah, 38h and 02h (`Z8`, control interface revision 2).
2. Write a command to CTRL. Send its operands to DATA in the listed
   order, low byte first for words and long words.
3. Read its result from DATA. CTRL reads the number of remaining
   operand and reply bytes. An early DATA read returns FFh.
4. Check status before starting the next operation. A new CTRL write
   discards any incomplete request or unread reply. Command 00h
   cancels the stream.

The last operand triggers execution. For commands without operands,
the CTRL write triggers execution. A request that needs the AVR bus
grant returns FFh on failure. The next command replaces this result.
Never retry an uncertain write automatically.

Keep every DMA address span in the current 64 KiB mapping. An end
address of 10000h is valid. Protect sequences from interrupt handlers
that also use the control pair, including any reusable settings.

Monitor suspension preserves open handles, configured addresses and
pending results. Normal exit or reset releases resources and resets
control state. End a RomWBW session before changing disk mounts.

## SYSINFO (01h)

Read 16 DATA bytes, beginning with the three-byte identification.
All offsets are decimal.

| Offset | Size | Field |
| --- | ---: | --- |
| 0 | 3 | 5Ah, 38h, revision 02h |
| 3 | 2 | Feature word, little-endian |
| 5 | 4 | ACIA0–3 routes |
| 9 | 7 | Reserved GPB pins for IOX1–7 |

Feature bits 0–7 indicate native FAT, standalone BDOS, CP/NET, raw block
disks (`20h–2Eh`), floppy, SIMH pseudo-device (`FEh`), guest SPI
and board RTC (`FEAT_RTC`) respectively. All other bits are zero. Availability
depends on firmware features, active session and J4 address coverage.

Each route byte uses the low nibble for input and the high nibble
for output. Values 0–3 mean detached, UART0, UART1 and file.
For example, 11h means both directions use UART0. Disabled ACIA ports
report FFh.

## System commands (02h–05h)

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 02h DISK_INFO | Unit number (0–6) | Four-byte block count, flags byte |
| 03h SPI_XFER | Selection byte, length (0 = 256), buffer address (2) | Status (1) |
| 04h GET_SPEED | None | CPU frequency in kHz (2) |
| 05h SET_SPEED | Requested CPU frequency in kHz (2) | None |

`DISK_INFO` returns a five-byte disk record synchronously without DMA
(zeroed when the unit is unmounted, out of range or `FEAT_BLOCK_DISK=0`).
Each record begins with a four-byte little-endian count of usable
512-byte blocks followed by a flags byte: bit 0 usable by RomWBW, bit 1
read-only, bit 2 AltairZ80 geometry, bit 3 clipped capacity. AltairZ80
media report only bit 2. Raw capacity is limited to 2,097,152 blocks.

`GET_SPEED` and `SET_SPEED` read and write the Z80 clock divider using the
same shared timing engine as SIMH `FEh` commands `1Fh/20h` (available even
when `FEAT_SIMH_PSEUDO=0`). A request of zero selects divider 2 (maximum
speed). `SET_SPEED` runs via DMA so PWM restarts cleanly while running.

<a id="timer-commands-11h13h"></a>

## Timer and RTC commands (10h–17h)

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 10h GET_TICKS | None | Four-byte 50 Hz ticks, frequency byte (`32h`, 50 Hz) |
| 11h GET_SECS | None | Four-byte seconds, sub-tick byte (`00h–31h`) |
| 12h UPTIME_MS | None | Four-byte monotonic milliseconds |
| 13h GET_RTC | None | HBIOS status (1), six packed BCD bytes (`YY MM DD HH MM SS`) |
| 14h SET_TICKS | Four-byte 50 Hz ticks | None |
| 15h SET_SECS | Four-byte seconds | None |
| 17h SET_RTC | Six packed BCD bytes (`YY MM DD HH MM SS`) | HBIOS status (1) |

Command `16h` is reserved. Bit 2 distinguishes setters from getters and bit 0
selects ticks (`0`) or seconds (`1`). All timer counters wrap at 2³² units.
`GET_TICKS`/`SET_TICKS` and `GET_SECS`/`SET_SECS` match RomWBW HBIOS
primitives directly: the AVR maintains independent 32-bit offsets for ticks
and seconds derived from `timer_millis() / 20`, returning `DE:HL` and `C`
(`TICKFREQ` = 50 or ticks within the current second) without requiring 32-bit
arithmetic on the Z80. A program can read only the low two bytes when
measuring short intervals and start a new command to discard the upper bytes.

GET_RTC and SET_RTC run synchronously without DMA and share the board RTC
(2000–2077 window, same format as ZSDOS). Status `00h` (`ERR_NONE`)
indicates success. Status `F7h` (`ERR_IO`) indicates an unavailable RTC,
invalid BCD, impossible calendar date or year outside 2000–2077. On GET_RTC
failure, all six following bytes are zero. SET_RTC computes the weekday
automatically and updates the board clock immediately on the sixth operand
byte.

## Raw block disk commands (20h–2Eh)

Add the physical unit number (0–6, corresponding to monitor slots 1–7 /
`B:`–`H:`) to `20h` for a 512-byte read or `28h` for a 512-byte write.
Opcodes `27h` and `2Fh` are invalid.

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 20h–26h BLOCK_READ | Four-byte LBA, two-byte buffer address | HBIOS status (1) |
| 28h–2Eh BLOCK_WRITE | Four-byte LBA, two-byte buffer address | HBIOS status (1) |

Block reads and writes commit when the sixth operand byte arrives, mask bit
31 of the LBA (HBIOS's LBA flag) and require the entire 512-byte span to fit
within the mapped 64 KiB RAM (`0000h–FE00h`). Issuing a native block command
cancels any pending staged `FDh` write.

| Status | HBIOS code | Meaning |
| --- | --- | --- |
| 00h | `ERR_NONE` | Success (writes are synced before returning) |
| F6h | `ERR_READONLY` | Write attempted on a read-only image |
| F7h | `ERR_IO` | Unmounted, AltairZ80 geometry, wrapping buffer or I/O error |
| FAh | `ERR_RANGE` | LBA out of range for the mounted image |
| FFh | `ERR_UNDEF` | Missed bus grant |

## External expanders

Use command `80h + 8 × chip + 4 × bank + register` for chip 1–7,
bank A = 0 or B = 1. Read or write one DATA byte.

| Register offset | Read | Write |
| --- | --- | --- |
| 0 | Direction, 1 = output | Direction |
| 1 | Pin levels | Output latch |
| 2 | Pull-up mask | Pull-up mask |
| 3 | Input inversion mask | Input inversion mask |

For example, command 89h accesses chip 1 bank A pins. Preload
the output latch before enabling outputs. Chip 0 is private to the
firmware. Its commands 80h–87h are invalid. Reserved SPI select bits
are protected against GPIO writes.

### SPI transfer (03h)

Send a selection byte, encoded length (zero means 256 bytes), then the two-byte
buffer address. Read status (zero on success). The firmware exchanges the
buffer in place. Status 02h indicates invalid selection or span, and 04h
indicates an unreserved header. Selection bits 0–2 specify the expander address
(1, 3, 5 or 7), bits 3–4 select header SPI1–4, and bit 5 selects 10 MHz instead
of 156.25 kHz on stock Rev 6. Bits 6–7 must be zero. Check the corresponding
reserved pin mask in SYSINFO before using a header. See the [SPI headers] for
wiring.

## Native PRG ABI

The six-byte header precedes the executable payload. Both addresses
are 16-bit little-endian Z80 addresses in the initial bank mapping.

| File offset | Size | Contents |
| --- | ---: | --- |
| 0 | 1 | Magic byte A5h (`Z8C_PRG_MAGIC`) |
| 1 | 1 | Initial bank settings (`Z8C_PRG_BANKS` defaults to 10h) |
| 2 | 2 | Load and entry address |
| 4 | 2 | Argument area address, or zero to omit argument delivery |
| 6 | Rest | Program image |

The low nibble of the bank byte selects the 32 KiB RAM page at
0000h–7FFFh. The high nibble selects the page at 8000h–FFFFh. On the
512 KiB CPU/RAM board the byte is written to the bank register at 78h.
On the 512 KiB ROM/RAM board each page `n` selects two 16 KiB RAM
pages, `20h + 2*n` and `21h + 2*n`, in the corresponding pair of
windows. Unbanked 64 KiB RAM accepts 10h, the default mapping.

The loader selects the mapping from the header independently of the
monitor's `base` setting, then copies the payload into it. The payload
must contain at least one byte and fit through FFFFh. An entry of 0000h
starts directly at reset. For entries from 0003h through FFFFh the
loader writes `JP entry` at 0000h–0002h. Entries 0001h and 0002h are
invalid. Programs selecting the same RAM page in both windows must
account for the aliases, including the reset vector and stack.

When the argument address is nonzero, reserve `Z8C_ARG_SIZE` (257)
contiguous guest bytes, comprising one count byte and space for 256
bytes of strings, including their NUL terminators. The count includes
the requested program name as the first token. The loader fills the
argument area after loading the image, so it can be within the payload
or in scratch RAM. The program is responsible for reserving that space.
The area must fit through FFFFh and avoid the reset jump if one is
required. The guest owns the area after launch and may reuse it.
A debugger pause leaves the RAM intact. CTRL command 1Bh is reserved.

Monitor memory commands use `base` and can change the active mapping.
Restore the guest's mapping before resuming a paused program when a
memory command selected different banks. For example, on the CPU/RAM
board, `out 78 93` restores bank byte 93h. On the ROM/RAM board use
`out 7c 1`, `out 78 26`, `out 79 27`, `out 7a 32` and `out 7b 33`.
These examples assume the program has kept its initial mapping. Use
matching firmware and rebuilt PRGs for this header format.

## Native FAT files and directories (30h–4Fh)

Four file handles (0–3) and two directory handles (0–1) belong to the
guest session. When native FAT is disabled, requests return
FR_NOT_ENABLED. Use zero-terminated paths of at most 63 characters,
relative to the current SD directory or absolute from the root.

### File operations

All operands and replies below use DATA unless specified. Addresses
and counts are two bytes and positions and file sizes four bytes.

| Command (hex) | Operands | Reply |
| --- | --- | --- |
| 30 OPEN | Path address, mode | Handle or error, size |
| 31 CLOSE_ALL | None | Status |
| 32 SET_BUFFER | Address | None |
| 33 SET_LENGTH | Byte count | None |
| 34 SEEK | Handle, absolute position | Status, actual position |
| 35 TRUNC | Handle | Status |
| 36 SYNC | Handle | Status |
| 40–43 READ | None | Outcome, actual byte count |
| 44–47 WRITE | None | Outcome, actual byte count |
| 48–4B CLOSE | None | Status |

Add the validated file handle to the base opcode for READ, WRITE
and CLOSE. OPEN returns a handle on success, or 80h OR the FatFs
error. Check FFh separately for a missed grant.

Set the shared buffer and length before transferring. They remain
valid across calls, files and changes to file position. Starting a
setter invalidates only that field until the high byte arrives.
An unset field or wrapping buffer returns FR_INVALID_PARAMETER.
An invalid handle returns FR_INVALID_OBJECT. Both transfer zero
bytes. CLOSE_ALL tries every close and reports the first failure.

| Outcome | Meaning |
| --- | --- |
| 00h | Full success, including zero-length requests |
| FEh | Successful nonempty short read |
| FDh | End of file on a nonzero read |
| FatFs error | Failure, possibly with a partial transfer |
| FFh | Missed bus grant |

A full transfer requires one CTRL write and one DATA read. Use the
requested count on success, or consume the optional actual count.
Short writes report an error. Count only bytes accepted on writes
and bytes delivered to RAM on reads. Check SYNC or CLOSE after writing.

### Path and directory operations

| Command (hex) | Operands | Reply |
| --- | --- | --- |
| 37 STAT | Path, record address or zero | Status |
| 38 OPENDIR | Path, record address | Handle or error |
| 39 CHMOD | Path, attributes, mask | Status |
| 3A GETFREE | None | Status, free KiB (4), sectors per cluster (2) |
| 3B MKDIR | Path | Status |
| 3C UNLINK | Path | Status |
| 3D RENAME | Old path, new path | Status |
| 3E CHDIR | Path | Status |
| 3F GETCWD | Destination, capacity (1) | Status, length excluding NUL (1) |
| 4C–4D READDIR | None | Outcome |
| 4E–4F CLOSEDIR | None | Status |

OPENDIR binds the nonzero metadata address to the allocated handle.
Add the validated directory handle to the opcode for READDIR or
CLOSEDIR. READDIR returns 00h for an entry, FDh at end (with an
empty record), or a FatFs error. Ignore the record on failure.

Both STAT and READDIR write this 22-byte metadata record:

| Offset | Field |
| --- | --- |
| 0–3 | Size in bytes |
| 4–5 | FAT modification date |
| 6–7 | FAT modification time |
| 8 | Attributes |
| 9–21 | Zero-terminated 8.3 name |

STAT with a zero record address checks the path without copying
metadata. OPENDIR requires space for the whole record.

### FAT modes, attributes, and protection

Combine read (`FA_READ = 0x01`) and/or write (`FA_WRITE = 0x02`) with one open
method in the OPEN flags.

| `FA_*` open method | Hex | Behavior |
| --- | --- | --- |
| `OPEN_EXISTING` | 00 | Open an existing file. |
| `CREATE_NEW` | 04 | Create a file and fail if it already exists. |
| `CREATE_ALWAYS` | 08 | Create or truncate a file. |
| `OPEN_ALWAYS` | 10 | Open or create a file. |
| `OPEN_APPEND` | 30 | Open or create a file and position it at the end. |

Attribute bits `AM_RDO`, `AM_HID`, `AM_SYS`, `AM_DIR`, and `AM_ARC` have hex
values 01, 02, 04, 10, and 20. CHMOD accepts read-only, hidden, system, and
archive bits in the change mask.

The native file API rejects opens and mutations of mounted disk images,
including alternate spellings of the mounted path. A writable
native file handle reserves the file against other native handles and against
standalone BDOS and CP/NET file access. A native reader can share the file with
CP/M readers and blocks conflicting writes, renames, deletes, and attribute
changes until it closes. Opening a native reader first flushes and closes a
cached CP/M writer for that file. The check uses the FAT directory entry to
recognize aliases and empty files.

### FatFs status codes

Codes below are decimal. Native FAT operations propagate applicable FatFs
errors as well as service-level validation results.

| Code | `FRESULT` | Meaning |
| ---: | --- | --- |
| 0 | `FR_OK` | Success. |
| 1 | `FR_DISK_ERR` | Device or disk I/O failed. |
| 2 | `FR_INT_ERR` | Internal filesystem error. |
| 3 | `FR_NOT_READY` | Device unavailable. |
| 4 | `FR_NO_FILE` | File missing. |
| 5 | `FR_NO_PATH` | Directory missing or path unusable as a directory. |
| 6 | `FR_INVALID_NAME` | Invalid name or unterminated path. |
| 7 | `FR_DENIED` | Access denied, mounted image protected, or filesystem full. |
| 8 | `FR_EXIST` | Destination exists. |
| 9 | `FR_INVALID_OBJECT` | Invalid or closed object handle. |
| 10 | `FR_WRITE_PROTECTED` | Volume is write-protected. |
| 11 | `FR_INVALID_DRIVE` | Invalid volume or export drive. |
| 12 | `FR_NOT_ENABLED` | Native FAT disabled or no filesystem work area. |
| 13 | `FR_NO_FILESYSTEM` | No recognized FAT filesystem. |
| 14 | `FR_MKFS_ABORTED` | Format aborted. |
| 15 | `FR_TIMEOUT` | Filesystem lock timed out. |
| 16 | `FR_LOCKED` | Conflicting open handle. |
| 17 | `FR_NOT_ENOUGH_CORE` | FatFs could not allocate its work buffer. |
| 18 | `FR_TOO_MANY_OPEN_FILES` | Service handle table is full. |
| 19 | `FR_INVALID_PARAMETER` | Invalid buffer or command parameter. |

- [FatFs handler]
- [Request engine and record declarations]
- [FatFs definitions]

## Update programs from older firmware

This section is for programs that use the ports directly. Rebuild programs
that use the assembly library with the matching version.

Port 07h and the old 12-byte request area at FEF0h have been retired.
Rebuild programs that used mailbox selection, arguments, native FAT
or BDOS. Earlier calendar commands use FEh for RTC access. Serial
bytes continue to use the four ACIA port pairs.

### I/O expander programs

Rebuild direct-port programs for the new chip, bank and register
encoding. The monitor's IOX commands retain their existing syntax.
Replace old timer selectors with the millisecond commands. Use
SYSINFO to check serial routes and reserved pins.

[SPI headers]: ../hardware/io-expander.md#spi-connectors
[FatFs handler]: ../../firmware/lib/emulation/fat/fat.c
[Request engine and record declarations]:
  ../../firmware/lib/emulation/fat/fat.h
[FatFs definitions]: ../../firmware/lib/fatfs/ff.h
[assembly library]: guest-assembly.md
[I/O port reference]: io-ports.md
[BDOS service reference]: bdos-service.md
