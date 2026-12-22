# z80ctrl.asm reference

Include [z80ctrl.asm] once in each [native program]. Pointers are 16-bit
addresses in guest RAM. Strings are zero-terminated. Multi-byte integers are
little-endian.

## Calling conventions

**Status** means `A = 0` and Z set on success, or a nonzero code in `A` and NZ
on failure. Branch on Z/NZ immediately after the call.

| Service | Status family |
| --- | --- |
| Native arguments | `Z8C_ST_*` |
| Native SD files | FatFs `FR_*` |
| Byte I/O | See the [individual calls](#console-and-byte-io). |

Call `z8c_dma_probe` or `z8c_dma_require` once at startup before using DMA.

| Native argument status | Meaning |
| --- | --- |
| `Z8C_ST_OK` (00h) | Success. |
| `Z8C_ST_RANGE` (02h) | Invalid buffer address or capacity. |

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
| `FDh` | SIMH hard disk controller |
| `FEh` | SIMH pseudo-device |

Run `survey` to list detected memory and I/O peripherals and `attach` to list
serial attachments. Use the default addresses with the bundled guests. To build
a native program for a relocated `z80ctrl` block (set at firmware build time
with `CTRL_BASE`), set `Z8C_CTRL_SEL` to the new base. The library derives the
data and DMA ports from it. Check the monitor survey for the 88-DISK ports.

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

Set `C` to `Z8C_CTRL_SEL`. The data port is at `C+1`. If an interrupt
handler also uses the ports, protect the entire sequence from chip selection
through the last data byte.

To check UART routing, call `z8c_ctrl_rd` with `A = Z8C_UART_PAIRS`.
Bit 0 indicates that ACIA0 uses UART0 in both directions. Bit 1 does the
same for ACIA1 and UART1. Check for `03h` before a UART1 loopback test.
Older firmware returns `FFh` for this selector.

For GPIO, write the jumper address (1–7) to `Z8C_IOX_GPIOSEL`, then use
`Z8C_IOX_DDRA` through `Z8C_IOX_PUEB` directly. See the [selector table] for
pin direction and pull-ups.

<a id="system-and-timer"></a>

## Native arguments

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_sys_args` | Copy the monitor command line as consecutive strings, beginning with the program name. | `HL` = destination, `DE` = capacity in bytes | Status, `B` = count, `DE` = destination. `+6..7` gives the required bytes including all terminators. Insufficient space, address wrap, or overlap with the 12-byte mailbox returns `Z8C_ST_RANGE` without copying strings. |
| `z8c_arg_next` | Advance past one string in the argument buffer. | `DE` = current string | `DE` = address just after the terminator. Preserves `BC, HL`. Use the argument count to stop. |

## SIMH pseudo-device

Call `z8c_simh_probe` before using FEh services. It sets Z when the
device reports SIMH003. It clobbers AF, BC and HL. Each routine
completes the command and its parameters or reply. Keep the port
sequence intact if an interrupt handler also accesses FEh.

| Call (prefix `z8c_simh_`) | Parameters | Returns / behavior |
| --- | --- | --- |
| `version` | HL = eight-byte buffer | NUL-terminated SIMH003, advances HL, clobbers BC. |
| `print_time` | None | Print monotonic milliseconds on console. |
| `start_timer`, `stop_timer`, `show_timer` | None | Push, print and pop, or print without popping an elapsed timer. |
| `rewind`, `detach_read`, `detach_write` | None | Rewind or detach ACIA1 file routes. |
| `attach_read`, `attach_write` | Current CP/M-format command tail | A = status, Z on success. |
| `get_zsdos_clock`, `get_cpm3_clock` | HL = six- or five-byte buffer | Clock record, advances HL, clobbers BC. Zero bytes if unavailable. |
| `set_zsdos_clock`, `set_cpm3_clock` | HL = clock record | Set session clock offset. |
| `reset` | None | Reset parser, search, timer stack and tail address. |
| `start_int`, `stop_int` | None | Start or stop periodic interrupt requests. |
| `int_interval`, `int_handler` | HL = interval in ms or handler address | Set periodic interrupt parameters. Install the appropriate Z80 vector or trampoline. |
| `request_int` | L = source (0–31), H = acknowledge byte | Queue software interrupt. |
| `reset_stopwatch`, `read_stopwatch` | None | Reset or read elapsed milliseconds in HL (modulo 65536). |
| `idle` | None | Yield while idle. |
| `separator` | None | A = path separator. |
| `find` | HL = 140-byte buffer, current command tail | Next NUL-terminated match, Z if empty, HL advanced past terminator. |
| `get_speed` | None | HL = current CPU kHz. |
| `set_speed` | HL = requested CPU kHz (zero = maximum) | Set nearest supported clock. |
| `set_tail` | HL = command-tail address | Relocate tail, initially 0080h. |

The command tail contains a length byte followed by a leading space and
a path or pattern. Native launch arguments are a separate DMA service.
See the [FEh wire reference](dma-and-byte-io.md#simh-pseudo-device-feh) for
clock formats, file paths and interrupt requirements.

For [timer polling], select `Z8C_TMR_HZ` to read the frequency. Select
`Z8C_TMR_TICK0` once on `Z8C_CTRL_SEL`, then read `Z8C_CTRL_DAT` for
each sample. The low-byte read saves the upper bytes for selectors
`Z8C_TMR_TICK1` through `Z8C_TMR_TICK3`. The [timer example] uses both
forms of access.

## RTC and NVRAM

For [binary RTC port access], use `z8c_ctrl_rd` and `z8c_ctrl_wr`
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

For indices at or above the NVRAM size the data selector reads FFh and
ignores writes. SIMH clock wrappers access session clocks.

<a id="iox-spi"></a>

Guest SPI transfers have been retired. GPIO access remains available
through the selector and data ports.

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

Use the [SIMH HDSK controller](dma-and-byte-io.md#simh-hard-disk-controller-fdh).
HDSK units 0–6 correspond to monitor slots 1–7. Sector size and track
geometry depend on the mounted image. Altair floppy images still use
the 88-DISK ports 08h–0Ah.

| Call | Parameters | Returns |
| --- | --- | --- |
| `z8c_hdsk_reset` | None | Send 32 reset bytes to recover from a partial command. Preserves `BC, DE, HL`. |
| `z8c_hdsk_read`, `z8c_hdsk_write` | A = unit, C = sector, DE = track, HL = buffer | A = status (0 success, 1 failure), Z on success. Preserves BC, DE, HL. |
| `z8c_hdsk_params` | A = unit, HL = 19-byte buffer | AltairZ80 parameter reply, advances HL, clobbers BC. |

## Raw DMA calls

The wrappers use the assembly constant `z8c_mb`. To use a different address,
use matching firmware and call `z8c_dma_set_mb` with the new address in `HL`. Prepare requests there and issue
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
| `z8c_dma_set_mb` | `HL` = address (`0000h–FFF4h`).. | Clobbers `AF`. No status. An invalid address leaves the selection unchanged. |
| `z8c_dma_raw` | `A` = opcode | Preserves registers and flags. The command determines where to read the result. |
| `z8c_dma_exec` | `A` = opcode | `A` = status from +0, Z on success, `HL = z8c_mb`, preserves `DE`. |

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
[22-byte result buffer]: ../../firmware/lib/emulation/fat/fat.h
[File-reading example]: ../../guest/cat.asm
[selection protocol]: dma-and-byte-io.md#move-the-mailbox-0x1a
[guest test]: ../../guest/z8ctest.asm
[shared BDOS mailbox]: dma-and-byte-io.md#shared-bdos-service-0x50
[standalone runtime]: ../developer/zsdos-runtime.md
[runtime interface]: dma-and-byte-io.md#standalone-zsdos
[Drive and user behavior]: ../guides/cpm-on-fat.md#drive-letters-and-fat-directories
[Standalone clock interface]: dma-and-byte-io.md#standalone-zsdos
