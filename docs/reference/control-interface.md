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

| Opcodes | Service |
| --- | --- |
| `00h` | Cancel pending request or unread reply |
| `01h` | [SYSINFO (`01h`)](#sysinfo-01h) — 16-byte capability and route snapshot |
| `02h–05h` | [System commands (`02h–05h`)](#system-commands-02h05h) — `DISK_INFO`, `SPI_XFER`, `GET_SPEED`, `SET_SPEED` |
| `10h–17h` | [Timer and RTC commands (`10h–17h`)](#timer-and-rtc-commands-10h17h) (`16h` reserved) |
| `20h–2Fh` | [Raw block disk commands (`20h–2Fh`)](#raw-block-disk-commands-20h2fh) — 512-byte reads and writes |
| `30h–4Fh` | [Native FAT files and directories (`30h–4Fh`)](#native-fat-files-and-directories-30h4fh) |
| `50h–57h` | Shared BDOS / CP/NET file service — see the [BDOS service reference] |
| `88h–BFh` | [External expanders](#external-expanders) — MCP23S17 chips 1–7 GPIO |

## Control transactions

Before using the interface, probe it once: write `01h` to `CTRL`, check that
reading `CTRL` returns `10h` (16 bytes), and require the first three `DATA`
bytes to be `5Ah`, `38h`, `02h` (`Z8`, control interface revision 2).

Each subsequent command follows the cycle below.

1. Write the command opcode to `CTRL`.
2. Send operands to `DATA` in the listed order, low byte first for words and
   long words. The final operand (or the `CTRL` write for zero-operand
   commands) triggers execution.
3. Read the reply from `DATA`. Reading `CTRL` reports the remaining operand
   and reply bytes; an early `DATA` read returns `FFh`.

```mermaid
stateDiagram-v2
    accTitle: Control interface per-command transaction states
    [*] --> Idle
    Idle --> Operands: OUT CTRL (cmd with operands)
    Idle --> Execute: OUT CTRL (0-operand cmd)
    Operands --> Operands: OUT DATA (next operand)
    Operands --> Execute: OUT DATA (final operand)
    Execute --> Reply: sync / DMA done (or FFh on missed grant)
    Execute --> Idle: 0-reply cmd
    Reply --> Reply: IN DATA (next reply byte)
    Reply --> Idle: IN DATA (last reply byte)
    Operands --> Idle: OUT CTRL 00h (cancel)
    Reply --> Idle: OUT CTRL 00h (cancel)
```

A new non-zero `CTRL` write from any state discards the incomplete request or
unread reply and begins that command. Unknown or reserved opcodes (`16h`,
`80h–87h`, and so on) behave like `00h` cancel: subsequent `DATA` reads return
`FFh` and `DATA` writes are ignored. External expander opcodes (`88h–BFh`) are
bidirectional: writing `CTRL` prepares one byte and the first `DATA` access
selects read (`IN DATA`) or write (`OUT DATA`).

On a missed bus grant for multi-byte replies, byte 0 is `FFh` and trailing
bytes are `00h` (except BDOS `50h–57h`, which return `FF 01 00`). Check status
before starting the next operation; the next command replaces any missed-grant
`FFh`. Never retry an uncertain write automatically.

Keep every DMA address span in the current 64 KiB mapping. An end
address of 10000h is valid. Protect sequences from interrupt handlers
that also use the control pair, including any reusable settings.

Monitor suspension preserves open handles, configured addresses and
pending results. Normal exit or reset releases resources and resets
control state. End a RomWBW session before changing disk mounts.

## SYSINFO (01h)

Read 16 `DATA` bytes (offsets are decimal).

| Offset | Size | Field |
| --- | ---: | --- |
| `0–2` | 3 | Identification: `5Ah`, `38h`, `02h` (`Z8`, control interface revision 2) |
| `3–4` | 2 | Feature word, little-endian (bits `8–15` are zero) |
| `5–8` | 4 | ACIA0–3 routes (`FFh` when ports `10h–17h` are outside J4 coverage) |
| `9–15` | 7 | Reserved `GPB4–7` SPI select masks for external IOX chips `1–7` |

The low byte of the feature word (offset `3`) reports active capabilities:

| Bit | Mask | Constant | When set |
| ---: | --- | --- | --- |
| 0 | `01h` | `CTRL_FEAT_NATIVE_FAT` | Native FAT commands (`30h–4Fh`) compiled in (`FEAT_NATIVE_FAT=1`) |
| 1 | `02h` | `CTRL_FEAT_BDOS_FAT` | Standalone ZSDOS session active and `FEAT_BDOS_FAT=1` |
| 2 | `04h` | `CTRL_FEAT_CPNET_FAT` | Non-standalone session active and `FEAT_CPNET_FAT=1` |
| 3 | `08h` | `CTRL_FEAT_BLOCK_DISK` | Raw 512-byte block disk commands (`20h–2Fh`) compiled in (`FEAT_BLOCK_DISK=1`) |
| 4 | `10h` | `CTRL_FEAT_FLOPPY` | Altair floppy enabled (`FEAT_SIMH_FLOPPY=1`) and ports `08h–0Ah` within J4 coverage |
| 5 | `20h` | `CTRL_FEAT_SIMH_PSEUDO` | SIMH pseudo-device enabled (`FEAT_SIMH_PSEUDO=1`) and port `FEh` within J4 coverage |
| 6 | `40h` | `CTRL_FEAT_SPI` | At least one odd external IOX chip (`1, 3, 5, 7`) has reserved `GPB4–7` SPI pins |
| 7 | `80h` | `CTRL_FEAT_RTC` | Board RTC driver compiled in (`FEAT_RTC=1`) |

Each route byte uses the low nibble for input and the high nibble for output.
Values `0–3` mean detached, UART0, UART1, and file (for example, `11h` routes
both directions to UART0). Disabled ACIA ports report `FFh`.

## System commands (02h–05h)

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 02h DISK_INFO | Unit number (0–7) | Four-byte block count, flags byte |
| 03h SPI_XFER | Selection byte, length (0 = 256), buffer address (2) | Status (1) |
| 04h GET_SPEED | None | CPU frequency in kHz (2) |
| 05h SET_SPEED | Requested CPU frequency in kHz (2) | None |

`DISK_INFO` returns a five-byte disk record synchronously without DMA
(zeroed when the unit is unmounted, holds a floppy, is out of range or
`FEAT_BLOCK_DISK=0`). Each record begins with a four-byte little-endian count
of usable 512-byte blocks followed by a flags byte: bit 0 usable by RomWBW,
bit 1 read-only, bit 3 clipped capacity. Raw capacity is limited to 2,097,152
blocks.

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

## Raw block disk commands (20h–2Fh)

Add the physical unit number (0–7, corresponding to monitor slots 0–7 /
`A:`–`H:`) to `20h` for a 512-byte read or `28h` for a 512-byte write.

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 20h–27h BLOCK_READ | Four-byte LBA, two-byte buffer address | HBIOS status (1) |
| 28h–2Fh BLOCK_WRITE | Four-byte LBA, two-byte buffer address | HBIOS status (1) |

Block reads and writes commit when the sixth operand byte arrives, mask bit
31 of the LBA (HBIOS's LBA flag) and require the entire 512-byte span to fit
within the mapped 64 KiB RAM (`0000h–FE00h`). Issuing a native block command
cancels any pending staged `FDh` write.

| Status | HBIOS code | Meaning |
| --- | --- | --- |
| 00h | `ERR_NONE` | Success (writes are synced before returning) |
| F6h | `ERR_READONLY` | Write attempted on a read-only image |
| F7h | `ERR_IO` | Unmounted, floppy mounted, wrapping buffer or I/O error |
| FAh | `ERR_RANGE` | LBA out of range for the mounted image |
| FFh | `ERR_UNDEF` | Missed bus grant |

## Native PRG ABI

A six-byte header precedes the executable payload. Both addresses are 16-bit
little-endian Z80 addresses in the initial bank mapping.

| Offset | Size | Field |
| --- | ---: | --- |
| `0` | 1 | `Z8C_PRG_MAGIC` (`A5h`) |
| `1` | 1 | `Z8C_PRG_BANKS` (default `10h`): low nibble selects `0000h–7FFFh`, high nibble selects `8000h–FFFFh` |
| `2–3` | 2 | Load and entry address, little-endian |
| `4–5` | 2 | Argument buffer address, little-endian (`0000h` omits argument delivery) |

See [boot and bank switching] for how `MM_Z80CTRL` and `MM_Z2` map the two
32 KiB page nibbles. Flat 64 KiB (`MEM_64K`) systems accept only
`banks = 10h`.

The loader selects the mapping from the header independently of the
monitor's `base` setting, then copies the payload into it. The payload
must contain at least one byte and fit through FFFFh. An entry of 0000h
starts directly at reset. For entries from 0003h through FFFFh the
loader writes `JP entry` at 0000h–0002h. Entries 0001h and 0002h are
invalid. Programs selecting the same RAM page in both windows must
account for the aliases, including the reset vector and stack.

When the argument address is nonzero, it must be `FEFFh` or lower so the
`Z8C_ARG_SIZE` (257) contiguous guest bytes fit through `FFFFh`, with at least
one argument token. The area comprises one count byte and space for 256
bytes of strings, including their NUL terminators. The count includes
the requested program name as the first token. The loader fills the
argument area after loading the image, so it can be within the payload
or in scratch RAM. The program is responsible for reserving that space.
The area must avoid the reset jump if one is required. The guest owns the
area after launch and may reuse it. A debugger pause leaves the RAM intact.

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
and CLOSE. `OPEN` (`30h`) and `OPENDIR` (`38h`) return a handle (`0–3` or
`0–1`) on success, or `80h | FRESULT` on error. On failure, `OPEN`, `SEEK`,
`GETFREE`, and `GETCWD` zero their trailing result fields. Check FFh
separately for a missed grant.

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
Short writes return `FR_DENIED` (`07h`) with the actual accepted byte count
in bytes 1–2. Count only bytes accepted on writes and bytes delivered to RAM
on reads. Check SYNC or CLOSE after writing.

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

OPENDIR binds the nonzero metadata address to the allocated handle and returns
`80h | FRESULT` on error. `CHDIR` (`3Eh`) changes the current working
directory shared with the monitor. Add the validated directory handle to the
opcode for READDIR or CLOSEDIR. READDIR returns 00h for an entry, FDh at end
(with an empty record), or a FatFs error. Ignore the record on failure.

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

Combine read (`FA_READ = 01h`) and/or write (`FA_WRITE = 02h`) with one open
method in the OPEN flags.

| `FA_*` open method | Hex | Behavior |
| --- | --- | --- |
| `OPEN_EXISTING` | 00h | Open an existing file. |
| `CREATE_NEW` | 04h | Create a file and fail if it already exists. |
| `CREATE_ALWAYS` | 08h | Create or truncate a file. |
| `OPEN_ALWAYS` | 10h | Open or create a file. |
| `OPEN_APPEND` | 30h | Open or create a file and position it at the end. |

Attribute bits `AM_RDO`, `AM_HID`, `AM_SYS`, `AM_DIR`, and `AM_ARC` have hex
values `01h`, `02h`, `04h`, `10h`, and `20h`. CHMOD accepts read-only, hidden,
system, and archive bits in the change mask.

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

## External expanders

External MCP23S17 chips 1–7 use command bytes `88h–BFh`. Write the command to
`CTRL` to select the register; the first `DATA` access performs either a
one-byte read or a one-byte write.

| Bits | Field | Values |
| --- | --- | --- |
| `7–6` | Prefix | `10b` (command range `88h–BFh`) |
| `5–3` | `chip` | `1–7` (chip `0`, `80h–87h`, is private to firmware) |
| `2` | `bank` | `0` = Bank A, `1` = Bank B |
| `1–0` | `reg` | `0–3` (register offset below) |

| Register offset | Read | Write |
| --- | --- | --- |
| 0 | Direction, 1 = output | Direction |
| 1 | Pin levels | Output latch |
| 2 | Pull-up mask | Pull-up mask |
| 3 | Input inversion mask | Input inversion mask |

For example, command `89h` accesses chip 1 bank A pins. Preload the output
latch before enabling outputs. Reserved GPB4–7 SPI chip-select pins remain
driven high as outputs on GPIO writes (`OLATB` bits forced high; `IODIRB`,
`GPPUB`, and `IPOLB` bits forced low).

### SPI transfer (03h)

Send a selection byte, encoded length (`0` means 256 bytes), then the two-byte
buffer address. Read status (`00h` on success). The firmware exchanges the
buffer in place and accepts only odd chips (`1, 3, 5, 7`). Status `02h`
indicates invalid selection or span, and `04h` indicates an unreserved header.

| Bits | Field | Values |
| --- | --- | --- |
| `7–6` | Reserved | Must be `00b` |
| `5` | Clock speed | `0` = `156.25 kHz`, `1` = `10 MHz` on stock Rev 6 (restores `SPI_FAST` afterward) |
| `4–3` | Header select | `0–3` selecting `SPI1–4` (`GPB4–7`) |
| `2–0` | `chip` | Odd external IOX chip (`1, 3, 5, 7`) |

Check the corresponding reserved pin mask in SYSINFO before using a header.
See the [SPI headers] for wiring.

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
[boot and bank switching]: ../developer/romwbw-port.md#boot-and-bank-switching
