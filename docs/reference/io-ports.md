# I/O port reference

This page is for anyone writing software that talks to z80ctrl's emulated
devices or adding a board that needs ports of its own. It lists the default
port assignments and describes the SIMH pseudo-device, hard disk controller
and serial ports. For the CTRL and DATA ports, see the [control interface
reference].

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

## SIMH pseudo-device (FEh)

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

### SIMH files and paper tape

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

For the ACIA1 reader, `04h` opens an existing input file. For the punch, `10h`
creates or **truncates** the output file. Read FEh once for status, zero on
success or one on failure. Either command can replace a file attached to that
direction, but fails if the direction uses a UART. Transfer data through the
[ACIA1 ports]. Guest exit and Z80 reset close files attached through FEh.

## SIMH hard disk controller (FDh)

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

## ACIA serial ports

The base port reads status and writes control. The next port reads or writes
one byte. Poll bit 0 before reading and bit 1 before writing.

| Status bit | Meaning |
| --- | --- |
| 0 (RDRF) | Input is ready. A regular file stays ready and returns `1Ah` at EOF. |
| 1 (TDRE) | The UART has transmit space or an output file is attached. |
| 7 (IRQ) | RX-ready with receive interrupts enabled. This is a status flag only. |

With no attachments or active tape reader, reads fall through to external
hardware or return `FFh` on an undriven bus. With one direction attached, the
other normally reports no readiness. A direct read from a detached input
returns zero and writes to a detached output are discarded.

The [SIMH reader] has its own status rules. At EOF it returns `1Ah` once, then
clears RDRF until rewound or replaced. In tape reader mode ACIA1 ignores the
control bits and reports transmit space even with no punch attached.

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

Older firmware used `00h–03h` for serial ports and DMA opcodes `18h` and `19h`
to open files as serial channels. Programs that need to open files themselves
can use the [native FAT calls].

[J4 jumper settings]: classic-jumpers.md#j4-io-wait-address
[attach]: monitor-commands.md#io-and-terminal
[survey]: monitor-commands.md#peripheral-survey
[control interface reference]: control-interface.md
[native FAT calls]:
  control-interface.md#native-fat-files-and-directories-30h4fh
[ACIA1 ports]: #acia-serial-ports
[SIMH reader]: #simh-files-and-paper-tape
