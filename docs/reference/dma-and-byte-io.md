# Native control interface and byte I/O

Z80 programs ask the AVR for services through two I/O ports. CTRL (05h)
selects a command and DATA (06h) carries its operands and results. This
page describes control interface revision 1. That number is separate from
the board revision. DMA still transfers file and sector contents
between guest RAM and the AVR. The control pair carries request and
result fields directly. Use matching firmware, native programs, ZSDOS
and RomWBW, including both CP/NET requesters.

<a id="make-a-dma-transaction"></a>
<a id="move-the-mailbox-0x1a"></a>
<a id="read-results"></a>

## Control transactions

1. Write 01h to CTRL and check that reading CTRL returns 35h (53 decimal),
   the length of the reply. Read the first three DATA bytes and require
   5Ah, 38h and 01h (`Z8`, control interface revision 1).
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

## Default ports

The dispatcher uses the low eight address bits. Use J4 pins 11–12 on
Rev 6 for all I/O addresses. Selecting only `00h–3Fh` keeps the console,
floppy and control ports active and lets the external bank switch and video
hardware complete their I/O cycles directly. It disables SIMH hard disks
and the pseudo-device. If you move an emulated port, the jumper must
still cover its address.

- [J4 jumper settings]

| Ports (hex) | Use |
| --- | --- |
| 05 / 06 | `z80ctrl` CTRL and DATA. |
| 08 / 09 / 0A | `floppy` block. Optional Altair 88-DISK status / control / data. A write to 08 selects the drive. |
| 10 / 11 | ACIA0, UART0 console. |
| 12 / 13 | ACIA1, auxiliary serial or reader/punch, detached at startup. |
| 14 / 15 | ACIA2, unattached until opened with `attach`. |
| 16 / 17 | ACIA3, unattached until opened with `attach`. |
| 00–04, 07, 0B–0F, 18–3F | No default firmware assignment in Quadrant 0. |

All four serial pairs remain available with `FEAT_SIMH_FLOPPY=0`.

| Ports (hex) | Compatibility |
| --- | --- |
| 0B–0F | Former assignments were file DMA (0B), BDOS and CP/NET DMA (0C), serial CP/NET (0D–0E), and the SC737-compatible timer (0F). Standalone BDOS, native files, and CP/NET now share CTRL and DATA. |
| 40–41, 80–81 | Legacy ACIA addresses. Set `ACIA_BASE` to 40h or 80h and select a matching `/WAIT` range. All four pairs move together. |
| 78–7C | External bank-switch hardware (`MEM_BANK_BASE`, default `78h`, autodetected when `FEAT_BANKING=1`). The ROMless `MM_Z80CTRL` and regenerated AltairZ80 CP/M 3 configurations use `78h`. |
| A9–AA | MSX keyboard column and row (`MSX_KEY_BASE`, default `A9h`, when `FEAT_MSX_KEY=1`). Disabled when outside the active J4 `/WAIT` range. |
| FD | SIMH raw hard disk controller (`FEAT_SIMH_HDSK=1`). |
| FE | SIMH003 pseudo-device (`FEAT_SIMH_PSEUDO=1`). |
| BE–BF, FF | Autodetected TMS9918A video ports (`FEAT_TMS9918=1`) and configured SN76489 sound port (`SN76489_PORT`, default `FFh`, when `FEAT_SN76489=1`). |

### SIMH pseudo-device (FEh)

The stock firmware includes the SIMH003 pseudo-device. Each
command begins with an OUT to FEh. All following parameters and reply
bytes also use FEh. Multi-byte numbers are little-endian.

| Command (hex) | Following I/O |
| --- | --- |
| 00 | Print monotonic milliseconds on the console. |
| 01 / 02 / 0F | Push a start time / print elapsed milliseconds and pop / print elapsed without popping. Stack depth is ten. |
| 03 / 04 / 05 | Rewind ACIA1 reader / attach input and read status / detach input. |
| 06 | Read the NUL-terminated version `SIMH003`. |
| 07 / 09 | Read six BCD ZSDOS bytes (YY MM DD HH MM SS) / five CP/M 3 bytes (day number since 1978-01-01, starting at 1, followed by BCD HH MM SS). |
| 08 / 0A | Set the board RTC. Write the 16-bit guest address of the corresponding clock record, low byte first. |
| 0B / 0D / 12 | Unsupported banking queries. Reply with zero. |
| 0C | Consume and ignore the legacy bank selector byte. |
| 0E | Reset the parser, filename enumeration, timer stack and command-tail address. |
| 10 / 11 | Attach ACIA1 output and read status / detach output. |
| 13 / 14 | Ignore legacy CPU type requests. |
| 15 / 16 | Start / stop periodic interrupts. |
| 17 / 18 | Write the 16-bit period in milliseconds / write a 16-bit handler address that the firmware ignores. |
| 19 / 1A | Reset stopwatch / read latched 16-bit elapsed milliseconds. |
| 1B | Legacy idle command. Returns immediately. |
| 1C / 1D | Read path separator / read successive NUL-terminated wildcard matches, ending with an empty name. |
| 1E | Consume a NUL-terminated URL and return a zero availability byte. |
| 1F / 20 | Read / write 16-bit CPU frequency in kHz. Zero selects maximum speed. |
| 21 | Write interrupt source number (0–31), then the Z80 acknowledge byte. |
| 22 | Write the four-byte command-tail address (upper two bytes must be zero). |

Finish writing the parameters before issuing another command. If a
parameter is due, even `0Eh` counts as data. The FEh reset preserves
the stopwatch, CPU speed, tape attachments and interrupts.

Both formats use the same board RTC as the monitor's `date` command,
standalone ZSDOS and FAT timestamps. **Commands 08h and 0Ah change the
board clock.** The change survives guest exit and Z80 reset. Older firmware
kept a separate temporary offset for each format. Remove any test writes
that relied on those offsets before running a guest on this firmware.

The ZSDOS format supports 2000–2077. CP/M 3 supports 2000–2099 (day numbers
8036–44560). Reads latch one snapshot and return all zeros for an unavailable
clock or a date outside the requested range. The firmware rejects invalid
BCD, impossible dates, out-of-range years and records that wrap past FFFFh.
It calculates the weekday from the date. The setters return no status.
Read the clock back with 07h or 09h to verify a change.

The stopwatch wraps at 65536 ms. The monotonic counter uses the AVR 100 Hz SD
timer and its fractional tick, with the nominal timer rate subject to
AVR prescaler rounding.

For command `20h`, the firmware divides the AVR clock in kHz by the
requested frequency, rounds the divider to an integer and limits it to
2–255. A request of zero selects divider 2. Read back the resulting
frequency with `1Fh`. Guest exit or Z80 reset restores the original divider.

The regenerated AltairZ80 CP/M 3 BIOS uses the native two-window 512 KiB
RAM mapper on port 78h. It keeps physical page 1 mapped at 8000h–FFFFh,
selecting page 0 or pages 2–15 below 8000h for logical banks 0–14. The
bank-switch routine executes in common RAM.

On a physical Z80, the periodic request asserts /INT and supplies FFh on
interrupt acknowledge. The guest must install its interrupt vector or
trampoline to reach its handler. Command 18h consumes the address for
SIMH compatibility. The interval defaults to 100 ms, including when set to
zero. Changing the interval schedules the next periodic interrupt from
the time of the change. Any pending request remains pending.
Software requests follow the periodic request, lowest source number first.
Multiple requests for one source coalesce. IM 0, IM 1 and IM 2
follow the Z80's interrupt rules. These requests require hardware-clock
execution and all-I/O wait coverage.

#### SIMH files and paper tape

Commands `04h`, `10h` and `1Dh` use a CP/M command tail at `0080h`.
To move it, send `22h` and a four-byte little-endian address. The upper
word must be zero and the low word must be below `FFFFh`. An invalid
address leaves the previous selection in place.

The low seven bits of the first byte count the leading space and up to
126 bytes of path or pattern. The firmware skips the space and reads the
path without a terminator. Keep the entire tail in mapped RAM. Paths start
at the SD root, even without a leading slash. Backslashes become slashes.
Omit drive letters, colons, spaces, control characters and `..` components.
End with a filename or pattern.

For a wildcard search, send `1Dh` and read NUL-terminated matches until
you get an empty name. Each match includes the supplied directory prefix.
You can also send `1Dh` before each name, as `z8c_simh_find` does.
Use `0Eh` to abandon the search before starting another one.

For the ACIA1 reader, `04h` opens an existing input file. For the punch,
`10h` creates or **truncates** the output file. Read FEh once for status,
zero on success or one on failure. Either command can replace a file
attached to that direction, but fails if the direction uses a UART.
Transfer data through the [ACIA1 ports](#acia-serial-ports). Guest exit
and Z80 reset close files attached through FEh.

#### Read the clock in MBASIC

Save this program as `CLOCK.BAS` alongside `MBASIC.COM`. From that directory at
the monitor, run `mbasic clock.bas`.

```basic
10 DEF FNT$(X)=RIGHT$("0"+HEX$(X),2)
20 OUT 254,7
30 FOR I=1 TO 6: T(I)=INP(254): NEXT I
40 IF T(2)=0 THEN PRINT "Cannot read the clock.": SYSTEM
50 PRINT FNT$(T(4));":";FNT$(T(5));":";FNT$(T(6))
60 SYSTEM
```

Port 254 is FEh. Command 7 captures the whole calendar. Read all six bytes
in order, even if you only want the time. A zero month means the clock is
unavailable. Each BCD byte holds two decimal digits, so printing it as two
hexadecimal digits gives the correct time, including leading zeros.

#### Read the clock in Turbo Pascal

Save this program as `CLOCK.PAS` in your Turbo Pascal directory. Start `turbo`
from that directory, choose Run and enter `CLOCK` when prompted for the work
file.

```pascal
program Clock;
var t: array[1..6] of byte;
    i: integer;
begin
  Port[$FE] := 7;
  for i := 1 to 6 do t[i] := Port[$FE];
  if t[2] = 0 then WriteLn('Cannot read the clock.')
  else begin
    for i := 4 to 6 do begin
      if i > 4 then Write(':');
      Write(t[i] div 16, t[i] mod 16)
    end;
    WriteLn
  end
end.
```

### SIMH hard disk controller (FDh)

The stock firmware includes HDSK independently of the FEh pseudo-device.
HDSK units 0–6 map to monitor image slots 1–7. For RomWBW,
mount a raw hard disk with `mount B: HD0.IMG`. The default geometry uses
512-byte blocks, 256 sectors per track and up to 8192 tracks. Requests are
bounded by the mounted file length. The z80ctrl RomWBW port supports all
seven units.

The BIOS determines how many HDSK units CP/M can use. The supplied
CP/M 2.2 disk maps units 0–1 to `I:` and `J:`. The supplied CP/M 3 disk
maps units 0–3 to `I:` through `L:`.

AltairZ80 hard disks use 8 MiB images with 2048 tracks, 4096 bytes per
track, six reserved tracks and 4096-byte allocation blocks. Each track
contains 32 sectors of 128 bytes. Select this geometry with
`mount B: I.DSK simh`. The monitor lists these mounts with the suffix
`HDSK SIMH`.

The 19-byte parameter reply contains the 17-byte DPB, with PSH and PHM
both zero at offsets 15 and 16, followed by the little-endian physical
sector size of 128 bytes. CP/M 3 reads these parameters on drive
selection. The geometry also supports CP/M 2.2.

| OUT command | Following I/O |
| --- | --- |
| 01 | Reset the command parser. |
| 02 / 03 | Read / write. OUT unit, zero-based sector, 16-bit zero-based track and 16-bit DMA address, then IN status (0 success, 1 failure). |
| 04 | With AltairZ80 support, OUT unit, then IN 19 bytes of disk parameters for an AltairZ80 or unattached unit. A mounted 512-byte hard disk returns error 01h instead. |

To recover from a partial command, write `01h` to FDh 32 times, as
RomWBW does. The controller treats the first bytes as any missing
parameters. The next reset byte clears the parser.

The final address OUT stages the guest-memory transfer while the AVR
owns the bus. The status IN accepts a write. A reset before that IN
cancels the staged write. Unmounting the target image also cancels the
request, even if another image replaces it in the same slot.
A read fills the guest buffer before the status IN.
Unknown media, out-of-range addresses, short transfers and write failures
return error status. A read or write must fit entirely in mapped 64 KiB
RAM.

Each 128-byte HDSK read uses the enclosing 512-byte card block. A write
reads the current block at status IN, replaces the selected record and
syncs the complete block using the disk-image block I/O routines.
RomWBW transfers one full block per request. Both geometries sync the
data before acknowledging the write, and unmounting syncs file metadata.

### ACIA serial ports

The base port reads status and writes control. The next port reads or writes
one byte. Poll bit 0 before reading and bit 1 before writing.

| Status bit | Meaning |
| --- | --- |
| 0 (RDRF) | Input is ready. A regular file stays ready and returns `1Ah` at EOF. |
| 1 (TDRE) | The UART has transmit space or an output file is attached. |
| 7 (IRQ) | RX-ready with receive interrupts enabled. This is a status flag only. |

With no attachments or active tape reader, reads fall through to external hardware
or return `FFh` on an undriven bus. With one direction attached, the
other normally reports no readiness. A direct read from a detached input
returns zero and writes to a detached output are discarded.

The [SIMH reader](#simh-files-and-paper-tape) has its own status rules.
At EOF it returns `1Ah` once, then clears RDRF until rewound or replaced.
In tape reader mode ACIA1 ignores the control bits and reports transmit
space even with no punch attached.

In ordinary ACIA mode, control bits 5–6 set to `40h`
suppress receive readiness. Bit 7 enables the receive IRQ flag. Writing both
low bits set requests a master reset. The first status read then returns zero
and clears reset, so the AltairZ80 CP/M BIOS can poll for transmit space
without a second control write. A new control write also replaces reset. The
control byte does not set the physical baud rate.

Use [`attach`][attach] to select UARTs or files and [`survey`][survey] to
inspect configured and detected peripherals. The four controls reset on normal
guest exit. Monitor attachments and file positions persist unless a guest
detaches or replaces them.

Rebuild native guests, ZSDOS and RomWBW together with the firmware. The old
serial ports at `00h–03h` are free. The programmable channel DMA opcodes
`18h` and `19h` are retired. For program-controlled file I/O use the native FAT calls.

<a id="z80ctrl-selectors"></a>

### SYSINFO (01h)

Read 53 DATA bytes, beginning with the three-byte identification.
All offsets are decimal.

| Offset | Size | Field |
| --- | ---: | --- |
| 0 | 3 | 5Ah, 38h, revision 01h |
| 3 | 2 | Feature word, little-endian |
| 5 | 4 | ACIA0–3 routes |
| 9 | 2 | UART0 and UART1 baud codes |
| 11 | 7 | Reserved GPB pins for IOX1–7 |
| 18 | 35 | Seven five-byte disk records |

Feature bits 0–6 indicate native FAT, standalone BDOS, CP/NET, HDSK,
floppy, SIMH pseudo-device and guest SPI respectively. All other bits
are zero. Availability depends on firmware features, active session
and J4 address coverage.

Each route byte uses the low nibble for input and the high nibble
for output. Values 0–3 mean detached, UART0, UART1 and file.
For example, 11h means both directions use UART0. Disabled ACIA ports
report FFh. Baud codes use the RomWBW five-bit encoding (19h for
115200). Unknown rates report FFh.

Each disk record begins with a four-byte little-endian count of usable
512-byte blocks. The fifth byte contains flags: bit 0 usable by
RomWBW, bit 1 read-only, bit 2 AltairZ80 geometry, bit 3 clipped
capacity. The physical FDh unit is the record index (0–6). An empty
record has five zero bytes. AltairZ80 media report only bit 2.
Raw capacity is limited to 2,097,152 blocks.

### Timer port access

| Command | DATA operands | DATA results |
| --- | --- | --- |
| 11h GET_MS | None | Four-byte writable millisecond timer |
| 12h SET_MS | Four-byte starting value | None |
| 13h UPTIME_MS | None | Four-byte monotonic milliseconds |

All counters wrap at 2³² milliseconds. UPTIME_MS is independent of
SET_MS. A program can read only the low two bytes when measuring
short intervals and start a new command to discard the upper bytes.

<a id="wait-one-second-in-mbasic"></a>

#### Wait one second in MBASIC

Write `OUT 5,19` and read two bytes with `INP(6)`. Combine them into
an unsigned 16-bit value, repeat the request and subtract the first
value modulo 65536. Wait until the difference reaches 1000.

### External expanders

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

#### SPI transfer (60h)

Send a selection byte, encoded length (zero means 256 bytes), then
the two-byte buffer address. Read status (zero on success). The
firmware exchanges the buffer in place. Status 02h indicates invalid
selection or span, and 04h indicates an unreserved header. Selection bits 0–2 specify
the expander address (1, 3, 5 or 7), bits 3–4 select header SPI1–4,
and bit 5 selects 10 MHz instead of 156.25 kHz on stock Rev 6.
Bits 6–7 must be zero.
Check the corresponding reserved pin mask in SYSINFO before using
a header. See the [SPI headers] for wiring.

#### Upgrading IOX programs

Rebuild direct-port programs for the new chip, bank and register
encoding. The monitor's IOX commands retain their existing syntax.
Replace old timer selectors with the millisecond commands. Use
SYSINFO to check serial routes and reserved pins.

## Retired DMA commands

Port 07h and the old 12-byte request area at FEF0h have been retired.
Rebuild programs that used mailbox selection, arguments, native FAT
or BDOS. Earlier calendar commands use FEh for RTC access. Serial
bytes continue to use the four ACIA port pairs.

<a id="native-program-arguments-0x13"></a>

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

<a id="native-fat-files-and-directories-0x300x41"></a>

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

## Shared BDOS service (0x50)

Standalone ZSDOS and the CP/NET requester use the same commands.
One resident client owns these settings for the session. The
firmware chooses the context from the active launch.

| Command (hex) | Operands | Reply |
| --- | --- | --- |
| 51 | FCB address (2 bytes) | None |
| 52 | DMA address (2 bytes) | None |
| 54, 55 | None | Sequential read or write result |
| 56, 57 | None | Random read or write result |
| 50 | Function byte, then function operands | Result |

Select an FCB address before using file functions and a DMA address
before transferring a record. DMA starts at 0080h. Starting either
setter invalidates that field until the high byte arrives. The
firmware reads the live FCB on each request. Each record contains 128
bytes. Neither selected address advances automatically.

For command 50h, write the function number (decimal unless marked)
and the following operands.

| Function | Further DATA operands |
| --- | --- |
| FFh | None (revision probe, returns 1 when available) |
| 13 | None (reset drive and address settings) |
| 14, 101 | Drive, zero-based |
| 15, 22 | User for ZSDOS, none for CP/NET |
| 16, 19, 23, 30, 35, 36, 99 | None |
| 17 | User, then current drive for CP/NET only |
| 18 | User for CP/NET, none for ZSDOS |
| 24, 27, 29 | None |
| 28 | Complete temporary write-protection mask |
| 37, 39 | Two-byte drive mask |
| 40 | None (random write with zero fill) |
| 45 | Error mode |
| 48, 98 | None |
| 80h, 81h, 105 | Clock address (2 bytes) |
| 103 | FAT timestamp address (2 bytes) |

Each call returns three DATA bytes. The first two contain the
little-endian BDOS result word. The third gives directory bytes
(0, 32 or 128), zero for other calls. A record caller normally reads
just the first byte. Read the second after FFh to check for an
extended error. Unavailable services and unknown functions return
FF 00 00. Invalid required addresses and missed grants return
FF 01 00. Never retry an uncertain write.

## Standalone ZSDOS

Applications enter at 0005h with the function in C and its operand in DE. Use
the matching seven-byte runtime header `Z8ZS`, revision 07h and a little-endian
load address. The bootstrap loads at F0FDh, the ZSDOS header at F100h, the CALL
5 target at F106h and the BIOS jump table at FF00h.

The I/O byte at `0003h` selects an ACIA number (0–3) for each device. Bits 0–1
select the console, 2–3 the reader, 4–5 the punch and 6–7 the list device. The
default `54h` uses ACIA0 for the console and ACIA1 for the other three. BDOS
functions 7 and 8 read and write the byte. ZSDOS keeps one buffered input byte
per console, including across changes to `0003h`. For example, `E4h` routes
console, reader, punch and list to ACIA0, ACIA1, ACIA2 and ACIA3 respectively.
Attach the required directions before starting a program. A request for a
detached direction waits indefinitely.

Console I/O, DMA and user selection, BDOS identification, function 36 record
arithmetic and the fixed-disk vector run on the Z80. ZSDOS functions 98 and 99
translate to 80h and 81h. They read and set the board RTC directly, within
the shared date range of 2000–2077. Their buffer holds six packed-BCD bytes
in year, month, day, hour, minute, second order. They return 01h on success
or FFh on failure. Function 102 returns FFh. For 103 the runtime sends the address of a four-byte
little-endian FAT date and time pair after selecting the FCB. [Direct launch
settings]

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
| `0xFF` | No matching entry, filesystem error, or invalid secondary buffer. |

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
| +9, +10 | AL0 `0xF0`, AL1 0, reserving four directory blocks. |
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
handles the CP/NET packet on the Z80. The AVR accepts the [shared BDOS request]
instead of the former packet send and receive opcodes C0h and C1h. Update both
requesters on an older [combo disk].

NDOS passes a request address in BC to SNDMSG. SNIOS submits at most one shared
BDOS call, saves the reply in 170 bytes of resident Z80 memory and copies it to
the address in BC on RCVMSG. A new send replaces the pending reply. An empty
receive or a wrapping address returns FFh. A successful receive consumes the
reply. The largest reply contains the header, one status byte, a 36-byte FCB
and a 128-byte record.

| Packet offset | Field | Use |
| --- | --- | --- |
| +0 | `fmt` | Request `0x00`, response `0x01`. |
| +1 | `did` | Destination node. Send to `0x00`. Replies target requester `0xFE`. |
| +2 | `sid` | Source node. Server replies use `0x00`. |
| +3 | `fnc` | Function number, echoed in the reply. |
| +4 | `siz` | Payload length minus one, `0x00–0xFF` for 1–256 bytes. |
| +5 onward | `msg` | Function-specific payload. |

Use one request and one receive at a time. The server drops packets with an
unexpected request format or destination. A guest restart discards a pending
reply. Send one zero payload byte for calls without an argument. Payload
offsets in the tables are relative to `msg` (packet +5).

An ordinary status uses zero for success and an opcode-specific logical result
such as `0xFF` for a missing file or directory entry. An extended error has
exactly two payload bytes, `0xFF` and a reason code. Common reasons are `01h`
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
| 18 | Placeholder at +0 and user at +1 | Continue the saved search. Regular results use the same format as 17. Exhaustion returns one `0xFF` byte. |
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
| 38, 39 | Two-byte little-endian drive mask | Status. Drive access acknowledges the mask. Drive free releases the selected files and searches. |
| 46 | Drive | Fixed three-byte little-endian count of 65,280 usable 128-byte records (`00 FF 00`). |
| 48, 98 | Placeholder or flag byte | Status. Sync or close the cached files on exported drives. |
| 64 | Eight password bytes | Local success. |
| 65 | Placeholder | Local success. |
| 70 | Compatibility byte | Status. The server acknowledges the compatibility byte. All closes release the FAT handle, and later I/O reopens the file from the FCB. |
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

[working monitor]: ../guides/monitor.md#run-your-first-program
[guest assembly library]: guest-assembly.md
[Bus dispatch]: ../../firmware/lib/bus/io.h
[DMA handler]: ../../firmware/lib/emulation/dma.c
[DMA declarations]: ../../firmware/lib/emulation/dma.h
[J4 jumper settings]: classic-jumpers.md#j4-io-wait-address
[attach]: monitor-commands.md#io-and-terminal
[survey]: monitor-commands.md#peripheral-survey
[SPI headers]: ../hardware/io-expander.md#spi-connectors
[System and argument handlers]: ../../firmware/lib/emulation/dma.c
[Manage exports]: ../guides/romwbw.md#manage-exports
[FatFs handler]: ../../firmware/lib/emulation/fat/fat.c
[Request engine and record declarations]: ../../firmware/lib/emulation/fat/fat.h
[FatFs definitions]: ../../firmware/lib/fatfs/ff.h
[Standalone COM launch]: ../developer/zsdos-runtime.md#bdos-control-requests
[Service declaration]: ../../firmware/lib/emulation/bdos/bdos.h
[Direct launch settings]: ../guides/cpm-on-fat.md#file-dates
[ZSDOS runtime and DPB]: ../../guest/zsdos.asm
[BDOS dispatch]: ../../firmware/lib/emulation/bdos/bdos.c
[BDOS file operations]: ../../firmware/lib/emulation/bdos
[shared BDOS request]: #shared-bdos-service-0x50
[combo disk]: ../developer/romwbw-port.md#cpnet-client-archives
[Resident driver]:
https://github.com/jblang/RomWBW/blob/fe343d991f0674f0e5569e3bb3cbc900e7eb2726/Source/CPNET/z80ctrl/snios.asm
[BDOS command declarations]: ../../firmware/lib/emulation/bdos/bdos.h
[Guest export test]: ../../guest/cpntest.asm
[CP/NET reference manual]:
https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf
[NDOS3 source]:
  https://github.com/durgadas311/cpnet-z80/blob/master/src/ndos3.asm
