# Port 0x07 DMA and byte I/O

Use this reference to write a Z80 driver for the z80ctrl firmware. Have a
[working monitor](../guides/monitor.md#run-your-first-program) and the default port
assignments. The [guest assembly library](guest-assembly.md) provides
wrappers for these interfaces.

## Make a DMA transaction

1. Read port `0x07` to reset the address framing. Check for the reply `0x5A`.
2. Write the mailbox address to the same port, low byte first, then high byte.
3. Write the opcode. The AVR takes the bus and runs the handler.
4. When the Z80 resumes, read the results from guest RAM. Another opcode
   write without a framing read uses the same mailbox address.

Keep the mailbox and all buffers within the 64 KiB Z80 address space.
A region at address `A` of length `N` must satisfy
`A + N <= 0x10000` using arithmetic wider than 16 bits. Keep the intended
RAM banks mapped throughout the request, including when a buffer spans
a bank window. Serialize from mailbox setup through result consumption.
An interrupt routine that uses DMA can interrupt the address framing even
if it uses a separate mailbox. Coordinate access or mask such interrupts
for the whole transaction.

The following native program sends system info and writes a result to
UART0 through the default byte channel. Save it as `guest/dmaprobe.asm`
and build it from the host repository root.

```asm
        org     0feh
        dw      0100h

        ld      hl, mailbox
        in      a, (07h)
        cp      5ah
        jr      nz, failed
        ld      a, l
        out     (07h), a
        ld      a, h
        out     (07h), a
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
        in      a, (00h)
        bit     1, a            ; UART0 has TX space
        jr      z, wait_tx
        ld      a, b
        out     (01h), a
        inc     hl
        jr      next_byte
done:
        halt

mailbox: db     0ffh            ; status sentinel
        ds      9
success: db     "DMA OK", 13, 10, 0
failure: db     "DMA failed", 13, 10, 0
```

```sh
make -C guest ASSEMBLER=z80asm build/z80asm/dmaprobe.prg
make -C guest ASSEMBLER=sjasmplus build/sjasmplus/dmaprobe.prg
```

Copy either `dmaprobe.prg` to the root of the card and run it at the monitor.

```text
z80ctrl:/>haltsig halt
halt on reset signal is disabled
halt on halt signal is enabled
z80ctrl:/>dmaprobe
DMA OK
breaking due to halt signal
z80ctrl:/>
```

If the serial output is missing, check `assign` and the Rev 6 `J4`
/WAIT range for ports `0x00`, `0x01`, and `0x07`.

## Read results

Mailbox offsets start at the guest address sent to port `0x07`. Every
field is packed. Multi-byte values are unsigned and little-endian.
The Z80 guest supplies input fields to the firmware, and the firmware
returns output fields to the guest. A field can serve both roles
depending on the opcode.
Initialize unused fields to zero and the applicable output status to a
sentinel, for example `0xFF`.

- Disk commands return status at mailbox **+1**. System info returns it
  at mailbox **+0**. Most other commands use +0, while BDOS and CP/NET
  packets carry their own results.
- If a fixed mailbox would cross `0x10000`, the handler leaves guest RAM
  untouched. An invalid secondary buffer can return an error in a valid
  mailbox. Address zero is RAM unless a command explicitly treats it as
  an omitted pointer.
- An unsupported opcode uses the 12-byte disk mailbox and sets +1 to
  `DMA_ST_IO` if the mailbox fits. The probe magic identifies the transport.
  Use service feature bits where available.
- If the bus request times out, the firmware prints a diagnostic and skips
  the deferred handler. A status sentinel helps detect unchanged results.
  For CP/NET packet receive, use the packet format byte as described below.

| `DMA_ST_*` | Hex | Meaning |
| --- | --- | --- |
| `OK` | 00 | Completed. |
| `IO` | 01 | I/O failure or unsupported opcode. |
| `RANGE` | 02 | Invalid value, address range, or block number. |
| `RO` | 03 | Write-protected media or unavailable channel port. |
| `NOMEDIA` | 04 | No matching image or service in this build. |

- [Framing and dispatch](../../firmware/lib/bus/io.h)
- [DMA handler](../../firmware/lib/emulation/dma.c)
- [DMA declarations](../../firmware/lib/emulation/dma.h)

## Default ports and byte channels

The dispatcher uses the low eight address bits. The default console, disk,
and DMA ports fit in Quadrant 0. On Rev 6, selecting only `00h–3Fh` on
`J4` lets the external bank switch and video hardware complete their I/O
cycles directly. If you move an emulated port, the jumper must still cover
its address.

- [J4 jumper settings](classic-jumpers.md#j4-io-wait-address)

| Ports (hex) | Use |
| --- | --- |
| 00 / 01 | Channel 0 control / data, UART0 console. |
| 02 / 03 | Channel 1 control / data, UART1 auxiliary serial. |
| 04 / 05 | Channel 2 control / data, MCP23S17 at chip address 1. |
| 07 | Unified DMA. |
| 08 / 09 / 0A | Altair 88-DISK status / control / data. A write to 08 selects the drive. |
| 10 / 11 and 12 / 13 | Altair aliases for channels 0 and 1. Status ports 10 and 12 are read-only by default. |
| 06, 0B–0F, 14–3F | No default firmware assignment in Quadrant 0. |

Channel 3 starts with type `NONE` and no assigned ports. When choosing
ports for a channel, account for these optional devices and older guests.

| Ports (hex) | Compatibility |
| --- | --- |
| 0B–0F | Former assignments were file DMA (0B), BDOS and CP/NET DMA (0C), serial CP/NET (0D–0E), and the SC737-compatible timer (0F). Current guests use DMA port 07 for these services. |
| 40–41, 80–81 | Legacy ACIA addresses. To use either pair, bind a channel in ACIA mode, assign its ports, and select a matching /WAIT range. |
| 78–7C | External RomWBW bank-switch hardware. The ROMless `MM_Z80CTRL` configuration uses 78. |
| A9–AA | MSX keyboard column and row when enabled. AVR emulation requires /WAIT coverage here. |
| BE–BF, FF | Optional TMS9918A video ports and SN76489 sound port, respectively. |

| Channel type | Unit | Control read | Control write |
| --- | --- | --- | --- |
| 0 `NONE` | Ignored | `0xFF` | Ignored. |
| 1 `UART` | Virtual serial unit 0–1 | Bit 0 RX ready, bit 1 TX space, bit 2 TX idle. | Bit 0 discards queued UART RX bytes. |
| 2 `ACIA` | Virtual serial unit 0–1 | Bit 0 RDRF, bit 1 TDRE, bit 7 RX interrupt status. Master reset reports zero. | Store the 6850 control byte. Low two bits both set select master reset, bits 5–6 equal to `0x40` suppress RX-ready, and bit 7 enables RX interrupt status. |
| 3 `IOX` | MCP23S17 chip 1–7 | Selected register. | Select a register. |
| 4 `FAT` | File handle 0–3 | Bit 0 readable before EOF, bit 1 open for write, bit 7 invalid handle or file/channel error. | Bit 0 clears the channel error latch, bit 1 syncs the file. A FatFs error can remain visible after clearing the latch. |

- Data for `NONE` reads `0xFF` and ignores writes. UART and ACIA data
  share the same attached serial endpoints. Poll RX ready or TX space
  for UART endpoints. File input returns `0x1A` at EOF. Use monitor
  `attach` to change the virtual unit's input or output endpoint.
- IOX data reads or writes the selected register without auto-increment.
  Select a register valid for the chip's current bank layout.
- FAT data reads or writes one byte and advances the file position.
  Reads at EOF or with an invalid handle return `0xFF`. Use control
  status to tell a real `0xFF` byte from EOF. Close or sync writable
  handles through DMA to check the resulting FatFs status.

At the monitor, `assign` shows current mappings. For example,
`assign 20 rw z8cctl3` and `assign 21 rw z8cdat3` attach channel 3's
control/data endpoints at ports `0x20/0x21`. Use `assign PORT rw none`
to remove a mapping. These commands assign endpoints. Use DMA `0x18`
to set the channel type and unit. Leave the DMA port assigned to
`z80ctrl` in both directions.

### Configure and query a channel (0x18–0x19)

`CHAN_CFG` (0x18) and `CHAN_INFO` (0x19) use the 8-byte
`channel_mailbox_t`. `0x18` reads the
configuration and returns the same view as `0x19` on success.
`0x19` takes only the channel index at +1.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output `DMA_ST_*`. |
| +1 | `chan` | Input channel 0–3. |
| +2 | `type` | Binding type 0–4 from the table above. |
| +3 | `unit` | Binding unit. For `NONE`, the returned unit is zero. |
| +4 | `reg` | IOX selected register or ACIA control byte. UART, FAT, and NONE store the supplied byte without using it for control. |
| +5 | `flags` | Bit 0 `RO_CTRL` ignores control writes, and makes a specified control port read-only. Bit 1 `AUTO_RESET` flushes UART RX or clears the FAT channel error latch during configuration. Other bits are cleared. |
| +6 | `ctrl_port` | Control port. Input `0xFF` keeps the current assignment. |
| +7 | `data_port` | Data port, assigned read/write. Input `0xFF` keeps the current assignment. |

The port outputs prefer the dynamic assignments made by `0x18`, then
report the lowest assigned port for that endpoint, or `0xFF` if it has
none. An invalid channel, type, unit, or pair of identical explicit
ports returns `RANGE`. A port used by a different device in either
direction returns `RO`. External devices and ports assigned to unified
DMA are protected. Use an unused port or one already owned by the same
endpoint.

Replacing a dynamic assignment removes its previous port. Existing
default or monitor aliases on other ports still reach the channel.
On exit from normal guest execution, firmware removes dynamic channel
assignments, restores default bindings, and restores default ports where
both directions are free. Other monitor assignments can remain in place.

- [Channel handler](../../firmware/lib/emulation/channel.c)
- [ACIA handler](../../firmware/lib/emulation/acia.c)
- [Port assignment](../../firmware/lib/bus/io.c)

## Disks and floppy image info (0x00–0x04)

All five opcodes use the 12-byte `dma_disk_mailbox_t`.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `unit` | Input disk slot 0–7 except for init. |
| +1 | `status` | Output `DMA_ST_*`. |
| +2–3 | `bufaddr` | Input address of a 512-byte transfer buffer for read or write. Maximum `0xFE00`. |
| +4–7 | `lba` | Input block number for read/write. Output block count for disk info or file length in bytes for floppy info. |
| +8 | `media_id` | Disk info only. RomWBW media type. |
| +9 | `dev_attr` | Disk info only. HBIOS device attributes. |
| +10 | `spt` | Disk info only. Sectors per track for the image geometry. |
| +11 | `flags` | Init returns a mounted-unit bitmask here. Disk info returns read-only (bit 0) and config-managed (bit 1). Floppy info returns read-only (bit 0). |

| Opcode | Operation and result |
| --- | --- |
| 00 `DISK_INIT` | Reload config-managed images and keep manual mounts. Returns `OK` and one bit per mounted raw 512-byte image. A zero mask means no block images were found. |
| 01 `DISK_INFO` | Return block count, media ID, attributes, sectors/track, and flags. Missing or incompatible units return `NOMEDIA` and clear those fields. |
| 02 `DISK_READ` | Copy one block to the supplied buffer on success. |
| 03 `DISK_WRITE` | Write one block from the supplied buffer and sync the image. A write-protected unit returns `RO`. |
| 04 `FLOPPY_INFO` | Return the length of a raw SIMH/Altair 137-byte-sector image, including any partial sector. Missing or incompatible units return `NOMEDIA`; the length is valid only on success. Use the 88-DISK ports for data access. |

Block commands mask out LBA bit 31, which RomWBW can use to mark a
translated floppy address. The remaining LBA must be below the image's
block count and `0x00800000`. Invalid buffers or LBAs return `RANGE`.
A missing block image returns `NOMEDIA`. A failed cache flush, seek,
transfer, or sync returns `IO`.

Hard disks report media ID 4, 16 sectors/track, and attribute `0x20`
when there are more than 16,640 blocks, otherwise 0. Recognized raw
512-byte floppies report attribute `0x80`.

| Image size (bytes) | Media ID | Sectors/track |
| ---: | ---: | ---: |
| 368640 | 7 | 9 |
| 737280 | 5 | 9 |
| 1182720 | 9 | 15 |
| 1228800 | 8 | 15 |
| 1474560 | 6 | 18 |

Init reads `/ROMWBW/DISKS.CFG`. If it cannot open that file, it tries
`/ROMWBW/HD0.IMG` through `HD3.IMG` for the corresponding free slots.

- [RomWBW image configuration](../guides/romwbw.md#prepare-the-sd-card)
- [Disk image handler](../../firmware/lib/emulation/diskimg.c)

## System information, baud, and program arguments (0x10–0x13)

`SYS_INFO` (0x10) and `SYS_SET_CLKDIV` (0x11) share the 10-byte
`dma_sys_mailbox_t`. Info takes no inputs. Set takes the desired clock
divisor at +2, in the range 2–255. Both return these fields, including
current values when set rejects a divisor with `RANGE`.

| Offset | Output |
| --- | --- |
| +0 | `DMA_ST_*`. |
| +1 | Feature bits. Bit 0 clock divisor, bit 1 UART baud, bit 2 timer, bit 3 RTC support compiled in, bit 4 native FAT. |
| +2 | Current clock divisor. |
| +3 | Baseline divisor captured on entry to normal guest execution. |
| +4–5 | Z80 clock frequency in kHz as integer `F_CPU / 1000 / divisor`. |
| +6, +7 | UART0 and UART1 baud codes, or `0xFF` for rates outside the table. |
| +8 | RTC NVRAM size in bytes, or zero in a build without RTC. |
| +9 | Reserved, returned as zero. |

`SYS_SET_BAUD` (0x12) uses a 4-byte `dma_baud_mailbox_t`. +0 is
output status, +1 is UART number 0 or 1, +2 is the requested RomWBW
`SER_BAUD*` code, and +3 returns zero. The firmware masks the code to
five bits. If the rate can be set, +2 returns that masked code. If the
UART rejects the rate, +0 is `RANGE` and +2 reports the current code.
An invalid UART number also returns `RANGE` and leaves +2 as supplied.
The routine flushes both physical UART transmitters before changing the rate.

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

The output consists of consecutive NUL-terminated strings
starting with the monitor command token used to launch the `.PRG`.
If execution has no `.PRG` launch arguments, count and length are zero.
Insufficient capacity or a write past the end of RAM returns `RANGE`
and leaves the buffer untouched while returning count and required
length.

- [System and argument handlers](../../firmware/lib/emulation/dma.c)

## CP/NET mount and info (0x14–0x15)

These use the 6-byte `cpnet_mount_mailbox_t`.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output [FatFs result](#fatfs-status-codes). |
| +1 | `drive` | Input 0–7 for server A:–H:. Use `0xFF` only to unmount all. |
| +2 | `flags` | Bit 0 `CPNET_MOUNTED` on info. Bit 1 `CPNET_RO` requests/reports read-only. Bit 7 `CPNET_UNMOUNT` selects unmount. |
| +3 | `maxlen` | Info input buffer capacity including NUL. |
| +4–5 | `pathaddr` | Mount input string address or info output buffer address. |

- `NET_MOUNT` (0x14) mounts a FAT directory, or unmounts using bit 7
  with the path ignored. A relative path, empty string, or null
  pointer starts from that drive's current export, or the monitor's
  working directory when the drive has no export. A leading slash
  starts at SD root. `.` keeps the current component and `..`
  removes one component up to root. The input limit is 47 bytes plus
  NUL, and the resolved path limit is 39 bytes plus NUL. Invalid
  paths can return `FR_INVALID_NAME`, `FR_NO_PATH`, or `FR_NO_FILE`.
- `NET_INFO` (0x15) returns flags and, when both pointer and capacity
  are nonzero, the resolved path. An unmounted slot returns clear
  flags and an empty string. A short or wrapping destination returns
  `FR_INVALID_PARAMETER`. An invalid drive returns
  `FR_INVALID_DRIVE` with clear flags.

- [CP/NET guide](../guides/cpnet.md)
- [Mount implementation](../../firmware/lib/emulation/cpnet.c)

## 50 Hz timer (0x16–0x17)

`SYS_GET_TIMER` (0x16) returns a snapshot. `SYS_SET_TIMER` (0x17)
selectively updates counters and supplies the desired IRQ enable state.
Both use the 12-byte `dma_timer_mailbox_t`. Both return a snapshot
with status `OK` after a valid mailbox access.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output `DMA_ST_OK`. |
| +1 | `flags` | Bit 0 `IRQ_EN` (input and output). Bit 1 `IRQ_ACK` on set or `IRQ_PEND` on return. Set-only bit 2 replaces ticks and bit 3 replaces seconds. |
| +2 | `tickfreq` | Always 50 Hz. |
| +3 | `subtick` | Output ticks within the current second, from 0 through 49. |
| +4–7 | `ticks` | 32-bit total tick counter. |
| +8–11 | `secs` | 32-bit seconds counter. |

Setting seconds also zeros the subtick. Setting ticks leaves seconds
and subticks alone. Counters wrap at 32 bits. Each tick latches a
pending IRQ if enabled. Disabling the IRQ clears pending. To acknowledge
while keeping it enabled, set both bits 0 and 1. Normal guest start
and exit clear the IRQ state. The counters continue advancing.

On Rev 6, /WAIT decoding is independent of /M1. An interrupt acknowledge
cycle can therefore enter the AVR I/O handler if the address falls in a
quadrant selected by `J4`. The run loop also drives the open-drain /INT
line through the MCP23S17, so asserting and releasing it costs SPI
transactions. The stock RomWBW configuration uses polled mode
(`INTMODE = 0`) and leaves `IRQ_EN` clear. The 50 Hz counter still runs.

- [Z80 run loop](../../firmware/lib/bus/z80.c)
- [Timer implementation](../../firmware/lib/emulation/dma.c)

## RTC, NVRAM, and direct IOX (0x20–0x25)

| Opcode | Layout and operation |
| --- | --- |
| 20 `RTC_GET_TIME` | 9-byte `dma_rtc_mailbox_t`. +0 status, +1–7 BCD time output, +8 NVRAM capacity in bytes. |
| 21 `RTC_SET_TIME` | Same 9-byte mailbox. +1–7 is the requested BCD time. +0 and +8 return status and capacity. |
| 22 `RTC_NVRAM_READ` | 4-byte `dma_nvram_mailbox_t`. +0 status, +1 input index, +2 output byte, +3 output capacity. |
| 23 `RTC_NVRAM_WRITE` | Same 4-byte mailbox. +2 is input data, +0 and +3 return status and capacity. |
| 24 `IOX_READ` | 4-byte `dma_iox_mailbox_t`. +0 status, +1 input chip address 1–7, +2 input register `0x00–0x15`, +3 output byte. |
| 25 `IOX_WRITE` | Same 4-byte mailbox. +3 is input data. |

BCD time order at +1 through +7 is year (00–99), month (01–12), day
(01–31), hours (00–23), minutes (00–59), seconds (00–59), and weekday
(01–07). Supply valid BCD calendar fields. The native DMA handler exchanges these seven bytes directly with the RTC driver.
The driver normalizes the hardware hour to 24-hour format when reading. NVRAM indices range from zero to
capacity minus one. DS1302 has 31 bytes and DS1306 has 96. Out-of-range
indices return `RANGE` and a read returns `0xFF`.

System info bit 3 reports RTC build support. Without it, RTC and NVRAM
commands return `NOMEDIA`, capacity zero, zero time on a read, and
`0xFF` on NVRAM read. A set or read compiled with RTC support cannot
report an absent chip. Direct IOX commands return `RANGE` for invalid
chip or register values and do not probe for chip presence. The
register numbers are for BANK=0. Use the board's
[IOX setup guide](../hardware/io-expander.md) to check it from the monitor.

## Native FAT files and directories (0x30–0x41)

All commands use the 12-byte `fat_mailbox_t`. File handles 0–3 and
directory handles 0–1 are separate namespaces. The firmware owns the
underlying FatFs objects and closes them on normal guest exit. Use
explicit close on a writable file to check its result.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `status` | Output [FatFs result](#fatfs-status-codes). |
| +1 | `handle` | File or directory handle. Also used for the desired attribute bits by CHMOD. |
| +2 | `flags` | OPEN mode, CHMOD mask, or returned attributes. |
| +3 | `reserved` | Returned as zero. |
| +4–5 | `buf1` | Usually a path or data buffer address. |
| +6–7 | `buf2` | Transfer count, buffer capacity, secondary pointer, or sectors per cluster. |
| +8–11 | `ofs` | Byte offset, file size, or free KiB. |

Use NUL-terminated paths of at most 63 bytes plus the terminator.
The current firmware uses 8.3 names. Absolute paths start at the SD
root. Relative paths use the current FAT directory. `CHDIR` changes
that directory for later monitor and guest operations.

### File operations

Field names refer to the mailbox offsets above. All counts and
positions in this table are in bytes.

| Opcode | Inputs | Additional result or effect |
| --- | --- | --- |
| 30 `OPEN` | Path in `buf1`, mode in `flags`. | File handle in `handle`, file size in `ofs`. |
| 31 `CLOSE` | File handle, or `0xFF` for all files and directories. | Releases the handle, even if close fails. Close-all discards individual close errors and returns `FR_OK`. |
| 32 `READ` | File handle, destination in `buf1`, requested count in `buf2`. | Bytes transferred in `buf2`, new position in `ofs`. A successful short read marks EOF. |
| 33 `WRITE` | File handle, source in `buf1`, requested count in `buf2`. | Bytes transferred in `buf2`, new position in `ofs`. A short write without a lower-level error returns `FR_DENIED`. |
| 34 `SEEK` | File handle, absolute offset in `ofs`. | Actual position in `ofs`. Read-only seeks beyond EOF clip to EOF. Check the returned position. |
| 35 `TRUNC` | Writable file handle. | Truncate at the current position, then return size in `ofs`. |
| 36 `SYNC` | File handle. | Flush data and metadata and return size in `ofs`. |

For READ and WRITE, `buf1 + buf2` must fit in RAM. A wrapping range
returns `FR_INVALID_PARAMETER` and zero in `buf2`. A transfer error
after some chunks can leave a nonzero byte count and a changed file
position. Invalid or closed handles return `FR_INVALID_OBJECT` and
leave the input fields as supplied. A zero-byte transfer is allowed
for an open handle.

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

The 22-byte `fat_stat_t` record has its own offset base, the result
buffer address supplied to STAT or READDIR.

| Record offset | Value |
| --- | --- |
| +0–3 | File size in bytes. |
| +4–5 | FAT date. Bits 15–9 are year minus 1980, bits 8–5 month, bits 4–0 day. |
| +6–7 | FAT time. Bits 15–11 are hour, bits 10–5 minute, bits 4–0 seconds divided by two. |
| +8 | FAT attributes. |
| +9–21 | NUL-terminated 8.3 name, at most 12 characters. |

A wrapping record destination returns `FR_INVALID_PARAMETER`. For
READDIR, the directory cursor can already have advanced when this
happens. For STAT, a zero pointer omits the record but still returns
size and attributes in the mailbox.

### FAT modes, attributes, and protection

Combine read (`FA_READ = 0x01`) and/or write (`FA_WRITE = 0x02`) with
one open method in the OPEN flags.

| `FA_*` open method | Hex | Behavior |
| --- | --- | --- |
| `OPEN_EXISTING` | 00 | Open an existing file. |
| `CREATE_NEW` | 04 | Create a file and fail if it already exists. |
| `CREATE_ALWAYS` | 08 | Create or truncate a file. |
| `OPEN_ALWAYS` | 10 | Open or create a file. |
| `OPEN_APPEND` | 30 | Open or create a file and position it at the end. |

Attribute bits `AM_RDO`, `AM_HID`, `AM_SYS`, `AM_DIR`, and `AM_ARC`
have hex values 01, 02, 04, 10, and 20. CHMOD accepts read-only,
hidden, system, and archive bits in the change mask.

The native file API rejects opens and mutations of mounted, nonempty
disk-image files by starting cluster. This check also covers alternate
path spellings. A file with a nonzero starting cluster and an existing
writable handle cannot be opened through another handle. Mutations
guarded by starting cluster also reject an existing read handle for
the same cluster. Unmount the disk image or close the conflicting file
before retrying.

### FatFs status codes

Codes below are decimal. FAT and CP/NET mount operations propagate
applicable FatFs errors as well as service-level validation results.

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

- [FatFs handler](../../firmware/lib/emulation/fat.c)
- [Mailbox and record declarations](../../firmware/lib/emulation/fat.h)
- [FatFs definitions](../../firmware/lib/fatfs/ff.h)

## Standalone BDOS (0x50)

The standalone `.COM` loader uses the matching `bdos.bin` stub, loaded
at `0xFA00`. CP/M programs call address `0x0005`. The stub handles
console calls and guest-local state, and sends filesystem requests to
the AVR. The adapter uses the 10-byte `bdos_mailbox_t`.

| Offset | Field | Use |
| --- | --- | --- |
| +0 | `func` | Input CP/M function number. |
| +1 | `rodsk` | Input per-drive read-only bits, bit 0 for A: through bit 7 for H:. |
| +2–3 | `de` | Input CP/M DE operand, such as an FCB address or the allocation vector destination. |
| +4–5 | `dma` | Input current CP/M record buffer address, default `0x0080`. |
| +6–7 | `ret` | Output CP/M return value, mirrored as HL and BA by the stub's DMA helper. |
| +8 | `curdrv` | Input current drive, 0–7 for A:–H:. |
| +9 | `usernum` | Input CP/M user number 0–15. Ordinary FAT access uses user 0. |

A: maps to the monitor's FAT working directory. B:–H: use the matching
CP/NET exports. The standalone A: mapping takes precedence over a
CP/NET A: export. An FCB drive byte of zero uses the current drive.
Values 1–8 explicitly select A:–H:. Find-first also accepts the CP/M
all-users marker `?` and searches the current drive. FAT supplies
user area 0.

Use a 36-byte FCB for file calls. The sequential portion uses its first
33 bytes. Random calls use all 36 bytes, and functions 35 and 36 write
the 24-bit random-record field at FCB +33–35. The record DMA buffer
holds 128 bytes. Successful reads pad short final records with
`0x1A`. Searches return a 32-byte directory entry at the front of the
128-byte buffer, with `0xE5` in the remaining bytes.

| Function numbers (decimal) | AVR operation |
| --- | --- |
| 0, 13, 37 | Close cached files and directory searches for terminate or disk reset. |
| 14 | Check the drive selected by the low byte of DE. |
| 15, 16, 19, 22, 23, 30 | Open, close, delete, make, rename, or set attributes using the FCB. |
| 17, 18 | Search first and next. First takes an FCB, next uses the existing search. |
| 20, 21 | Read or write a sequential record. |
| 24, 29 | Login and read-only vectors. |
| 27 | Write the 128-byte allocation vector to DE. |
| 33, 34, 40 | Random read, random write, and random write with zero fill. The write path zero-fills gaps. |
| 35, 36 | Compute file size in records or copy the sequential position to the random-record field. |

The stub implements console and auxiliary calls 1–12, tracks current
drive and DMA buffer (25–26), handles write-protect state (28), returns
its DPB (31), and selects or reports the user (32). It also updates
guest-local state for drive and reset operations. Unhandled raw DMA
functions return `0x00FF`. The virtual 8 MiB disk bounds file sizes and
random record offsets.

| File or search result | Meaning |
| --- | --- |
| 0 | Success. |
| 1 | End of file on record I/O. |
| 2 | Sequential write limit. |
| 4 | Unwritten random extent. |
| 6 | Random record outside the supported range. |
| `0xFF` | No matching entry, filesystem error, or invalid secondary buffer. |

The 15-byte CP/M 2.2 disk parameter block describes virtual geometry.

| DPB offset | Value |
| --- | --- |
| +0–1 | SPT 64 records of 128 bytes per track. |
| +2, +3, +4 | BSH 6, BLM 63, EXM 3. |
| +5–6 | DSM 1023, for 1,024 blocks of 8 KiB. |
| +7–8 | DRM 1023, for 1,024 directory entries. |
| +9, +10 | AL0 `0xF0`, AL1 0, reserving four directory blocks. |
| +11–12, +13–14 | CKS 0, OFF 0. |

The allocation vector is 128 bytes with one bit per block, most
significant bit first in each byte. It reports a contiguous run of
allocated blocks computed from the reserved directory blocks and
rounded file sizes, independently of the SD card's physical cluster
layout. The CP/NET DPB adds a byte at +15 with PSH 0.

- [BDOS stub and DPB](../../guest/bdos.asm)
- [BDOS adapter](../../firmware/lib/emulation/bdos.c)
- [Shared CP/M filesystem](../../firmware/lib/emulation/cpmfs.h)

## CP/NET packet exchange (0xC0–0xC1)

`CPNET_DMA_SEND` (0xC0) sends a request using the address from DMA framing.
`CPNET_DMA_RECV` (0xC1) copies the pending reply to the framed address. A new send
discards any pending reply. Receive consumes the reply even if the
destination would wrap. With no pending reply, receive leaves the
buffer unchanged. A framing read only resets the port address.
Use a sentinel at the reply format byte to detect a completed receive.

The `cpnet_msg_t` storage is 261 bytes. The bytes transferred are
the five-byte header plus the payload length. The minimum packet
is six bytes, and the maximum packet is 261. The send handler reads
only the declared request length and abandons a request that would
wrap. Reserve a full 261-byte receive buffer when the reply length
is unknown.

| Packet offset | Field | Use |
| --- | --- | --- |
| +0 | `fmt` | Request `0x00`, response `0x01`. |
| +1 | `did` | Destination node. Send to `0x00`; reply targets the requester. |
| +2 | `sid` | Source node. Server replies use `0x00`. |
| +3 | `fnc` | Function number, echoed in the reply. |
| +4 | `siz` | Payload length minus one, `0x00–0xFF` for 1–256 bytes. |
| +5 onward | `msg` | Function-specific payload. |

Use one request and one receive at a time. The firmware serves the
local exports at node 00. The send handler currently dispatches by
function without filtering the request format or destination byte.
For no-argument calls, provide one zero payload byte. Payload offsets in the tables below are relative to `msg`
(packet +5). Except where noted, a one-byte result is 0 for success
or `0xFF` for failure. There is no separate transport status byte.

### File and search functions

An ordinary file request has user at payload +0, the 36-byte FCB at
+1–36, and for writes a 128-byte record at +37–164. Use user 0 and an
explicit FCB drive 1–8. The reply usually has status at +0 and the
FCB at +1–36. Unsupported calls return one `0xFF` byte.

| Function numbers (decimal) | Operation and reply |
| --- | --- |
| 15, 16, 22, 30, 35, 36 | Open, close, make, set attributes, compute size, and set random record. Return status and FCB. |
| 19, 23 | Delete and rename. Return status only for a well-formed request. |
| 20, 33 | Sequential and random read. On success, append the record at reply +37–164. |
| 21, 34, 40 | Sequential write, random write, and random write with zero fill. Return status and FCB. |
| 17 | Search first. Request has current drive at +0, user at +1, FCB at +2–37. FCB drive `?` selects the current drive and searches all users. Reply is 0 plus the 32-byte directory entry, or one `0xFF` byte. |
| 18 | Search next. Optional user at +1, default zero. Same reply as search first. |
| 42, 43 | Lock and unlock compatibility calls. Return status 0 and echo the FCB when the payload is long enough. |
| 99, 102 | Truncate at the FCB random record and read file date/time. Return status and FCB. Time uses FCB +24–27 for a zero creation stamp and +28–31 for the modified stamp. |

CP/NET uses the same record status values as the standalone BDOS
adapter. A four-byte file stamp contains a little-endian day count
(1 = January 1, 1978), BCD hour, and BCD minute.

### Server and drive functions

Drive operands at payload +0 use zero-based server drives 0–7.

| Function (decimal unless prefixed) | Operation and reply |
| --- | --- |
| 13 | Reset drives, clear read-only state for all mounted drives, close file and search state. |
| 14 | Check that the supplied drive is mounted. |
| 24, 29 | Return the two-byte login or read-only vector. |
| 27 | Return the supplied drive's 128-byte allocation vector, or one `0xFF` byte. |
| 28 | Mark the supplied drive read-only. |
| 31 | Return the supplied drive's 16-byte DPB, or one `0xFF` byte. |
| 37 | Reset drives selected by a one- or two-byte little-endian mask, clearing their read-only state and closing file and search state. |
| 38, 39, 70, 106 | Drive access, drive free, set compatibility, and set default console compatibility returns of zero. |
| 46 | Return the selected drive's free space in 128-byte records as three little-endian bytes, or one `0xFF` byte. |
| 48, 98 | Sync current file or release the cached file. |
| 64, 65 | Login and logoff, tracking one requester. Logoff also closes files and searches. |
| 71 | Return a 23-byte server status record. +0 server ID, +2 temporary drive A: (0), +3 maximum requesters (1). When logged in, +4 and +5 are 1 and +7 is the client ID. Other bytes are zero. |
| 101 | Return directory label flags `0x21` for a mounted drive, zero otherwise. |
| 105 | Return two-byte day count (1 = January 1, 1978) then BCD hour, minute, and second. Returns five zero bytes without RTC support. |
| `0xFE` | Network down. Close state and queue no reply. |
| `0xFF` | Network init. Return 0. Reply to the requested client ID, or `0xFE` if the request source was 0 or `0xFF`. |

Drive resets can clear server-side write protection set by CP/NET
mount flags or by function 28. Check the current flags with `NET_INFO`.

- [Packet handler](../../firmware/lib/emulation/cpnet.c)
- [Packet layout](../../firmware/lib/emulation/cpnet.h)
- [Guest packet test](../../guest/cpntest.asm)
