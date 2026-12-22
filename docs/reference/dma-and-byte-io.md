# Port 0x07 DMA and byte I/O

Use this reference to write a Z80 driver for the z80ctrl firmware. Have a
[working monitor] and the default port assignments. The [guest assembly
library] provides wrappers for these interfaces.

## Make a DMA transaction

1. At startup, read port `07h` and check for `A5h`, the DMA ABI signature.
2. Put the command's input fields in the active 12-byte mailbox in mapped guest
   RAM. It defaults to `FEF0h–FEFBh`.
3. Write the opcode to port `07h`. The AVR takes the bus and completes the
   request before the Z80 resumes.
4. Read the result before the next caller reuses the mailbox.

Keep program data, the stack, and transfer buffers clear of those 12 bytes. A
secondary buffer at address `A` of length `N` must fit within 64 KiB
(`A + N <= 0x10000` using wider arithmetic). Keep its banks mapped through
completion. A caller that shares DMA with an interrupt handler must protect the
request from the first input store through the last result load. A port read
only reports the ABI signature.

Install matching firmware, DMA-using native programs, standalone `zsdos.bin`,
and RomWBW ROM and CP/NET client together. Older callers that send address
bytes immediately after a port read use an incompatible protocol. Existing CP/M
applications that use CALL 5 keep their application interface.

The following native program requests launch arguments and writes a result to UART0
through ACIA0. Save it as `guest/dmaprobe.asm` and build it from the host
repository root.

```asm
        org     0feh
        dw      0100h

        in      a, (07h)
        cp      0a5h
        jr      nz, failed
        ld      hl, 0200h
        ld      (mailbox + 2), hl
        ld      hl, 256
        ld      (mailbox + 4), hl
        ld      a, 13h           ; native launch arguments
        out     (07h), a
        ld      a, (mailbox)     ; status at +0
        or      a
        jr      nz, failed
        ld      hl, success
        jr      next_byte

failed:
        ld      hl, failure
next_byte:
        ld      a, (hl)
        or      a
        jr      z, done
        ld      b, a
wait_tx:
        in      a, (10h)
        bit     1, a            ; UART0 has TX space
        jr      z, wait_tx
        ld      a, b
        out     (11h), a
        inc     hl
        jr      next_byte
done:
        halt

mailbox: equ    0fef0h
success: db     "DMA OK", 13, 10, 0
failure: db     "DMA failed", 13, 10, 0
```

```sh
pio run -e host -t z80asm
firmware/.pio/build/host/z80asm/z80asm -o guest/dmaprobe.prg guest/dmaprobe.asm
```

On Windows, build with `-e host-win` and run
`firmware/.pio/build/host-win/z80asm/z80asm.exe` with the same arguments. Copy
`guest/dmaprobe.prg` to the root of the card and run it at the monitor.

```text
z80ctrl:/>break halt on
z80ctrl:/>break reset off
z80ctrl:/>dmaprobe
DMA OK
z80ctrl:/>
```

If the serial output is missing, check `survey` and the Rev 6 `J4` /WAIT range
for ports `07h`, `10h` and `11h`.

## Move the mailbox (0x1A)

Install matching firmware before using `SET_MB`. Older firmware can also
return `A5h` and interpret the address bytes as opcodes.

Write `1Ah`, the low address byte, then the high address byte to port `07h`.
The next two writes to that port always supply address bytes, even if either
matches an opcode. Reads always return `A5h` and leave the sequence alone. The
high byte completes the selection. The next write starts a new command.

The 12 bytes must fit in the 64 KiB mapping. Addresses `0000h–FFF4h` are valid.
Higher addresses leave the previous mailbox selected. The sequence has no
status reply and leaves RAM untouched. A Z80 reset cancels any partial
selection and restores `FEF0h`. Stopping and resuming in the debugger preserves
both the address and any partial selection.

All DMA services share this address, including FAT and BDOS. Prevent other
callers from writing port `07h` during the selection. If an interrupt handler
or operating system expects the original mailbox, protect the entire operation
until you have restored that address with another `SET_MB`.

## Read results

Mailbox offsets start at the active address. Every field is packed. Multi-byte
values are unsigned and little-endian. The Z80 guest supplies input fields to
the firmware, and the firmware returns output fields to the guest. A field can
serve both roles depending on the opcode. Initialize unused fields to zero and
the applicable output status to a sentinel, for example `0xFF`.

- FatFs and native arguments return status at mailbox **+0**. BDOS returns
  a word at **+7**.
- An invalid secondary buffer can return an error in the mailbox. Address zero
  is RAM unless a command explicitly treats it as an omitted pointer.
- An unsupported opcode is ignored and leaves the mailbox unchanged. The
  probe magic identifies the transport.
- If the bus request times out, the firmware prints a diagnostic and skips the
  deferred handler. A status sentinel helps detect unchanged results.

| `DMA_ST_*` | Hex | Meaning |
| --- | --- | --- |
| `OK` | 00 | Completed. |
| `RANGE` | 02 | Invalid argument buffer address or capacity. |

- [Bus dispatch]
- [DMA handler]
- [DMA declarations]

## Default ports

The dispatcher uses the low eight address bits. Use J4 pins 11–12 on
Rev 6 for all I/O addresses. Selecting only `00h–3Fh` keeps the console,
floppy and DMA ports active and lets the external bank switch and video
hardware complete their I/O cycles directly. It disables SIMH hard disks
and the pseudo-device. If you move an emulated port, the jumper must
still cover its address.

- [J4 jumper settings]

| Ports (hex) | Use |
| --- | --- |
| 05 / 06 / 07 | `z80ctrl` block. Selector for timer, UART routing and GPIO (initially `20h`), data, then DMA. |
| 08 / 09 / 0A | `floppy` block. Optional Altair 88-DISK status / control / data. A write to 08 selects the drive. |
| 10 / 11 | ACIA0, UART0 console. |
| 12 / 13 | ACIA1, auxiliary serial or reader/punch, detached at startup. |
| 14 / 15 | ACIA2, unattached until opened with `attach`. |
| 16 / 17 | ACIA3, unattached until opened with `attach`. |
| 00–04, 0B–0F, 18–3F | No default firmware assignment in Quadrant 0. |

All four serial pairs remain available with `FEAT_SIMH_FLOPPY=0`.

| Ports (hex) | Compatibility |
| --- | --- |
| 0B–0F | Former assignments were file DMA (0B), BDOS and CP/NET DMA (0C), serial CP/NET (0D–0E), and the SC737-compatible timer (0F). Standalone BDOS, native files, and CP/NET now share port 07. |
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
bounded by the mounted file length. RomWBW supports two HDSK devices.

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
`18h` and `19h` are retired. For program-controlled file I/O use the native FAT DMA
calls.

### z80ctrl selectors

Use `survey` to check the port assignments. With the default assignments, write the selector to
port `05h`, then read or write data at port `06h`. Reading port `05h` returns
the last selector, including an invalid one. Reset and normal guest exit select
`20h` (GPIOSEL) and chip 1.

| Range | Function | Selector |
| --- | --- | --- |
| `10h–14h` | [50 Hz timer](#timer-port-access) | Frequency and four counter bytes |
| `15h` | UART routing (read only) | Bit 0 for ACIA0 on UART0, bit 1 for ACIA1 on UART1 |
| `20h–26h` | [GPIO](#external-expanders) | GPIOSEL and six registers on chip 1–7 |

Selector `15h` sets a bit only when both input and output use the
corresponding UART. Bits 2–7 are zero. The startup value is `01h`.
After `attach 1 rw uart1`, expect `03h`. Older firmware returns `FFh`
for this selector.

GPIOSEL reads back the last address written, even if the address is invalid.
With an address outside 1–7, the other GPIO registers read `FFh` and ignore
writes. Select a valid chip to resume access.

Reserved selectors (`00h–0Fh`, `16h–1Fh`, `27h–FFh`) read `FFh` and
ignore data writes.

#### Timer port access

These read-only selectors work with or without an RTC. Write the selector to
the selector port (`05h` by default) and read the data port (`06h`). Data
writes have no effect.

| Selector (hex) | Data read |
| --- | --- |
| 10 | Frequency in Hz, currently 50. |
| 11 | Capture the 32-bit tick count and return bits 0–7. |
| 12 | Bits 8–15 of the captured count. |
| 13 | Bits 16–23 of the captured count. |
| 14 | Bits 24–31 of the captured count. |

For a short delay, select `11h` once. Each data read captures a fresh count.
Subtract the starting low byte modulo 256. This measures intervals shorter than
256 ticks (5.12 seconds) if you poll often enough to see the target before the
elapsed count wraps.

For the full counter, read `11h` first, then read the upper bytes in any order.
The snapshot lasts until the next low-byte read. The upper bytes start at zero
and clear on Z80 reset or normal guest exit. The counter itself keeps running.
Use the [SIMH pseudo-device](#simh-pseudo-device-feh) for elapsed time and
interrupt requests.

##### Wait one second in MBASIC

The board timer runs at 50 Hz even without an RTC. Save this as `TICKS.BAS`
alongside `MBASIC.COM` and run `mbasic ticks.bas` from the monitor. The program
prints the elapsed number of ticks.

```basic
10 OUT 5,17
20 T=INP(6)
30 D=(INP(6)-T+256) MOD 256
40 IF D<50 THEN 30
50 PRINT D;"ticks"
60 SYSTEM
```

#### External expanders

Write the MCP23S17 jumper address to GPIOSEL once, then use the same six
registers until you switch chips. Address 0 belongs to the onboard chip and
remains private. Selecting an address does not detect a fitted chip.

For example, to read GPIOA on chip 2 using the default ports, write `20h` to
port `05h`, then `02h` to port `06h`. Write `23h` to port `05h` and read the
pins from port `06h`.

| Selector (hex) | Function | Data access |
| --- | --- | --- |
| 20 | GPIOSEL | Read or select the external chip, 1–7. |
| 21, 22 | DDRA, DDRB | Direction bits, 1 for output and 0 for input. |
| 23, 24 | GPIOA, GPIOB | Read pin levels or write the output latch. |
| 25, 26 | PUEA, PUEB | Set a bit to enable a weak input pull-up. |

Preload GPIO before changing direction. Keep a local copy of the output byte
for bit updates because reads sample the pins. At the usual Rev 2 addresses,
selectors `23h/24h` access GPIO A/B with GPIOSEL set to 1 and GPIO C/D with
GPIOSEL set to 2. Only U2 drives the [SPI headers]. Declared select pins always
read back as outputs with pull-ups disabled and stay high between exchanges.

#### Upgrading IOX programs

**Install matching firmware and guests together.** The old packed selector
`20h` set chip 2's port A direction. It now selects a chip. Update monitor
scripts as well as guest programs before driving pins.

Calendar and NVRAM selectors `00h–0Ah` have been retired. Rebuild clock
programs for [SIMH command 07h](#simh-pseudo-device-feh) and replace
`clock.prg` on the SD card. The six packed BCD fields start with the year
and omit the weekday. Set the board clock with `date` or SIMH command 08h.
Guest access to battery-backed RAM is no longer available.

Update direct port access from `04h/05h` to `05h/06h`. DMA remains at `07h`.
Override `CTRL_BASE` at build time if you need a different base. Guest SPI opcodes are retired. DDR inverts MCP23S17 IODIR semantics. Guests
cannot change IOCON or the register bank.

Update timer selectors from `0Bh–0Fh` to `10h–14h`. Replace packed IOX
selectors in monitor scripts and guests with a chip selection followed by fixed
register selectors.

Guest SPI transfers are no longer provided.

<a id="disks-and-floppy-image-info-0x000x04"></a>
<a id="system-information-baud-and-program-arguments-0x100x13"></a>
<a id="50-hz-timer-0x160x17"></a>
<a id="rtc-and-nvram-0x200x23"></a>
<a id="iox-spi-transfer-0x26"></a>

## Retired DMA commands

Install matching firmware and guests. Disk and floppy metadata, clock
divider, UART baud, system information, timer, RTC, NVRAM and SPI opcodes
have been removed. Use FDh HDSK for hard disk transfers and FEh SIMH for
CPU frequency, RTC access, elapsed time and interrupts. The 88-DISK
controller and z80ctrl byte selectors remain available for floppy access,
timer polling and GPIO. Set UART baud at the
monitor.

## Native program arguments (0x13)

`SYS_GET_ARGS` (0x13) uses the 8-byte `dma_args_mailbox_t`.

| Offset | Direction | Field |
| --- | --- | --- |
| +0 | Out | Status. |
| +1 | Out | Argument count. |
| +2–3 | In | Destination address. |
| +4–5 | In | Destination capacity in bytes. |
| +6–7 | Out | Total bytes required, including terminators. |

The output consists of consecutive NUL-terminated strings starting with the
monitor command token used to launch the `.PRG`. If execution has no `.PRG`
launch arguments, count and length are zero. If the strings exceed capacity,
run past the end of RAM, or overlap the active 12-byte mailbox, the firmware
returns `RANGE`, count, and required length in the mailbox without copying any
strings.

- [System and argument handlers]

DMA opcodes `14h` and `15h` are retired. Use the monitor to configure directory
exports. [Manage exports]

## Native FAT files and directories (0x30–0x41)

With `FEAT_NATIVE_FAT=0`, commands 30h–41h return `FR_NOT_ENABLED`
(`0Ch`) and clear the reserved byte. Read and write also return a zero
byte count. The firmware ignores guest buffer pointers. The DMA port
probe and other mailbox services still work.

All commands use the 12-byte `fat_mailbox_t`. File handles 0–3 and directory
handles 0–1 are separate namespaces. The firmware owns the underlying FatFs
objects and closes them on normal guest exit. Use explicit close on a writable
file to check its result.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output [FatFs result](#fatfs-status-codes). |
| +1 | `handle` | File or directory handle. Also used for the desired attribute bits by CHMOD. |
| +2 | `flags` | OPEN mode, CHMOD mask, or returned attributes. |
| +3 | `reserved` | Returned as zero. |
| +4–5 | `buf1` | Usually a path or data buffer address. |
| +6–7 | `buf2` | Transfer count, buffer capacity, secondary pointer, or sectors per cluster. |
| +8–11 | `ofs` | Byte offset, file size, or free KiB. |

Use NUL-terminated paths of at most 63 bytes plus the terminator. The current
firmware uses 8.3 names. Absolute paths start at the SD root. Relative paths
use the current FAT directory. `CHDIR` changes that directory for later monitor
and guest operations.

### File operations

Field names refer to the mailbox offsets above. All counts and positions in
this table are in bytes.

| Opcode | Inputs | Additional result or effect |
| --- | --- | --- |
| 30 `OPEN` | Path in `buf1`, mode in `flags`. | File handle in `handle`, file size in `ofs`. |
| 31 `CLOSE` | File handle, or `0xFF` for all files and directories. | Releases the handle, even if close fails. Close-all discards individual close errors and returns `FR_OK`. |
| 32 `READ` | File handle, destination in `buf1`, requested count in `buf2`. | Bytes transferred in `buf2`, new position in `ofs`. A successful short read marks EOF. |
| 33 `WRITE` | File handle, source in `buf1`, requested count in `buf2`. | Bytes transferred in `buf2`, new position in `ofs`. A short write without a lower-level error returns `FR_DENIED`. |
| 34 `SEEK` | File handle, absolute offset in `ofs`. | Actual position in `ofs`. Read-only seeks beyond EOF clip to EOF. Check the returned position. |
| 35 `TRUNC` | Writable file handle. | Truncate at the current position, then return size in `ofs`. |
| 36 `SYNC` | File handle. | Flush data and metadata and return size in `ofs`. |

For READ and WRITE, `buf1 + buf2` must fit in RAM. A wrapping range returns
`FR_INVALID_PARAMETER` and zero in `buf2`. A transfer error after some chunks
can leave a nonzero byte count and a changed file position. Invalid or closed
handles return `FR_INVALID_OBJECT` and leave the input fields as supplied. A
zero-byte transfer is allowed for an open handle.

### Path and directory operations

| Opcode | Inputs | Additional result or effect |
| --- | --- | --- |
| 37 `STAT` | Path in `buf1`, optional 22-byte record address in `buf2` (zero to omit). | Attributes at mailbox +2, size at mailbox +8–11. Writes the record if requested. |
| 38 `OPENDIR` | Path in `buf1`. An empty string opens the current directory. | Directory handle in `handle`. |
| 39 `READDIR` | Directory handle, nonzero 22-byte record address in `buf1`. | Same attributes and size fields as STAT. An all-zero record marks end of directory. |
| 3A `CLOSEDIR` | Directory handle. | Releases the handle. |
| 3B `MKDIR` | Path in `buf1`. | Create a directory. |
| 3C `UNLINK` | Path in `buf1`. | Remove a file or empty directory. |
| 3D `RENAME` | Old path in `buf1`, new path in `buf2`. | Rename or move the entry. |
| 3E `CHDIR` | Path in `buf1`. | Change the current FAT directory. |
| 3F `GETCWD` | Destination in `buf1`, capacity including NUL in `buf2`. | Up to 63 path bytes plus NUL, with the length excluding NUL in `buf2`. No partial string on short or invalid destination. |
| 40 `CHMOD` | Path in `buf1`, desired attributes in `handle`, change mask in `flags`. | Apply the masked attribute change. |
| 41 `GETFREE` | Volume path in `buf1`, or zero for the default volume. | Sectors per cluster in `buf2`, free space in whole KiB in `ofs`. Each sector is 512 bytes. |

The 22-byte `fat_stat_t` record has its own offset base, the result buffer
address supplied to STAT or READDIR.

| Record offset | Value |
| --- | --- |
| +0–3 | File size in bytes. |
| +4–5 | FAT date. Bits 15–9 are year minus 1980, bits 8–5 month, bits 4–0 day. |
| +6–7 | FAT time. Bits 15–11 are hour, bits 10–5 minute, bits 4–0 seconds divided by two. |
| +8 | FAT attributes. |
| +9–21 | NUL-terminated 8.3 name, at most 12 characters. |

A wrapping record destination returns `FR_INVALID_PARAMETER`. For READDIR, the
directory cursor can already have advanced when this happens. For STAT, a zero
pointer omits the record but still returns size and attributes in the mailbox.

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
- [Mailbox and record declarations]
- [FatFs definitions]

## Shared BDOS service (0x50)

Submit opcode 50h on port 07h with the following fields in the active mailbox.
The AVR completes the operation before the Z80 resumes. Both the standalone
runtime and the RomWBW client supply all inputs on each call. Function FFh
returns revision 1 when the service is available. Set the result to zero before
probing.

| Offset | Bytes | Field |
| --- | --- | --- |
| +0 | 1 | Function |
| +1 | 1 | User. The monitor also supplies the initial standalone user here. |
| +2 | 1 | Default drive, zero-based |
| +3 | 2 | Operand. An FCB or clock address, drive number for 14, or drive mask for 37 and 39. |
| +5 | 2 | Data address for the record, directory result, packed file stamp or five-byte server clock |
| +7 | 2 | Result. The low byte carries the ordinary status or directory slot. An extended error has FFh in the low byte and the reason in the high byte. |
| +9 | 1 | Number of directory bytes written, 0, 32 or 128 |
| +10 | 1 | Temporary read-only mask, bit 0 for A |
| +11 | 1 | Standalone function 45 error mode |

| Execution context | Drives available to opcode 50h |
| --- | --- |
| [Standalone COM launch] | A is the launch directory. B through H use monitor exports. |
| Outside a COM launch with CP/NET enabled | A through H use monitor exports. |
| Outside a COM launch with CP/NET disabled | None. All requests, including the revision probe, return 00FFh and a zero byte count. |

With both services disabled, the AVR writes only the failure result and
byte count at +7 through +9. Native FAT, the DMA port probe, SIMH clocks
and disk-image commands are independent of these two services.

FCB operations use their BDOS numbers. Functions 98 and 99 on the wire close
cached files and truncate a file respectively. Function 101 takes a zero-based
export drive at +3 and returns 01h for a mounted drive or 04FFh for an
unavailable drive. Functions 80h and 81h read and set the six-byte ZSDOS
clock. Setting it requires both `FEAT_BDOS_FAT` and `FEAT_RTC`. Function
105 reads the five-byte CP/M 3 clock. [Service declaration]

## Standalone ZSDOS

Applications enter at 0005h with the function in C and its operand in DE. Use
the matching seven-byte runtime header `Z8ZS`, revision 06h and a little-endian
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
or FFh on failure. Function 102 returns FFh. For 103 the runtime points +5 at a four-byte
little-endian FAT date and time pair and +3 at the FCB. [Direct launch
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
- [Shared mailbox]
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
[Mailbox and record declarations]: ../../firmware/lib/emulation/fat/fat.h
[FatFs definitions]: ../../firmware/lib/fatfs/ff.h
[Standalone COM launch]: ../developer/zsdos-runtime.md#bdos-mailbox-layout
[Service declaration]: ../../firmware/lib/emulation/bdos/bdos.h
[Direct launch settings]: ../guides/cpm-on-fat.md#file-dates
[ZSDOS runtime and DPB]: ../../guest/zsdos.asm
[BDOS dispatch]: ../../firmware/lib/emulation/bdos/bdos.c
[BDOS file operations]: ../../firmware/lib/emulation/bdos
[shared BDOS request]: #shared-bdos-service-0x50
[combo disk]: ../developer/romwbw-port.md#cpnet-client-archives
[Resident driver]:
https://github.com/jblang/RomWBW/blob/63e655c268066c95edfd38fc4c713f67d316aa43/Source/CPNET/z80ctrl/snios.asm
[Shared mailbox]: ../../firmware/lib/emulation/bdos/bdos.h
[Guest export test]: ../../guest/cpntest.asm
[CP/NET reference manual]:
https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf
[NDOS3 source]:
  https://github.com/durgadas311/cpnet-z80/blob/master/src/ndos3.asm
