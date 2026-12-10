# z80ctrl.asm reference

Include [z80ctrl.asm](../../guest/z80ctrl.asm) once in each
[native program](../guides/native-programming.md). Pointers are 16-bit
addresses in guest RAM. Strings are zero-terminated. Multi-byte integers
are little-endian.

## Calling conventions

**Status** means `A = 0` and Z set on success, or a nonzero code in `A`
and NZ on failure. Branch on Z/NZ immediately after the call.

| Service | Status family |
| --- | --- |
| System, peripheral, channel, disk | `Z8C_ST_*` |
| Native SD files, CP/NET mounts | FatFs `FR_*` |
| Byte I/O | See the [individual calls](#console-and-byte-io). |

Both DMA status families return `FFh` if the port fails its probe.

| System or disk status | Meaning |
| --- | --- |
| `Z8C_ST_OK` (00h) | Success. |
| `Z8C_ST_IO` (01h) | I/O error or unsupported command. |
| `Z8C_ST_RANGE` (02h) | Invalid parameter, address range or block number. |
| `Z8C_ST_RO` (03h) | Write-protected image or unavailable channel port. |
| `Z8C_ST_NOMEDIA` (04h) | Required image or device service is unavailable. |

Offsets such as `+4..7` are relative to the shared 12-byte mailbox, `z8c_mb`.

- Call `z8c_mb_clear` before setting mailbox inputs. Save any registers
  you need unless the entry specifies that the routine preserves them.
- Results are valid on success unless a row says otherwise. Copy them
  before the next call that uses the mailbox.
- Keep mailboxes, buffers, and strings within the 64 KiB guest address
  space. Keep their banks mapped until you've copied the results.
- If an interrupt handler uses DMA, protect the whole operation from setup
  through copying the result. Even private mailboxes share the same
  [three port writes](dma-and-byte-io.md#make-a-dma-transaction).

## Console and byte I/O

| Default ports | Device |
| --- | --- |
| `00h/01h` | Channel 0 control/data, UART0 console |
| `02h/03h` | Channel 1 control/data, UART1 auxiliary serial |
| `04h/05h` | Channel 2 control/data, MCP23S17 at chip address 1 |
| `07h` | DMA command port |
| `08h–0Ah` | Altair 88-DISK controller for 137-byte sectors |
| `10h/11h`, `12h/13h` | Altair aliases for channels 0 and 1, with read-only control ports |

Run `assign` at the monitor to list mappings. Channel 3 has no default ports. The console helpers use ports `00h/01h` and expect UART-compatible status bits.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_con_stat` | Poll for a console input byte. | None | `A = 1`, NZ if ready. `A = 0`, Z if empty. |
| `z8c_con_getc` | Wait for and consume one console byte. | None | `A` = byte. |
| `z8c_con_putc` | Wait for transmit space and write one console byte. | `A` = byte | No result. Preserves `AF, BC, DE, HL`. |
| `z8c_con_puts` | Print a string without appending a newline. | `HL` = string | `HL` points to the terminator. Preserves `BC, DE`. |
| `z8c_con_crlf` | Print carriage return followed by line feed. | None | No result. Preserves `AF, BC, DE, HL`. |
| `z8c_chan_ctl_in` | Read the channel control or status register. | `C` = control port | `A` = register byte. |
| `z8c_chan_ctl_out` | Write a control byte to the bound device. | `C` = control port, `A` = byte | No result. |
| `z8c_chan_dat_in` | Read one byte from the bound device. | `C` = data port | `A` = byte. Check device readiness first when required. |
| `z8c_chan_dat_out` | Write one byte to the bound device. | `C` = data port, `A` = byte | No result. Check device readiness first when required. |
| `z8c_chan_info` | Query a channel binding and its current ports. | `A` = channel 0–3 | Status and channel fields at `+1..7`. |
| `z8c_chan_cfg` | Bind a channel and optionally assign ports. | Channel fields at `+1..7`. Use `FFh` in either port field to keep that assignment. | Status and resulting channel fields. A port conflict returns `Z8C_ST_RO`. |
| `z8c_iox_chan_rd` | Select and read an IOX register through a bound channel. | `C` = control port, `A` = register. Data port must be `C+1`. | `A` = register value. |
| `z8c_iox_chan_wr` | Select and write an IOX register through a bound channel. | `C` = control port, `E` = register, `A` = value. Data port must be `C+1`. | No result. |

| Mailbox offset | Channel field |
| --- | --- |
| `+1` | Channel number. |
| `+2` | Type: `Z8C_CHAN_NONE`, `Z8C_CHAN_UART`, `Z8C_CHAN_ACIA`, `Z8C_CHAN_IOX`, or `Z8C_CHAN_FAT`. |
| `+3` | Unit: UART 0–1, IOX chip 1–7, or open FatFs handle. |
| `+4` | Selected register or control byte. |
| `+5` | Flags. `Z8C_CHAN_RO_CTL` ignores control writes. On binding, `Z8C_CHAN_AUTORST` flushes pending UART input or clears the FatFs error latch. |
| `+6`, `+7` | Control port, data port. |

The [channel handler](../../firmware/lib/emulation/channel.c) resets guest
bindings when control returns to the monitor.

| Binding | Control-port read | Control-port write |
| --- | --- | --- |
| UART | Bits 0–2 are `Z8C_UART_RXRDY`, `Z8C_UART_TXRDY`, `Z8C_UART_TXIDLE`. | Bit 0 discards queued input. |
| ACIA | 6850-style status including `Z8C_ACIA_RDRF` and `Z8C_ACIA_TDRE`. | Write the 6850 control byte. `Z8C_ACIA_RESET` performs a master reset. |
| IOX | Currently selected register number. | Select the register for the next data-port access. |
| FatFs | `Z8C_FAT_CH_RDY` for readable data, `Z8C_FAT_CH_WR` for a writable handle, `Z8C_FAT_CH_ERR` on error. | Bit 0 clears the channel error latch. Bit 1 syncs the file. |

## System and timer

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_sys_info` | Query board services and current settings. | None | Status and the system fields below. |
| `z8c_sys_clkdiv` | Change the Z80 clock divider. | `A` = divider, 2–255 | Status and refreshed system fields. A divider below 2 returns `Z8C_ST_RANGE`. |
| `z8c_sys_baud` | Set a UART's baud rate. | `B` = UART 0 or 1, `A` = RomWBW baud code, 0–31 | Status. For a valid UART, `+2` holds the resulting code, including the previous code if the rate was rejected. |
| `z8c_sys_args` | Copy the monitor command line as consecutive strings, beginning with the program name. | `HL` = destination, `DE` = capacity in bytes | Status, `B` = count, `DE` = destination. `+6..7` gives the required bytes including all terminators. A short buffer returns `Z8C_ST_RANGE` and receives no strings. |
| `z8c_arg_next` | Advance past one string in the argument buffer. | `DE` = current string | `DE` = address just after the terminator. Preserves `BC, HL`. Use the argument count to stop. |
| `z8c_tmr_get` | Take a snapshot of the 50 Hz timer. | None | Status and the timer fields below. |
| `z8c_tmr_set` | Update selected counters and the timer interrupt state. | `+1` = flags. Set `Z8C_TMR_SETTICK` with ticks at `+4..7`, or `Z8C_TMR_SETSECS` with seconds at `+8..11`, or both. Include `Z8C_TMR_IRQ_EN` to enable interrupts and `Z8C_TMR_IRQ_ACK` to acknowledge one. | Status and updated timer fields. Setting seconds also zeros the subtick. |

| Mailbox | Result fields |
| --- | --- |
| System | `+1` feature mask (`Z8C_FEAT_CLKDIV`, `Z8C_FEAT_UART`, `Z8C_FEAT_TIMER`, `Z8C_FEAT_WBWRTC`, `Z8C_FEAT_FAT`). `+2` current divider, `+3` divider at program start, `+4..5` CPU kHz, `+6/+7` UART0/UART1 baud codes, `+8` NVRAM size in bytes. |
| Timer | `+1` flags (`Z8C_TMR_IRQ_EN`, `Z8C_TMR_IRQPEND`), `+2` frequency in Hz, `+3` ticks into the current second (0–49), `+4..7` tick counter, `+8..11` seconds counter. |

Common baud codes are `07h` for 9600, `08h` for 19200, `09h` for 38400, `18h` for 57600 and `19h` for 115200. A reported code of `FFh` means the current rate has no matching code. Save a representable rate before changing it if your program needs to restore it. The [timer example](../../guest/ticks.asm) saves the initial tick count before polling again.

## RTC and IOX

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_rtc_get` | Read the RTC calendar and clock. | None | Status, seven packed BCD bytes at `+1..7` (year, month, day, hour, minute, second, weekday), NVRAM size at `+8`. |
| `z8c_rtc_set` | Set the RTC calendar and clock. | Seven packed BCD bytes at `+1..7`, in the same order as get | Status and NVRAM size at `+8`. |
| `z8c_nvram_rd` | Read one persistent RTC RAM byte. | `A` = zero-based index | Status, `B` = byte, `C` = NVRAM size. |
| `z8c_nvram_wr` | Write one persistent RTC RAM byte. | `A` = zero-based index, `E` = byte | Status and NVRAM size at `+3`. |
| `z8c_iox_rd` | Read one MCP23S17 register directly through DMA. | `B` = chip address 1–7, `E` = register `00h–15h` | Status, `E` = byte read. |
| `z8c_iox_wr` | Write one MCP23S17 register directly through DMA. | `B` = chip address 1–7, `E` = register `00h–15h`, `A` = byte | Status. |

Check `Z8C_FEAT_WBWRTC` in the system feature mask before using the RTC or NVRAM. An index equal to or greater than the NVRAM size returns `Z8C_ST_RANGE`.

## Native SD files

- Use 8.3 filenames. A full path can hold 63 bytes plus its zero
  terminator. Relative paths start in the current SD directory.
- The firmware supports four open files and two open directories. Close
  handles when finished and check the close status after writing.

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

Combine `FA_READ`, `FA_WRITE`, or both with one creation mode.
The firmware guards mounted disk images against native file access.

| Creation mode | If the file exists | If the file is missing |
| --- | --- | --- |
| `FA_OPEN_EXIST` | Open | Fail |
| `FA_CREATE_NEW` | Fail | Create |
| `FA_CREATE_ALW` | Replace | Create |
| `FA_OPEN_ALWAYS` | Open | Create |
| `FA_OPEN_APPEND` | Open at EOF | Create |

`z8c_fat_stat` and `z8c_fat_readdir` use the same
[22-byte result buffer](../../firmware/lib/emulation/fat.h).

| Buffer offset | Field |
| --- | --- |
| 0–3 | Size in bytes. |
| 4–5 | FAT modification date. |
| 6–7 | FAT modification time. |
| 8 | Attributes. |
| 9–21 | Zero-terminated name. |

- [File-reading example](../../guest/cat.asm)

| Opcode for `z8c_fat_exec` | What it does | Mailbox inputs | Returns |
| --- | --- | --- | --- |
| `Z8C_CMD_FSYNC` | Flush file changes while keeping the handle open. | Handle at `+1` | Status and file size at `+8..11`. |
| `Z8C_CMD_FTRUNC` | Truncate a writable file at its current position. | Handle at `+1` | Status and file size at `+8..11`. |
| `Z8C_CMD_FCHDIR` | Change the current SD directory. | Path address at `+4..5` | Status. Subsequent relative paths use the new directory. |
| `Z8C_CMD_FCHMOD` | Change selected FAT attribute bits. | Path address at `+4..5`, desired attribute bits at `+1`, mask at `+2` | Status. |

## Disk images and CP/NET mounts

Disk units are numbered 0–7. The block API transfers 512-byte blocks. An Altair/SIMH image uses the 137-byte sector controller on ports `08h–0Ah`. CP/NET drive letters identify SD directories exported by the server.

- [Disk formats](../../firmware/lib/emulation/diskimg.h)
- [CP/NET mount layout](../../firmware/lib/emulation/cpnet.h)

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_disk_init` | Reload config-managed images from `/ROMWBW/DISKS.CFG`. If absent, try `HD0.IMG` through `HD3.IMG` in that directory. | None | Status, `B` = mounted 512-byte unit mask (bit 0 = unit 0). The mask may be zero. |
| `z8c_disk_info` | Query a mounted 512-byte block image. | `A` = unit | Status, block count at `+4..7`, media ID at `+8`, device attributes at `+9`, sectors per track at `+10`, flags at `+11` (`Z8C_DISK_RO`, `Z8C_DISK_CFG`). |
| `z8c_floppy_info` | Query the backing file of a mounted 137-byte sector image. | `A` = unit | Status, exact file length in **bytes** at `+4..7`, read-only flag `Z8C_DISK_RO` at `+11`. A wrong image type or empty unit returns `Z8C_ST_NOMEDIA`. |
| `z8c_unit_info` | Query image metadata with a runtime-selected info opcode. | `A` = unit, `C` = `Z8C_CMD_DKINFO` or `Z8C_CMD_FLOPINFO` | Status and the corresponding block-image or floppy-image fields above. |
| `z8c_disk_read` | Read one logical block into RAM. | Unit at `+0`, destination at `+2..3`, zero-based LBA at `+4..7`. The 512-byte buffer must start at or below `FE00h`. | Status and 512 bytes in the destination on success. An out-of-range LBA or buffer returns `Z8C_ST_RANGE`. |
| `z8c_disk_write` | Write one logical block from RAM. | Unit at `+0`, source at `+2..3` (at or below `FE00h`), zero-based LBA at `+4..7` | Status. A read-only image returns `Z8C_ST_RO`. |
| `z8c_net_mount` | Mount an SD directory or unmount a CP/NET drive. | `A` = drive 0–7, `B` = 0 for read/write, `Z8C_NET_RO` for read-only, or `Z8C_NET_UNMOUNT`. `HL` = path for a mount, zero for unmount. Unmount with `A = FFh` applies to all drives. | FatFs status. |
| `z8c_net_info` | Query mount flags and optionally copy the resolved path. | `A` = drive 0–7, `HL` = destination, `B` = capacity including terminator (zero for flags alone) | FatFs status, `+2` = `Z8C_NET_MOUNTED` and `Z8C_NET_RO` bits. An unmounted drive has clear flags and an empty path. |

For a CP/NET mount, an absolute path begins at the SD root. A relative path starts at the drive's existing mount when present, otherwise at the current SD directory. The resolved path fits in 40 bytes including its terminator.

## Raw DMA calls

Reading port `07h` resets the command framing. After a `5Ah` reply, write the low byte of the mailbox address, its high byte and the opcode to the same port. The firmware services the request before the final `OUT` returns.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_mb_clear` | Zero the 12-byte shared mailbox. | None | `HL` = `z8c_mb`. Preserves `DE`. |
| `z8c_dma_probe` | Reset framing and test for the DMA signature. | None | `A` = byte read. Z if it equals `5Ah`. |
| `z8c_dma_raw` | Frame and send a command to a caller-supplied mailbox or packet. | `A` = opcode, `HL` = mailbox address | `A = 0`, Z when sent. NZ and the port byte on probe failure. Read the command result from its mailbox or reply packet. Preserves `HL, DE`. |
| `z8c_dma_exec` | Send a command whose status byte is at mailbox offset 0. | `A` = opcode, `HL` = mailbox address | Status from offset 0, or `FFh` on probe failure. Preserves `HL, DE`. |
| `z8c_disk_exec` | Send a disk command whose status byte is at mailbox offset 1. | `A` = opcode, `HL` = disk mailbox address | Status from offset 1, or `FFh` on probe failure. Preserves `HL, DE`. |
