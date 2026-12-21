# z80ctrl.asm reference

Include [z80ctrl.asm] once in each [native program]. Pointers are 16-bit
addresses in guest RAM. Strings are zero-terminated. Multi-byte integers are
little-endian.

## Calling conventions

**Status** means `A = 0` and Z set on success, or a nonzero code in `A` and NZ
on failure. Branch on Z/NZ immediately after the call.

| Service | Status family |
| --- | --- |
| System, peripheral, disk | `Z8C_ST_*` |
| Native SD files | FatFs `FR_*` |
| Byte I/O | See the [individual calls](#console-and-byte-io). |

Call `z8c_dma_probe` or `z8c_dma_require` once at startup before using DMA.

| System or disk status | Meaning |
| --- | --- |
| `Z8C_ST_OK` (00h) | Success. |
| `Z8C_ST_IO` (01h) | I/O error or unsupported command. |
| `Z8C_ST_RANGE` (02h) | Invalid parameter, address range or block number. |
| `Z8C_ST_RO` (03h) | Write-protected image. |
| `Z8C_ST_NOMEDIA` (04h) | Required image or device service is unavailable. |

Offsets such as `+4..7` are relative to the default 12-byte mailbox, `z8c_mb`,
at `FEF0h`.

- Call `z8c_mb_clear` before setting mailbox inputs. Save any registers you
  need unless the entry specifies that the routine preserves them.
- Results are valid on success unless a row says otherwise. Copy them before
  the next call that uses the mailbox.
- Keep mailboxes, buffers, and strings within the 64 KiB guest address space.
  Keep their banks mapped until you've copied the results.
- If an interrupt handler uses DMA, protect the whole operation from setup
  through copying the result. Keep transfer buffers and the stack outside the
  mailbox.

## Console and byte I/O

| Default ports | Device |
| --- | --- |
| `05h–07h` | `z80ctrl` selector (`Z8C_CTRL_SEL`), data (`Z8C_CTRL_DAT`) and DMA (`Z8C_DMA_PORT`) |
| `08h–0Ah` | Optional Altair 88-DISK controller for 137-byte sectors |
| `10h/11h` | ACIA0 status/control and data, UART0 console |
| `12h/13h` | ACIA1 reader/punch, detached at startup |
| `14h/15h`, `16h/17h` | ACIA2 and ACIA3, unattached until opened with `attach` |

Run `survey` to list detected memory and I/O peripherals and `attach` to list
serial attachments. Use the default addresses with the bundled guests. To build
a native program for a relocated `z80ctrl` block (set at firmware build time
with `CTRL_BASE`), set `Z8C_CTRL_SEL` to the new base. The library derives the
data and DMA ports from it. Check `Z8C_FEAT_SIMH_FLOPPY` before accessing the
88-DISK ports.

Console helpers use ACIA0. On any pair, test `Z8C_ACIA_RDRF` before reading and
`Z8C_ACIA_TDRE` before writing. For example, read status at `Z8C_ACIA1_CTL` and
send a byte to `Z8C_ACIA1_DAT`. See the [control bits and reset behavior].

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_con_stat` | Poll for a console input byte. | None | `A = 1`, NZ if ready. `A = 0`, Z if empty. |
| `z8c_con_getc` | Wait for and consume one console byte. | None | `A` = byte. |
| `z8c_con_putc` | Wait for transmit space and write one console byte. | `A` = byte | No result. Preserves `AF, BC, DE, HL`. |
| `z8c_con_puts` | Print a string without appending a newline. | `HL` = string | `HL` points to the terminator. Preserves `BC, DE`. |
| `z8c_con_crlf` | Print carriage return followed by line feed. | None | No result. Preserves `AF, BC, DE, HL`. |
| `z8c_ctrl_rd` | Select and read a z80ctrl register. | `C` = selector port, `A` = register selector. | `A` = data byte. |
| `z8c_ctrl_wr` | Select and write a z80ctrl register. | `C` = selector port, `E` = register selector, `A` = data byte. | No result. |

Check `Z8C_FEAT_CTRL` in the `z8c_sys_info` result before using the selector
helpers. Set `C` to `Z8C_CTRL_SEL`. The data port is at `C+1`. If an interrupt
handler also uses the ports, protect the entire sequence from chip selection
through the last data byte.

For GPIO, write the jumper address (1–7) to `Z8C_IOX_GPIOSEL`, then use
`Z8C_IOX_DDRA` through `Z8C_IOX_PUEB` directly. See the [selector table] for
pin direction and pull-ups.

## System and timer

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_sys_info` | Query board services and current settings. | None | Status and the system fields below. |
| `z8c_sys_clkdiv` | Change the Z80 clock divider. | `A` = divider, 2–255 | Status and refreshed system fields. A divider below 2 returns `Z8C_ST_RANGE`. |
| `z8c_sys_baud` | Set a UART's baud rate. | `B` = UART 0 or 1, `A` = RomWBW baud code, 0–31 | Status. For a valid UART, `+2` holds the resulting code, including the previous code if the rate was rejected. |
| `z8c_sys_args` | Copy the monitor command line as consecutive strings, beginning with the program name. | `HL` = destination, `DE` = capacity in bytes | Status, `B` = count, `DE` = destination. `+6..7` gives the required bytes including all terminators. Insufficient space, address wrap, or overlap with the 12-byte mailbox returns `Z8C_ST_RANGE` without copying strings. |
| `z8c_arg_next` | Advance past one string in the argument buffer. | `DE` = current string | `DE` = address just after the terminator. Preserves `BC, HL`. Use the argument count to stop. |
| `z8c_tmr_get` | Take a snapshot of the 50 Hz timer. | None | Status and the timer fields below. |
| `z8c_tmr_set` | Update selected counters and the timer interrupt state. | `+1` = flags. Set `Z8C_TMR_SETTICK` with ticks at `+4..7`, or `Z8C_TMR_SETSECS` with seconds at `+8..11`, or both. Include `Z8C_TMR_IRQ_EN` to enable interrupts and `Z8C_TMR_IRQ_ACK` to acknowledge one (requires `FEAT_TIMER_IRQ=1`). | Status and updated timer fields. Setting seconds also zeros the subtick. |

| Mailbox | Result fields |
| --- | --- |
| System | `+1` feature mask (`Z8C_FEAT_CLKDIV`, `Z8C_FEAT_UART`, `Z8C_FEAT_TIMER`, `Z8C_FEAT_WBWRTC`, `Z8C_FEAT_FAT`, `Z8C_FEAT_SIMH_FLOPPY`, `Z8C_FEAT_SET_MB`, `Z8C_FEAT_CTRL`; `Z8C_FEAT_SIMH_FLOPPY` is clear when disabled at build time or outside the active J4 wait range). `+2` current divider, `+3` divider at program start, `+4..5` CPU kHz, `+6/+7` UART0/UART1 baud codes, `+8` NVRAM size in bytes, `+9` ACIA routes (two bits per unit starting with ACIA0, 0 detached or disabled by J4 wait range, 1 UART0, 2 UART1, 3 file or split). |
| Timer | `+1` flags (`Z8C_TMR_IRQ_EN`, `Z8C_TMR_IRQPEND` with `FEAT_TIMER_IRQ=1`; `0` in stock builds), `+2` frequency in Hz, `+3` ticks into the current second (0–49), `+4..7` tick counter, `+8..11` seconds counter. |

Common baud codes are `07h` for 9600, `08h` for 19200, `09h` for 38400, `18h`
for 57600 and `19h` for 115200. A reported code of `FFh` means the current rate
has no matching code. Save a representable rate before changing it if your
program needs to restore it.

For [timer polling], select `Z8C_TMR_HZ` to read the frequency. Select
`Z8C_TMR_TICK0` once on `Z8C_CTRL_SEL`, then use `in a, (Z8C_CTRL_DAT)` for
each sample. The read returns the low byte and saves the upper bytes for
selectors `Z8C_TMR_TICK1` through `Z8C_TMR_TICK3`. The [timer example] uses
both forms of access.

## RTC and NVRAM

Check `Z8C_FEAT_WBWRTC` for RTC and NVRAM support. For [binary RTC port
access], also check `Z8C_FEAT_CTRL` and use `z8c_ctrl_rd` and `z8c_ctrl_wr`
with `C = Z8C_CTRL_SEL`. Read `Z8C_RTC_SECOND` first to capture the calendar.
Increment the selector through `Z8C_RTC_YEAR` to read one consistent date and
time. Weekday comes from the same reading. Read seconds again to refresh all
fields.

Write `Z8C_RTC_SECOND` last to commit the whole calendar. For a complete
update, write selectors 6 down to 0. Keep calendar reads and writes separate.
Reading a calendar field discards pending writes. Use `FFh` to skip selectors
1–6. Invalid values are ignored. Writing `FFh` to seconds keeps the edits
pending until you write valid seconds (0–59). An impossible date at commit
discards the edits and leaves the RTC unchanged.

| Selectors | Meaning |
| --- | --- |
| `Z8C_RTC_SECOND`, `Z8C_RTC_MINUTE`, `Z8C_RTC_HOUR` | Selectors 0–2, 24-hour time. |
| `Z8C_RTC_DAY`, `Z8C_RTC_MONTH`, `Z8C_RTC_YEAR` | Selectors 3–5, day, month and year within 2000–2099. |
| `Z8C_RTC_WEEKDAY` | Selector 6, weekday 1–7. |
| `Z8C_RTC_SIZE`, `Z8C_RTC_INDEX`, `Z8C_RTC_DATA` | Capacity, zero-based index and NVRAM byte. |

The following DMA calls use packed BCD clock fields.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_rtc_get` | Read the RTC calendar and clock. | None | Status, seven packed BCD bytes at `+1..7` (year, month, day, hour, minute, second, weekday), NVRAM size at `+8`. |
| `z8c_rtc_set` | Set the RTC calendar and clock. | Seven packed BCD bytes at `+1..7`, in the same order as get | Status and NVRAM size at `+8`. |
| `z8c_nvram_rd` | Read one persistent RTC RAM byte. | `A` = zero-based index | Status, `B` = byte, `C` = NVRAM size. |
| `z8c_nvram_wr` | Write one persistent RTC RAM byte. | `A` = zero-based index, `E` = byte | Status and NVRAM size at `+3`. |

For NVRAM indices at or above the reported size, the DMA calls return
`Z8C_ST_RANGE`. Through the selector ports, the data register reads `FFh` and
ignores writes at those indices.

## IOX SPI

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_spi_xfer` | Exchange one buffer in place under one chip select. | `A` = U2 address (1, 3, 5 or 7), `C` = header 1–4, `D` = `Z8C_SPI_SLOW` or `Z8C_SPI_FAST`, `B` = byte count 1–255 or zero for 256, `HL` = buffer. | Status, `HL = z8c_mb`. Preserves `BC, DE`. |

[Reserve the header] in the firmware build. The call fills the [DMA mailbox]
and leaves GPIOSEL alone. An unreserved header returns `Z8C_ST_NOMEDIA`. On
success the buffer holds one received byte per transmitted byte. Set `B` to
`Z8C_SPI_LEN_256` (zero) for a full 256-byte exchange.

For an [MCP3008 channel 0 read], load `sample` with `01 80 00` before each
call.

```asm
        ld      a, 1                    ; U2 address
        ld      c, 1                    ; SPI1
        ld      d, Z8C_SPI_SLOW
        ld      b, 3
        ld      hl, sample
        call    z8c_spi_xfer
        ret     nz
        ld      a, (sample + 1)
        and     3
        ld      h, a
        ld      a, (sample + 2)
        ld      l, a                    ; HL = 10-bit sample
        xor     a                       ; Return success
        ret

sample: db      1, 80h, 0
```

## Native SD files

- Use 8.3 filenames. A full path can hold 63 bytes plus its zero terminator.
  Relative paths start in the current SD directory.
- The firmware supports four open files and two open directories. Close handles
  when finished and check the close status after writing.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_fat_open` | Open or create a file. | `HL` = path, `A` = open flags. Use `FA_READ` for existing input or `FA_WRITE + FA_CREATE_NEW` to create a new file exclusively. | Status, `B` = handle, `+8..11` = file size in bytes. |
| `z8c_fat_close` | Flush and close a file. | `A` = file handle. `FFh` closes all native file and directory handles. | Status. |
| `z8c_fat_read` | Read from the current file position. | `A` = handle, `HL` = destination, `DE` = requested byte count | Status, `BC` = bytes read, `+8..11` = resulting position. For a nonzero request, a successful zero-byte read means EOF. |
| `z8c_fat_write` | Write at the current file position. | `A` = handle, `HL` = source, `DE` = byte count | Status, `BC` = bytes written, `+8..11` = resulting position on success. |
| `z8c_fat_seek` | Move to an absolute byte offset. | `A` = handle, `DE:HL` = offset (high word in `DE`) | Status, `+8..11` = actual position. |
| `z8c_fat_stat` | Get metadata for a named file or directory. | `HL` = path, `DE` = 22-byte result buffer or zero to omit it | Status, attributes at `z8c_mb+2`, and size at `z8c_mb+8..11`. If supplied, the result buffer holds size at `+0..3` and attributes at `+8`. |
| `z8c_fat_opendir` | Open a directory for enumeration. | `HL` = path. An empty string selects the current directory. | Status, `B` = directory handle. |
| `z8c_fat_readdir` | Read the next entry from an open directory. | `A` = directory handle, `HL` = nonzero address of a 22-byte result buffer | Status and one record. An empty name on success marks the end. |
| `z8c_fat_closdir` | Release a directory handle. | `A` = directory handle | Status. |
| `z8c_fat_mkdir` | Create a directory. | `HL` = path | Status. An existing name returns `FR_EXIST`. |
| `z8c_fat_unlink` | Delete a file or empty directory. | `HL` = path | Status. |
| `z8c_fat_rename` | Rename or move a file or directory. | `HL` = old path, `DE` = new path | Status. |
| `z8c_fat_getcwd` | Copy the current SD path. | `HL` = destination, `DE` = capacity including terminator | Status and terminated path. `+6..7` = length excluding terminator. |
| `z8c_fat_getfree` | Query free space on a volume. | `HL` = path, or zero for the current volume | Status, `+6..7` = sectors per cluster, `+8..11` = free KiB. |
| `z8c_fat_errstr` | Look up a printable FatFs error message. | `A` = `FR_*` code | `DE` = terminated string. An unrecognized code selects “unknown error”. |
| `z8c_fat_exec` | Send a FatFs opcode using the shared mailbox. | `A` = opcode, command-specific fields in `z8c_mb` | Status and command-specific fields. See below. |
| `z8c_fat_path1` | Prepare a mailbox for a single-path command, such as changing directory. | `C` = single-path opcode, `HL` = path | Status and any results left in the mailbox. |
| `z8c_fat_rw` | Perform a file transfer selected at runtime. | `C` = `Z8C_CMD_FREAD` or `Z8C_CMD_FWRITE`, `A` = handle, `HL` = buffer, `DE` = byte count | Same status, `BC` count and mailbox position as the corresponding read or write call. |

Combine `FA_READ`, `FA_WRITE`, or both with one creation mode. The firmware
guards mounted disk images against native file access.

| Creation mode | If the file exists | If the file is missing |
| --- | --- | --- |
| `FA_OPEN_EXIST` | Open | Fail |
| `FA_CREATE_NEW` | Fail | Create |
| `FA_CREATE_ALW` | Replace | Create |
| `FA_OPEN_ALWAYS` | Open | Create |
| `FA_OPEN_APPEND` | Open at EOF | Create |

`z8c_fat_stat` and `z8c_fat_readdir` use the same [22-byte result buffer].

| Buffer offset | Field |
| --- | --- |
| 0–3 | Size in bytes. |
| 4–5 | FAT modification date. |
| 6–7 | FAT modification time. |
| 8 | Attributes. |
| 9–21 | Zero-terminated name. |

- [File-reading example]

| Opcode for `z8c_fat_exec` | What it does | Mailbox inputs | Returns |
| --- | --- | --- | --- |
| `Z8C_CMD_FSYNC` | Flush file changes while keeping the handle open. | Handle at `+1` | Status and file size at `+8..11`. |
| `Z8C_CMD_FTRUNC` | Truncate a writable file at its current position. | Handle at `+1` | Status and file size at `+8..11`. |
| `Z8C_CMD_FCHDIR` | Change the current SD directory. | Path address at `+4..5` | Status. Subsequent relative paths use the new directory. |
| `Z8C_CMD_FCHMOD` | Change selected FAT attribute bits. | Path address at `+4..5`, desired attribute bits at `+1`, mask at `+2` | Status. |

## Disk images

Disk units are numbered 0–7. The block API transfers 512-byte blocks. AltairZ80
images and original Altair disk images use the 137-byte sector controller on
ports `08h–0Ah`.

With `FEAT_ROMWBW=0`, `z8c_disk_init` succeeds with `B=0`, and `z8c_disk_info`,
`z8c_disk_read`, and `z8c_disk_write` return `Z8C_ST_NOMEDIA`.

- [Disk formats]

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_disk_init` | Rescan `/ROMWBW/HD0.IMG` through `HD7.IMG`, preserving manual mounts. | None | Status, `B` = mounted 512-byte unit mask (bit 0 = unit 0). The mask may be zero. |
| `z8c_disk_info` | Query a mounted 512-byte block image. | `A` = unit | Status, block count at `+4..7`, media ID at `+8`, device attributes at `+9`, sectors per track at `+10`, flags at `+11` (`Z8C_DISK_RO`, `Z8C_DISK_AUTO`). |
| `z8c_floppy_info` | Query the backing file of a mounted 137-byte sector image. | `A` = unit | Status, exact file length in **bytes** at `+4..7`, read-only flag `Z8C_DISK_RO` at `+11`. A wrong image type or empty unit returns `Z8C_ST_NOMEDIA`. |
| `z8c_unit_info` | Query image metadata with a runtime-selected info opcode. | `A` = unit, `C` = `Z8C_CMD_DKINFO` or `Z8C_CMD_FLOPINFO` | Status and the corresponding block-image or floppy-image fields above. |
| `z8c_disk_read` | Read one logical block into RAM. | Unit at `+0`, destination at `+2..3`, zero-based LBA at `+4..7`. The 512-byte buffer must start at or below `FCF0h`. | Status and 512 bytes in the destination on success. An out-of-range LBA or buffer returns `Z8C_ST_RANGE`. |
| `z8c_disk_write` | Write one logical block from RAM. | Unit at `+0`, source at `+2..3` (at or below `FCF0h`), zero-based LBA at `+4..7` | Status. A read-only image returns `Z8C_ST_RO`. |

## Raw DMA calls

The wrappers use the assembly constant `z8c_mb`. To use a different address,
first call `z8c_sys_info` and check `Z8C_FEAT_SET_MB` at +1. Then call
`z8c_dma_set_mb` with the new address in `HL`. Prepare requests there and issue
them with `z8c_dma_raw`. To restore the default, load `HL = z8c_mb` and call
`z8c_dma_set_mb` again before using the wrappers or returning to a caller that
expects the default.

The helper masks interrupts for the three writes and restores the previous
interrupt state. If an interrupt handler uses DMA, keep interrupts disabled
until the original address is restored. See the [selection protocol] and [guest
test] for details.

| Call | Parameters | Returns |
| --- | --- | --- |
| `z8c_mb_clear` | None | Clears all 12 bytes, returns `HL = z8c_mb` and preserves `DE`. |
| `z8c_dma_probe` | None | `A` = port byte, Z if it equals `A5h`. |
| `z8c_dma_require` | None | Returns on a matching signature. Prints a diagnostic and halts on mismatch. |
| `z8c_dma_set_mb` | `HL` = address (`0000h–FFF4h`). Requires `Z8C_FEAT_SET_MB`. | Clobbers `AF`. No status. An invalid address leaves the selection unchanged. |
| `z8c_dma_raw` | `A` = opcode | Preserves registers and flags. The command determines where to read the result. |
| `z8c_dma_exec` | `A` = opcode | `A` = status from +0, Z on success, `HL = z8c_mb`, preserves `DE`. |
| `z8c_disk_exec` | `A` = disk or SPI opcode | `A` = status from +1, Z on success, `HL = z8c_mb`, preserves `DE`. |

## Standalone CP/M applications

COM programs call 0005h with the function number in C and its operand in DE.
Functions 12 and 48 identify CP/M 2.2 and ZSDOS 1.1. The [standalone runtime]
submits file requests through the [shared BDOS mailbox]. See the
[runtime interface] for supported calls.

Native programs can submit `Z8C_CMD_BDOS` with `z8c_dma_raw` when CP/NET is
enabled. Without CP/NET, requests outside a standalone COM launch return
00FFh and a zero byte count, including the revision probe.

Function 32 selects or queries user numbers 0–31. Each user number accesses the
same files in the selected drive's FAT directory. [Drive and user behavior]

Functions 98 and 99 read and set the RTC. Function 102 returns FFh. Function
103 takes an exact file FCB at DE and a 15-byte stamp buffer at the current DMA
address. Bytes 10–14 contain the modification year, month, day, hour and minute
in packed BCD. The runtime ignores the creation and access fields. A successful
write returns 01h in A. A missing or invalid modification stamp, an unwritable
file or a filesystem error returns FFh. Search First and Search Next return
modification stamps in the fourth directory entry. Native programs can read FAT
modification dates through `z8c_fat_stat` and `z8c_fat_readdir`. [Standalone
clock interface]

[z80ctrl.asm]: ../../guest/z80ctrl.asm
[native program]: ../guides/native-programming.md
[control bits and reset behavior]: dma-and-byte-io.md#acia-serial-ports
[selector table]: dma-and-byte-io.md#external-expanders
[timer polling]: dma-and-byte-io.md#timer-port-access
[timer example]: ../../guest/ticks.asm
[binary RTC port access]: dma-and-byte-io.md#rtc-port-access
[Reserve the header]: ../hardware/io-expander.md#reserve-populated-spi-headers
[DMA mailbox]: dma-and-byte-io.md#iox-spi-transfer-0x26
[MCP3008 channel 0 read]: ../developer/hardware-validation.md#check-one-spi-transaction
[22-byte result buffer]: ../../firmware/lib/emulation/fat.h
[File-reading example]: ../../guest/cat.asm
[Disk formats]: ../../firmware/lib/emulation/diskimg.h
[selection protocol]: dma-and-byte-io.md#move-the-mailbox-0x1a
[guest test]: ../../guest/z8ctest.asm
[shared BDOS mailbox]: dma-and-byte-io.md#shared-bdos-service-0x50
[standalone runtime]: ../developer/zsdos-runtime.md
[runtime interface]: dma-and-byte-io.md#standalone-zsdos
[Drive and user behavior]: ../guides/cpm-on-fat.md#drive-letters-and-fat-directories
[Standalone clock interface]: dma-and-byte-io.md#standalone-zsdos
