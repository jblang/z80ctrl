# z80ctrl.asm reference

Include [z80ctrl.asm] once in each [native program]. Pointers are 16-bit
addresses in guest RAM. Strings are zero-terminated. Multi-byte integers are
little-endian.

## Calling conventions

**Status** means `A = 0` and Z set on success, or a nonzero code in `A` and NZ
on failure. Branch on Z/NZ immediately after the call.

| Service | Status family |
| --- | --- |
| Native SD files | FatFs `FR_*` |
| Byte I/O | See the [individual calls]. |

Call `z8c_probe` or `z8c_dma_require` once at startup before using
the control pair.

- Save registers you need unless the entry specifies that the routine
  preserves them.
- Keep buffers and strings within the mapped 64 KiB guest address space.
- The wrappers use CTRL and DATA. Protect sequences and reusable settings
  if an interrupt handler also uses the ports. `Z8C_STACK` is a suggested
  stack top for native programs.

## Console and byte I/O

| Default ports | Device |
| --- | --- |
| `05h/06h` | `z80ctrl` CTRL (`Z8C_CTRL_SEL`) and DATA (`Z8C_CTRL_DAT`) |
| `08h–0Ah` | Optional Altair 88-DISK controller for 137-byte sectors |
| `10h/11h` | ACIA0 status/control and data, UART0 console |
| `12h/13h` | ACIA1 reader/punch, detached at startup |
| `14h/15h`, `16h/17h` | ACIA2 and ACIA3, unattached until opened with `attach` |

Run `survey` to list detected memory and I/O peripherals and `attach` to list
serial attachments. Use the default addresses with the bundled guests. To build
a native program for a relocated `z80ctrl` block (set at firmware build time
with `CTRL_BASE`), set `Z8C_CTRL_SEL` to the new base. Check the monitor survey
for the 88-DISK ports.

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
| `z8c_ctrl_rd` | Read one DATA byte. | `C` = selector port, `A` = command. | `A` = data byte. |
| `z8c_ctrl_wr` | Write one DATA byte. | `C` = selector port, `E` = command, `A` = data byte. | No result. |

Set `C` to `Z8C_CTRL_SEL`. The DATA port is at C+1. Use
SYSINFO to check the ACIA routes. For GPIO, encode the chip, bank
and register directly in the command. See the [selector table]
for the command encoding.

<a id="system-and-timer"></a>

## Native arguments

The [native PRG ABI] places the count at the header's argument address
and the first string one byte later. Use `Z8C_ARG_SIZE` to reserve the
area. The library defines `Z8C_PRG_MAGIC` and `Z8C_PRG_BANKS` for the
header.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_arg_next` | Advance past one string in the argument buffer. | `DE` = current string | `DE` = address just after the terminator. Preserves `BC, HL`. Use the argument count to stop. |

## Native RTC and CPU speed calls

Use the CTRL/DATA pair (`05h/06h`) for the board RTC and CPU speed even when
`FDh` and `FEh` are outside the active J4 `/WAIT` range. <a id="simh-pseudo-device"></a>Raw block disks and
SIMH compatibility wrappers are not included in `z80ctrl.asm`; native programs
should use the FAT wrappers below.

| Call | Parameters | Returns |
| --- | --- | --- |
| `z8c_rtc_get` | `HL` = 6-byte buffer | `A = 0` (Z) on success, `F7h` or `FFh` (NZ) if unavailable. Clobbers `BC, HL`. |
| `z8c_rtc_set` | `HL` = 6-byte BCD record | `A = 0` (Z) on success, `F7h` or `FFh` (NZ) if invalid or unavailable. Clobbers `BC, HL`. |
| `z8c_get_speed` | None | `HL` = current CPU kHz. |
| `z8c_set_speed` | `HL` = requested CPU kHz (zero = maximum) | Sets the rounded clock divider. Read back the actual frequency with `z8c_get_speed`. |

For [timer polling], write `Z8C_CMD_UPTIME_MS` (`12h`) to CTRL and read the
four-byte millisecond count from DATA. The [timer example] measures elapsed
time with this command.

To read the calendar, point `HL` at a six-byte buffer and call `z8c_rtc_get`.
The fields are year, month, day, hour, minute and second in packed BCD (years
2000–2077). `z8c_rtc_set` changes the board RTC, including FAT timestamps, and
survives guest exit.

<a id="iox-spi"></a>

Guest SPI exchanges a buffer through command `Z8C_CMD_SPI_XFER`.
Use the [control transactions] for the selection byte and DATA sequence.

## Native SD files

These calls require `FEAT_NATIVE_FAT`, enabled by default. If disabled,
they return `FR_NOT_ENABLED` (`0Ch`). Programs can still read their command
line and use other guest services.

- Use 8.3 filenames. A full path can hold 63 bytes plus its zero terminator.
  Relative paths start in the current SD directory.
- The firmware supports four open files and two open directories. Close handles
  when finished and check the close status after writing.

| Call | What it does | Parameters | Returns |
| --- | --- | --- | --- |
| `z8c_fat_open` | Open or create a file. | `HL` = path, `A` = open flags. Use `FA_READ` for existing input or `FA_WRITE + FA_CREATE_NEW` to create a new file exclusively. | Status, `B` = handle. Optional file size remains in DATA. |
| `z8c_fat_close` | Flush and close a file. | `A` = file handle. `FFh` closes all native file and directory handles. | Status. |
| `z8c_fat_read` | Read from the current file position. | `A` = handle, `HL` = destination, `DE` = requested byte count | Status, `BC` = bytes read. For a nonzero request, a successful zero-byte read means EOF. |
| `z8c_fat_write` | Write at the current file position. | `A` = handle, `HL` = source, `DE` = byte count | Status, `BC` = bytes written. |
| `z8c_fat_seek` | Move to an absolute byte offset. | `A` = handle, `DE:HL` = offset (high word in `DE`) | Status. Optional actual position remains in DATA. |
| `z8c_fat_stat` | Get metadata for a named file or directory. | `HL` = path, `DE` = 22-byte result buffer or zero to omit it | Status. If supplied, the result buffer holds size at `+0..3` and attributes at `+8`. |
| `z8c_fat_opendir` | Open a directory for enumeration. | `HL` = path, `DE` = nonzero 22-byte record address. An empty path selects the current directory. | Status, `B` = directory handle. |
| `z8c_fat_readdir` | Read the next entry from an open directory. | `A` = directory handle | Status and one record. An empty name on success marks the end. |
| `z8c_fat_closdir` | Release a directory handle. | `A` = directory handle | Status. |
| `z8c_fat_mkdir` | Create a directory. | `HL` = path | Status. An existing name returns `FR_EXIST`. |
| `z8c_fat_unlink` | Delete a file or empty directory. | `HL` = path | Status. |
| `z8c_fat_rename` | Rename or move a file or directory. | `HL` = old path, `DE` = new path | Status. |
| `z8c_fat_getcwd` | Copy the current SD path. | `HL` = destination, `E` = capacity including terminator | Status and terminated path. Optional length excluding terminator remains in DATA. |
| `z8c_fat_getfree` | Query free space on a volume. | None | Status, `BC` = sectors per cluster, `DE:HL` = free KiB. |
| `z8c_fat_errstr` | Look up a printable FatFs error message. | `A` = `FR_*` code | `DE` = terminated string. An unrecognized code selects “unknown error”. |
| `z8c_fat_setup` | Select a reusable file buffer and requested length. | `HL` = buffer, `DE` = byte count | No status. Preserves HL and DE. |
| `z8c_fat_set_buffer` | Select the transfer buffer. | `HL` = address | No status. Preserves BC, DE and HL. |
| `z8c_fat_set_length` | Select the transfer length. | `DE` = byte count | No status. Preserves BC, DE and HL. |
| `z8c_fat_read_prepared` | Read using the selected settings. | `A` = handle, `DE` = requested count | Status, `BC` = bytes read. |
| `z8c_fat_write_prepared` | Write using the selected settings. | `A` = handle, `DE` = requested count | Status, `BC` = bytes written. |

Prepared reads and writes skip both setters and consume only status on
full success. Keep DE equal to the configured length. They preserve DE.
A partial transfer returns the actual count in BC and can clobber HL.
Other routines that configure a buffer or length replace the settings.

For a two-handle file copy, reserve a 512-byte guest buffer. Open the
source and destination, save their handles, and select the buffer and
length once. Adjust the length to the actual count for a final partial
read. The caller's completion and error handlers should close both
files and check the results.

```asm
        ld      hl, buffer
        ld      de, 512
        call    z8c_fat_setup
next_block:
        ld      a, (input_handle)
        call    z8c_fat_read_prepared
        jp      nz, copy_error
        ld      a, b
        or      c
        jp      z, copy_done
        ld      a, b
        cp      2
        jr      nz, copy_tail
        ld      a, (output_handle)
        call    z8c_fat_write_prepared
        jp      nz, copy_error
        jr      next_block
copy_tail:
        ld      d, b
        ld      e, c
        call    z8c_fat_set_length
        ld      a, (output_handle)
        call    z8c_fat_write_prepared
        jp      nz, copy_error
        jp      copy_done
```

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

For SYNC, TRUNC, CHDIR and CHMOD, use the corresponding CTRL
opcode and DATA fields in the [control transactions]. Read status
before proceeding.

## Disk images

Use the [SIMH HDSK controller]. HDSK units 0–3 correspond to monitor slots 8–11
(`I:`–`L:`). Sector size defaults by mounted image size (exact 8 MiB for
128-byte AltairZ80, other 512-byte multiples for 512-byte `FDh`), and
`mount [drive filename [128|512]]` overrides it on `I:`–`L:`. Altair floppy
images use the 88-DISK ports 08h–0Ah in slots 0–7 (`A:`–`H:`).

| Call | Parameters | Returns |
| --- | --- | --- |
| `z8c_hdsk_reset` | None | Send 32 reset bytes to recover from a partial command. Preserves `BC, DE, HL`. |
| `z8c_hdsk_read`, `z8c_hdsk_write` | A = unit, C = sector, DE = track, HL = buffer | A = status (0 success, 1 failure), Z on success. Preserves BC, DE, HL. |
| `z8c_hdsk_params` | A = unit, HL = 19-byte buffer | AltairZ80 parameter reply, advances HL, clobbers BC. |

<a id="raw-dma-calls"></a>

## Raw control calls

Write a command to CTRL, its operands to DATA, and read the reply.
The [control transactions] list all command sequences.

| Call | Parameters | Returns |
| --- | --- | --- |
| `z8c_probe`, `z8c_dma_probe` | None | Z on control interface revision 1. Preserves BC, DE, HL. |
| `z8c_dma_require` | None | Returns on a matching revision. Prints a diagnostic and halts on mismatch. |
| `z8c_word_out` | HL = word | Writes low and high bytes to DATA. |
| `z8c_word_in` | None | HL = word from two DATA reads. |
| `z8c_status` | None | A = DATA status, Z on zero. |

A probe or a new command discards any unread suffix from an earlier
reply. Optional OPEN and SEEK results remain available to read with
`z8c_word_in` twice, low word first.

## Standalone CP/M applications

COM programs call 0005h with the function number in C and its operand in DE.
Functions 12 and 48 identify CP/M 2.2 and ZSDOS 1.1. The [standalone runtime]
submits file requests through the [shared BDOS service]. See the
[runtime interface] for supported calls.

Native programs can use the same BDOS control commands when CP/NET
is enabled. Without CP/NET, requests outside a standalone COM launch return
00FFh and a zero byte count, including the revision probe.

Function 32 selects or queries user numbers 0–31. Each user number accesses the
same files in the selected drive's FAT directory. [Drive and user behavior]

Functions 98 and 99 read and set the board RTC for years 2000–2077.
SIMH uses the same clock. Function 102 returns FFh. Function 103 takes
an exact file FCB at DE and a 15-byte stamp buffer at the current DMA
address. Bytes 10–14 contain the modification year, month, day, hour and minute
in packed BCD. The runtime ignores the creation and access fields. A successful
write returns 01h in A. A missing or invalid modification stamp, an unwritable
file or a filesystem error returns FFh. Search First and Search Next return
modification stamps in the fourth directory entry. Native programs can read FAT
modification dates through `z8c_fat_stat` and `z8c_fat_readdir`. [Standalone
clock interface]

[z80ctrl.asm]: ../../guest/z80ctrl.asm
[native program]: ../guides/native-programming.md
[native PRG ABI]: control-interface.md#native-prg-abi
[control bits and reset behavior]: io-ports.md#acia-serial-ports
[selector table]: control-interface.md#external-expanders
[timer polling]: control-interface.md#timer-and-rtc-commands-10h17h
[timer example]: ../../guest/ticks.asm
[22-byte result buffer]: ../../firmware/lib/emulation/fat/fat.h
[File-reading example]: ../../guest/cat.asm
[control transactions]: control-interface.md#control-transactions
[guest test]: ../../guest/z8ctest.asm
[shared BDOS service]: bdos-service.md#shared-bdos-service-50h57h
[standalone runtime]: ../developer/zsdos-runtime.md
[runtime interface]: bdos-service.md#standalone-zsdos
[Drive and user behavior]:
  ../guides/cpm-on-fat.md#drive-letters-and-fat-directories
[Standalone clock interface]: bdos-service.md#standalone-zsdos
[individual calls]: #console-and-byte-io
[SIMH files and paper tape]: io-ports.md#simh-files-and-paper-tape
[FEh wire reference]: io-ports.md#simh-pseudo-device-feh
[SIMH HDSK controller]: io-ports.md#simh-hard-disk-controller-fdh
