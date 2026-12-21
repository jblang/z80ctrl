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

The following native program sends system info and writes a result to UART0
through ACIA0. Save it as `guest/dmaprobe.asm` and build it from the host
repository root.

```asm
        org     0feh
        dw      0100h

        in      a, (07h)
        cp      0a5h
        jr      nz, failed
        ld      a, 10h           ; system info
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

Check bit 6 of `SYS_INFO` byte +1 before using `SET_MB`. Older firmware can
also return `A5h` and would interpret the address bytes as opcodes.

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

- Disk and SPI commands return status at mailbox **+1**. System info returns it
  at mailbox **+0**. BDOS returns a word at **+7**. Most other commands use +0.
- An invalid secondary buffer can return an error in the mailbox. Address zero
  is RAM unless a command explicitly treats it as an omitted pointer.
- An unsupported opcode uses the 12-byte disk mailbox and sets +1 to
  `DMA_ST_IO`. The probe magic identifies the transport. Use service feature
  bits where available.
- If the bus request times out, the firmware prints a diagnostic and skips the
  deferred handler. A status sentinel helps detect unchanged results.

| `DMA_ST_*` | Hex | Meaning |
| --- | --- | --- |
| `OK` | 00 | Completed. |
| `IO` | 01 | I/O failure or unsupported opcode. |
| `RANGE` | 02 | Invalid value, address range, or block number. |
| `RO` | 03 | Write-protected media. |
| `NOMEDIA` | 04 | No matching image or service in this build. |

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
| 05 / 06 / 07 | `z80ctrl` block. Selector for RTC, timer and GPIO (initially `20h`), data, then DMA. |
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
| 40–41, 80–81 | Legacy ACIA addresses. Override `ACIA_BASE` at build time and select a matching `/WAIT` range to use them. |
| 78–7C | External bank-switch hardware (`MEM_BANK_BASE`, default `78h`, autodetected when `FEAT_BANKING=1`). The ROMless `MM_Z80CTRL` and regenerated AltairZ80 CP/M 3 configurations use `78h`. |
| A9–AA | MSX keyboard column and row (`MSX_KEY_BASE`, default `A9h`, when `FEAT_MSX_KEY=1`). Disabled when outside the active J4 `/WAIT` range. |
| FD | SIMH raw hard disk controller (`FEAT_SIMH_HDSK=1`). |
| FE | SIMH003 pseudo-device (`FEAT_SIMH=1`). |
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
| 08 / 0A | Write the 16-bit guest address of the respective clock record. |
| 0B / 0D / 12 | Unsupported banking queries. Reply with zero. |
| 0C | Consume and ignore the legacy bank selector byte. |
| 0E | Reset the parser, filename enumeration, timer stack and command-tail address. |
| 10 / 11 | Attach ACIA1 output and read status / detach output. |
| 13 / 14 | Accept CPU type requests. |
| 15 / 16 | Start / stop periodic interrupts. |
| 17 / 18 | Write the 16-bit period in milliseconds / interrupt handler address. |
| 19 / 1A | Reset stopwatch / read latched 16-bit elapsed milliseconds. |
| 1B | Yield up to 1 ms while idle. |
| 1C / 1D | Read path separator / read successive NUL-terminated wildcard matches, ending with an empty name. |
| 1E | Consume a NUL-terminated URL and return a zero availability byte. |
| 1F / 20 | Read / write 16-bit CPU frequency in kHz. Zero selects maximum speed. |
| 21 | Write interrupt source number (0–31), then the Z80 acknowledge byte. |
| 22 | Write the four-byte command-tail address (upper two bytes must be zero). |

Clock reads are snapshots. A missing or invalid RTC returns zero bytes;
invalid clock writes leave the session offset intact. The ZSDOS year
range is 1978–2077. Both offsets last until guest exit or Z80 reset. The
stopwatch wraps at 65536 ms. The monotonic counter uses the AVR 100 Hz SD
timer and its fractional tick, with the nominal timer rate subject to
AVR prescaler rounding.

The regenerated AltairZ80 CP/M 3 BIOS uses the native two-window 512 KiB
RAM mapper on port 78h. It keeps physical page 1 mapped at 8000h–FFFFh,
selecting page 0 or pages 2–15 below 8000h for logical banks 0–14. The
bank-switch routine executes in common RAM. The FEh interface reset
preserves the clock offsets.

On a physical Z80, the periodic request asserts /INT and supplies FFh on
interrupt acknowledge. The guest must install its interrupt vector or
trampoline to reach the handler selected by 18h (default FC00h). The
interval defaults to 100 ms, including when set to zero. Software
requests are serviced after the periodic request, lowest source number
first. Multiple requests for one source coalesce. IM 0, IM 1 and IM 2
follow the Z80's interrupt rules. These requests require hardware-clock
execution and all-I/O wait coverage.

### SIMH hard disk controller (FDh)

The stock firmware includes HDSK independently of the FEh pseudo-device.
HDSK units 0–6 map to monitor image slots 1–7. For RomWBW,
mount a raw hard disk with `mount B: HD0.IMG`. The default geometry uses
512-byte blocks, 256 sectors per track and up to 8192 tracks. Requests
use the same block I/O as the DMA mailbox and are
bounded by the mounted file length. RomWBW supports two HDSK devices.

The BIOS determines how many HDSK units CP/M can use. The supplied
CP/M 2.2 disk maps units 0–1 to `I:` and `J:`. The supplied CP/M 3 disk
maps units 0–3 to `I:` through `L:`.

With the default `FEAT_SIMH_HDSK_ALTAIR=1`, AltairZ80 hard disks use
exactly 8 MiB images with 2048 tracks, 4096 bytes per track, six
reserved tracks and 4096-byte allocation blocks. Each track contains
32 sectors of 128 bytes. Select this geometry with
`mount B: I.DSK simh`. The monitor lists these mounts with the suffix
`HDSK SIMH`. Set `FEAT_SIMH_HDSK_ALTAIR=0` to omit the `simh` option.

The 19-byte parameter reply contains the 17-byte DPB, with PSH and PHM
both zero at offsets 15 and 16, followed by the little-endian physical
sector size of 128 bytes. CP/M 3 reads these parameters on drive
selection. The geometry also supports CP/M 2.2.

| OUT command | Following I/O |
| --- | --- |
| 01 | Reset the command parser. |
| 02 / 03 | Read / write. OUT unit, zero-based sector, 16-bit zero-based track and 16-bit DMA address, then IN status (0 success, 1 failure). |
| 04 | AltairZ80 only. OUT unit, then IN 19 bytes of the standard disk parameter block and sector size. |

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
syncs the complete block using the native DMA block I/O routines.
RomWBW transfers one full block per request. Both geometries sync the
data before acknowledging the write, and unmounting syncs file metadata.

### ACIA serial ports

The base port reads status and writes control. The next port reads or writes
one byte. Poll bit 0 before reading and bit 1 before writing.

| Status bit | Meaning |
| --- | --- |
| 0 (RDRF) | Input is ready. A file stays ready and returns `1Ah` at EOF. |
| 1 (TDRE) | The UART has transmit space or an output file is attached. |
| 7 (IRQ) | RX-ready with receive interrupts enabled. This is a status flag only. |

On a mapped pair, a detached direction never signals ready. A direct read
returns zero and a direct write is discarded. Control bits 5–6 set to `40h`
suppress receive readiness. Bit 7 enables the receive IRQ flag. Writing both
low bits set requests a master reset. The first status read then returns zero
and clears reset, so the AltairZ80 CP/M BIOS can poll for transmit space
without a second control write. A new control write also replaces reset. The
control byte does not set the physical baud rate.

Use [`attach`][attach] to select UARTs or files and [`survey`][survey] to
inspect configured and detected peripherals. The four controls reset on normal
guest exit. Attachments and file positions persist. `SYS_INFO` byte +9 reports
the routes.

Rebuild native guests, ZSDOS and RomWBW together with the firmware. The old
serial ports at `00h–03h` are free. The programmable channel commands `18h` and
`19h` are retired. For program-controlled file I/O use the native FAT DMA
calls.

### z80ctrl selectors

Check bit 7 of `SYS_INFO` byte +1 for the selector and data ports. Bit 3
indicates RTC support. With the default port assignments, write the selector to
port `05h`, then read or write data at port `06h`. Reading port `05h` returns
the last selector, including an invalid one. Reset and normal guest exit select
`20h` (GPIOSEL) and chip 1.

| Range | Function | Selector |
| --- | --- | --- |
| `00h–06h` | [RTC calendar](#rtc-port-access) | Seconds through year, then weekday |
| `08h–0Ah` | [RTC NVRAM](#rtc-port-access) | Size, index and data |
| `10h–14h` | [50 Hz timer](#timer-port-access) | Frequency and four counter bytes |
| `20h–26h` | [GPIO](#external-expanders) | GPIOSEL and six registers on chip 1–7 |

GPIOSEL reads back the last address written, even if the address is invalid.
With an address outside 1–7, the other GPIO registers read `FFh` and ignore
writes. Select a valid chip to resume access. [SPI DMA] takes its own chip
address.

Reserved selectors (`07h`, `0Bh–0Fh`, `15h–1Fh`, `27h–FFh`) read `FFh` and
ignore data writes.

#### RTC port access

**Read seconds first. Write seconds last.** Keep calendar reads and writes
separate. They use the same buffer, so a calendar read discards any pending
writes.

To read the clock, select `00h` at port `05h` and read port `06h`. That read
captures the whole calendar. Select `01h` through `05h` in turn and read the
data port after each selection. Weekday at `06h` comes from the same reading.
Reading seconds again refreshes all fields.

| Selector (hex) | Function | Data access |
| --- | --- | --- |
| 00 | Second | 0–59. Read to latch the calendar. Write to commit it. |
| 01 | Minute | 0–59 |
| 02 | Hour | 0–23 |
| 03 | Day of month | 1–31, subject to month and leap year |
| 04 | Month | 1–12 |
| 05 | Year | 0–99 for 2000–2099 |
| 06 | Weekday | 1–7, Sunday is 1 by convention |
| 07 | Reserved | Reads return `FFh`. Writes are ignored. |
| 08 | NVRAM size | Read 31 for DS1302 or 96 for DS1306. |
| 09 | NVRAM index | Read or write the zero-based index. Initially `FFh`. |
| 0A | NVRAM data | Read or immediately write the indexed byte. The index stays fixed. |

To set the clock, write the binary fields in order from `06h` down to `00h`.
Select each field at port `05h` and write its value to port `06h`. The first
valid field write captures the current calendar, preserving any fields you
omit. Include the weekday when changing the date. Writing seconds writes the
entire calendar to the RTC in one burst.

Use `FFh` to leave any field at selectors 1–6 unchanged. The firmware ignores
all out-of-range values, preserving any earlier valid writes. Writing `FFh` or
any other invalid value to seconds leaves the write pending. Only seconds in
the range 0–59 end the sequence. If the combined calendar is invalid, the
firmware discards the pending fields and leaves the RTC unchanged. Start a new
write sequence to retry. To check the result, read seconds first and then the
remaining fields. An invalid calendar read from the RTC returns `FFh` for all
seven fields.

NVRAM access is independent of the calendar snapshot. An out-of-range index
reads `FFh` from the data selector and ignores writes. Z80 reset or normal
guest exit clears the latch, pending edits and the index.

Without RTC support these selectors read `FFh` and ignore writes. Selector 8
reports the configured capacity even if the chip is missing. The [DMA RTC
commands] retain their packed BCD layout and always access the hardware
directly.

##### Read the clock in MBASIC

Save this program as `CLOCK.BAS` alongside `MBASIC.COM`. From that directory at
the monitor, run `mbasic clock.bas`.

```basic
10 OUT 5,0: S=INP(6)
20 OUT 5,1: M=INP(6)
30 OUT 5,2: H=INP(6)
40 PRINT H; M; S
50 SYSTEM
```

##### Read the clock in Turbo Pascal

Save this program as `CLOCK.PAS` in your Turbo Pascal directory. Start `turbo`
from that directory, choose Run and enter `CLOCK` when prompted for the work
file.

```pascal
program Clock;
var h, m, s: byte;
begin
  Port[5] := 0; s := Port[6];
  Port[5] := 1; m := Port[6];
  Port[5] := 2; h := Port[6];
  WriteLn(h, ':', m, ':', s)
end.
```

#### Timer port access

These read-only selectors work with or without an RTC. Write the selector to
the selector port (`05h` by default) and read the data port (`06h`). Data
writes have no effect. Reads leave the timer interrupt state alone.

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
Use the [DMA timer commands] to set counters or manage IRQs.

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

**Install matching firmware and guests together.** The feature bit reports port
availability and cannot distinguish these layouts. The old packed selector
`20h` set chip 2's port A direction. It now selects a chip. Update monitor
scripts as well as guest programs before driving pins.

RTC field selectors 0–5 now run from seconds to year. For an old year-first
selector `n` in that range, use `5 - n` for reads and writes. Remove the old
commands to selector 7. Read seconds first and write seconds last. Weekday,
NVRAM and the DMA calendar layout are unchanged.

Update direct port access from `04h/05h` to `05h/06h`. DMA remains at `07h`.
Override `CTRL_BASE` at build time if you need a different base. Direct DMA
opcodes `24h/25h` are retired. DDR inverts MCP23S17 IODIR semantics. Guests
cannot change IOCON or the register bank.

Update timer selectors from `0Bh–0Fh` to `10h–14h`. Replace packed IOX
selectors in monitor scripts and guests with a chip selection followed by fixed
register selectors.

Replace SPI selectors `28h–2Dh` and `z8c_iox_spi` with
[`z8c_spi_xfer`][z8c_spi_xfer]. Each request specifies the chip, header, speed
and exact byte count. Supply any dummy bytes in the buffer. The firmware no
longer keeps partial commands or unread replies across port accesses.

## Disks and floppy image info (0x00–0x04)

All five opcodes use the 12-byte `dma_disk_mailbox_t`.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `unit` | Input disk slot 0–7 except for init. |
| +1 | `status` | Output `DMA_ST_*`. |
| +2–3 | `bufaddr` | Input address of a 512-byte transfer buffer for read or write. The block must fit entirely before or after the active mailbox. The highest start is `0xFCF0` with the default mailbox or `0xFE00` if the mailbox ends below it. |
| +4–7 | `lba` | Input block number for read/write. Output block count for disk info or file length in bytes for floppy info. |
| +8 | `media_id` | Disk info only. RomWBW media type. |
| +9 | `dev_attr` | Disk info only. HBIOS device attributes. |
| +10 | `spt` | Disk info only. Sectors per track for the image geometry. |
| +11 | `flags` | Init returns a mounted-unit bitmask here. Disk info returns read-only (bit 0) and automatically mounted (bit 1). Floppy info returns read-only (bit 0). |

| Opcode | Operation and result |
| --- | --- |
| 00 `DISK_INIT` | Rescan numbered images and preserve manual mounts. Returns `OK` and one bit per mounted raw 512-byte image. A zero mask means no block images were found. |
| 01 `DISK_INFO` | Return block count, media ID, attributes, sectors/track, and flags. Missing or incompatible units return `NOMEDIA` and clear those fields. |
| 02 `DISK_READ` | Copy one block to the supplied buffer on success. |
| 03 `DISK_WRITE` | Write one block from the supplied buffer and sync the image. A write-protected unit returns `RO`. |
| 04 `FLOPPY_INFO` | Return the length of a raw 137-byte-sector image (AltairZ80 or original Altair), including any partial sector. Missing or incompatible units return `NOMEDIA`; the length is valid only on success. Use the 88-DISK ports for data access. With `FEAT_SIMH_FLOPPY=0`, every unit returns `NOMEDIA`. |

With `FEAT_ROMWBW=0`, initialization skips image discovery and succeeds with a
zero mask. Info clears the geometry and flags and returns `NOMEDIA`. Read and
write return `NOMEDIA` without transferring data. Native FAT calls remain
available in all profiles.

Block commands mask out LBA bit 31, which RomWBW can use to mark a translated
floppy address. The remaining LBA must be below the image's block count and
`0x00800000`. Invalid buffers or LBAs return `RANGE`. A missing block image
returns `NOMEDIA`. A failed cache flush, seek, transfer, or sync returns `IO`.

Hard disks report media ID 4, 16 sectors/track, and attribute `0x20` when there
are more than 16,640 blocks, otherwise 0. Recognized raw 512-byte floppies
report attribute `0x80`.

| Image size (bytes) | Media ID | Sectors/track |
| ---: | ---: | ---: |
| 368640 | 7 | 9 |
| 737280 | 5 | 9 |
| 1182720 | 9 | 15 |
| 1228800 | 8 | 15 |
| 1474560 | 6 | 18 |

Init scans `/ROMWBW/HD0.IMG` through `HD7.IMG`. Missing numbers leave gaps.
Each scan refreshes automatic mounts and skips slots owned by the monitor.
Discovery skips files with open native FAT handles and closes matching cached
CP/M files before opening an image. A failed signature read on an ambiguous
image also excludes it from discovery.

The 88-DISK ports can access a mounted block image. A write requires the entire
137-byte sector to fit in the image. Only raw images of AltairZ80 or original
Altair floppies can grow through these ports.

- [RomWBW image filenames]
- [Disk image handler]

## System information, baud, and program arguments (0x10–0x13)

`SYS_INFO` (0x10) and `SYS_SET_CLKDIV` (0x11) share the 10-byte
`dma_sys_mailbox_t`. Info takes no inputs. Set takes the desired clock divisor
at +2, in the range 2–255. Both return these fields, including current values
when set rejects a divisor with `RANGE`.

| Offset | Output |
| --- | --- |
| +0 | `DMA_ST_*`. |
| +1 | Feature bits. Bit 0 clock divisor, bit 1 UART baud, bit 2 timer, bit 3 RTC support compiled in, bit 4 native FAT, bit 5 Altair 88-DISK, bit 6 mailbox relocation (`SET_MB`), bit 7 z80ctrl selector and data ports. |
| +2 | Current clock divisor. |
| +3 | Baseline divisor captured on entry to normal guest execution. |
| +4–5 | Z80 clock frequency in kHz as integer `F_CPU / 1000 / divisor`. |
| +6, +7 | UART0 and UART1 baud codes, or `0xFF` for rates outside the table. |
| +8 | RTC NVRAM size in bytes, or zero in a build without RTC. |
| +9 | Two bits per ACIA, starting with ACIA0 in bits 0–1. Value 0 means detached or disabled by the active J4 I/O wait range, 1 UART0, 2 UART1, 3 a file or different attachments in each direction. Default `01h` (only ACIA0 attached). |

Bit 5 is set only when `FEAT_SIMH_FLOPPY=1` and `DISK_BASE` falls within the
active J4 wait range. Bit 7 indicates that the selector and data ports are two
and one ports below DMA, respectively. It stays set when the entire `z80ctrl`
block moves.

`SYS_SET_BAUD` (0x12) uses a 4-byte `dma_baud_mailbox_t`. +0 is output status,
+1 is UART number 0 or 1, +2 is the requested RomWBW `SER_BAUD*` code, and +3
returns zero. The firmware masks the code to five bits. If the rate can be set,
+2 returns that masked code. If the UART rejects the rate, +0 is `RANGE` and +2
reports the current code. An invalid UART number also returns `RANGE` and
leaves +2 as supplied. The routine flushes both physical UART transmitters
before changing the rate.

| Code range (hex) | Baud, in ascending code order |
| --- | --- |
| 00–07 | 75, 150, 300, 600, 1200, 2400, 4800, 9600 |
| 08–0F | 19200, 38400, 76800, 153600, 307200, 614400, 1228800, 2457600 |
| 10–17 | 225, 450, 900, 1800, 3600, 7200, 14400, 28800 |
| 18–1F | 57600, 115200, 230400, 460800, 921600, 1843200, 3686400, 7372800 |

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

## 50 Hz timer (0x16–0x17)

For repeated polling, see [timer port access].

`SYS_GET_TIMER` (0x16) returns a snapshot. `SYS_SET_TIMER` (0x17) selectively
updates counters and supplies the desired IRQ enable state. Both use the
12-byte `dma_timer_mailbox_t`. Both return a snapshot with status `OK` after a
valid mailbox access.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output `DMA_ST_OK`. |
| +1 | `flags` | Bit 0 `IRQ_EN` (input and output). Bit 1 `IRQ_ACK` on set or `IRQ_PEND` on return. Set-only bit 2 replaces ticks and bit 3 replaces seconds. IRQ bits require `FEAT_TIMER_IRQ=1`; stock builds return `0` in `flags`. |
| +2 | `tickfreq` | Always 50 Hz. |
| +3 | `subtick` | Output ticks within the current second, from 0 through 49. |
| +4–7 | `ticks` | 32-bit total tick counter. |
| +8–11 | `secs` | 32-bit seconds counter. |

Setting seconds also zeros the subtick. Setting ticks leaves seconds and
subticks alone. Counters wrap at 32 bits. Driving `/INT` requires building
with `FEAT_TIMER_IRQ=1`. When enabled, each tick latches a pending IRQ if
`IRQ_EN` is set; disabling the IRQ clears pending, and acknowledging while
keeping it enabled requires setting both bits 0 and 1. Normal guest start and
exit clear the IRQ state. In stock builds (`FEAT_TIMER_IRQ=0`), the IRQ
bits are ignored (`flags` returns `0`) while the 50 Hz counters continue
advancing.

On Rev 6, /WAIT decoding is independent of /M1. An interrupt acknowledge cycle
can therefore enter the AVR I/O handler if the address falls in a quadrant
selected by `J4`. The run loop also drives the open-drain /INT line through the
MCP23S17, so asserting and releasing it costs SPI transactions. The stock
RomWBW configuration uses polled mode (`INTMODE = 0`) and leaves `IRQ_EN`
clear. The 50 Hz counter still runs.

- [Z80 run loop]
- [Timer implementation]

## RTC and NVRAM (0x20–0x23)

For binary fields over ports 5 and 6, see [RTC port access].

| Opcode | Layout and operation |
| --- | --- |
| 20 `RTC_GET_TIME` | 9-byte `dma_rtc_mailbox_t`. +0 status, +1–7 BCD time output, +8 NVRAM capacity in bytes. |
| 21 `RTC_SET_TIME` | Same 9-byte mailbox. +1–7 is the requested BCD time. +0 and +8 return status and capacity. |
| 22 `RTC_NVRAM_READ` | 4-byte `dma_nvram_mailbox_t`. +0 status, +1 input index, +2 output byte, +3 output capacity. |
| 23 `RTC_NVRAM_WRITE` | Same 4-byte mailbox. +2 is input data, +0 and +3 return status and capacity. |

BCD time order at +1 through +7 is year (00–99), month (01–12), day (01–31),
hours (00–23), minutes (00–59), seconds (00–59), and weekday (01–07). Supply
valid BCD calendar fields. The native DMA handler exchanges these seven bytes
directly with the RTC driver. The driver normalizes the hardware hour to
24-hour format when reading. NVRAM indices range from zero to capacity minus
one. DS1302 has 31 bytes and DS1306 has 96. Out-of-range indices return `RANGE`
and a read returns `0xFF`.

System info bit 3 reports RTC build support. Without it, RTC and NVRAM commands
return `NOMEDIA`, capacity zero, zero time on a read, and `0xFF` on NVRAM read.
A set or read compiled with RTC support cannot report an absent chip.

## IOX SPI transfer (0x26)

`SPI_XFER` exchanges one buffer in place using `dma_spi_mailbox_t`. [Reserve
the populated headers] in the firmware build before connecting devices. The
stock build reserves none.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `chip` | U2 jumper address 1, 3, 5 or 7. |
| +1 | `status` | Output. Initialize to `FFh` to detect a skipped request. |
| +2..3 | `bufaddr` | Address of the transmit bytes in mapped RAM. The reply replaces them. |
| +4 | `header` | Header number 1–4 for SPI1–SPI4 (GPB4–GPB7). |
| +5 | `len` | Byte count 1–255. `00h` transfers 256 bytes. |
| +6 | `flags` | Zero for 156.25 kHz or `01h` for 10 MHz on Rev 6. Other bits must be zero. |

The AVR reads the buffer, clocks all bytes in mode 0, MSB first, under one chip
select, then releases the device before writing the reply. Supply `FFh` where
the device needs extra clocks to return data. The selector and GPIOSEL remain
unchanged.

Check status at **+1** after each request. Older firmware returns `IO` for the
unknown opcode. Invalid fields, address wrap or overlap with any of the 12
active mailbox bytes return `RANGE`. A valid request for an unreserved header
returns `NOMEDIA`. Rejected requests leave the buffer untouched and never
select a header. `OK` means the AVR clocked the bytes. SPI cannot confirm that
the peripheral is present.

## Native FAT files and directories (0x30–0x41)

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
| 39 `READDIR` | Directory handle, nonzero 22-byte record address in `buf1`. | Same attributes and size fields as STAT. An empty record name marks end of directory. |
| 3A `CLOSEDIR` | Directory handle. | Releases the handle. |
| 3B `MKDIR` | Path in `buf1`. | Create a directory. |
| 3C `UNLINK` | Path in `buf1`. | Remove a file or empty directory. |
| 3D `RENAME` | Old path in `buf1`, new path in `buf2`. | Rename or move the entry. |
| 3E `CHDIR` | Path in `buf1`. | Change the current FAT directory. |
| 3F `GETCWD` | Destination in `buf1`, capacity including NUL in `buf2`. | NUL-terminated path with its length excluding NUL in `buf2`. No partial string on short or invalid destination. |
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
including empty images and alternate spellings of the mounted path. A writable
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
| 12 | `FR_NOT_ENABLED` | No filesystem work area. |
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
byte count at +7 through +9. Native FAT, RTC, the DMA port probe and
disk-image commands remain available.

FCB operations use their BDOS numbers. Functions 98 and 99 on the wire close
cached files and truncate a file respectively. Function 101 takes a zero-based
export drive at +3 and returns its label mode (1 or 0), or 04FFh for an
unavailable drive. Functions 80h and 81h read and set the six-byte ZSDOS clock.
Function 105 reads the five-byte CP/M 3 clock. [Service declaration]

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
translate to 80h and 81h. Their buffer holds six packed-BCD bytes in year,
month, day, hour, minute, second order. They return 01h on success or FFh on
failure. Function 102 returns FFh. For 103 the runtime points +5 at a four-byte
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
- [BDOS adapter]
- [Shared CP/M filesystem]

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

With `FEAT_CPNET_FAT_CPM3=0`, an exact-length open succeeds with a zero
final-record byte count. Ordinary directory entries also return zero for this
field. Function 30 with the byte-count flag and function 99 return `FFh`,
preserving file length and attributes. A `BFh` search first invalidates the
cursor and returns `09FFh` with zero directory bytes. Function 101 returns zero
on a mounted export. Function 105 remains available for both requesters.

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
| 101 | Drive | One label byte, `01h` for a directory label with file dates and passwords disabled, or `00h` when labels are disabled. |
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
[SPI DMA]: #iox-spi-transfer-0x26
[DMA RTC commands]: #rtc-and-nvram-0x200x23
[DMA timer commands]: #50-hz-timer-0x160x17
[SPI headers]: ../hardware/io-expander.md#spi-connectors
[z8c_spi_xfer]: guest-assembly.md#iox-spi
[RomWBW image filenames]: monitor-commands.md#romwbw-disk-images
[Disk image handler]: ../../firmware/lib/emulation/diskimg.c
[System and argument handlers]: ../../firmware/lib/emulation/dma.c
[Manage exports]: ../guides/romwbw.md#manage-exports
[timer port access]: #timer-port-access
[Z80 run loop]: ../../firmware/lib/bus/z80.c
[Timer implementation]: ../../firmware/lib/emulation/dma.c
[RTC port access]: #rtc-port-access
[Reserve the populated headers]:
  ../hardware/io-expander.md#reserve-populated-spi-headers
[FatFs handler]: ../../firmware/lib/emulation/fat.c
[Mailbox and record declarations]: ../../firmware/lib/emulation/fat.h
[FatFs definitions]: ../../firmware/lib/fatfs/ff.h
[Standalone COM launch]: ../developer/zsdos-runtime.md#bdos-mailbox-layout
[Service declaration]: ../../firmware/lib/emulation/bdos.h
[Direct launch settings]: ../guides/cpm-on-fat.md#file-dates
[ZSDOS runtime and DPB]: ../../guest/zsdos.asm
[BDOS adapter]: ../../firmware/lib/emulation/bdos.c
[Shared CP/M filesystem]: ../../firmware/lib/emulation/cpmfs.h
[shared BDOS request]: #shared-bdos-service-0x50
[combo disk]: ../developer/romwbw-port.md#cpnet-client-archives
[Resident driver]:
https://github.com/jblang/RomWBW/blob/63e655c268066c95edfd38fc4c713f67d316aa43/Source/CPNET/z80ctrl/snios.asm
[Shared mailbox]: ../../firmware/lib/emulation/bdos.h
[Guest export test]: ../../guest/cpntest.asm
[CP/NET reference manual]:
https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf
[NDOS3 source]:
  https://github.com/durgadas311/cpnet-z80/blob/master/src/ndos3.asm
