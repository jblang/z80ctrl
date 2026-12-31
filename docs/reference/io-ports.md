# I/O port reference

This page is for anyone writing software that talks to z80ctrl's emulated
devices or adding a board that needs ports of its own. It lists the default
port assignments and describes the SIMH pseudo-device, hard disk controller
and serial ports. For the CTRL and DATA ports, see the [control interface
reference].

## Default ports

The dispatcher uses the low eight address bits and only answers ports inside
the active J4 `/WAIT` quadrant. Use J4 pins 11–12 (`00h–FFh`) for all ports, or
pins 3–4 (`00h–3Fh`) to cover Quadrant 0 while letting external hardware in the
other quadrants run unwaited (disabling `A9h–AAh`, `FDh` and `FEh`). Rev 5/6
firmware built with `IOWAIT_ALL` probes J4 at startup and disables software
peripherals outside the detected quadrant (marked `(disabled)` in `survey`).
If you move an emulated port, J4 must still cover it.

| Quadrant (J4) | Ports (hex) | Type | Use |
| --- | --- | --- | --- |
| `00h–3Fh` (3–4) | `05–06` | SW | `z80ctrl` CTRL and DATA |
| `00h–3Fh` (3–4) | `08–0A` | SW | Optional Altair 88-DISK floppy (`FEAT_SIMH_FLOPPY=1`); write `08` selects drive |
| `00h–3Fh` (3–4) | `10–17` | SW | ACIA0 (`10–11`, UART0 console), ACIA1 (`12–13`, aux/tape), ACIA2–3 (`14–17`, detached until `attach`) |
| `00h–3Fh` (3–4) | `00–04`, `07`, `0B–0F`, `18–3F` | — | Unassigned in Quadrant 0 |
| `40h–7Fh` (5–6) | `78–7C` | HW | External bank-switch hardware (`MEM_BANK_BASE`, `FEAT_BANKING=1`); `MM_Z80CTRL` and AltairZ80 CP/M 3 use `78` |
| `80h–BFh` (7–8) | `A9–AA` | SW | MSX keyboard column and row (`MSX_KEY_BASE`, `FEAT_MSX_KEY=1`) |
| `80h–BFh` (7–8) | `BE–BF` | HW | Autodetected TMS9918A video (`FEAT_TMS9918=1`) |
| `C0h–FFh` (9–10) | `FD` | SW | SIMH hard disk controller (`FEAT_SIMH_HDSK=1`) |
| `C0h–FFh` (9–10) | `FE` | SW | SIMH003 pseudo-device (`FEAT_SIMH_PSEUDO=1`) |
| `C0h–FFh` (9–10) | `FF` | HW | SN76489 sound (`SN76489_PORT`, `FEAT_SN76489=1`) |

`SW` ports are emulated by the AVR and require J4 `/WAIT` coverage; `HW` ports
belong to external hardware and run unwaited outside J4. All four ACIA pairs
remain available with `FEAT_SIMH_FLOPPY=0`. See [J4 jumper settings] for pin
mappings.

## SIMH pseudo-device (FEh)

The stock firmware includes the SIMH003 pseudo-device at `FEh` for AltairZ80
compatibility. Each command begins with an OUT to the port. All following
parameters and reply bytes also use that port. Multi-byte numbers are
little-endian.

| Command (hex) | Following I/O |
| --- | --- |
| 00–02, 0F | Unsupported nested debug timers (ignored). AltairZ80 `TIMER.COM` returns cleanly as a no-op. |
| 03 / 04 / 05 | Rewind ACIA1 reader / attach input and read status / detach input. |
| 06 | Read the NUL-terminated version `SIMH003`. |
| 07 / 09 | Read six BCD ZSDOS bytes (YY MM DD HH MM SS) / five CP/M 3 bytes (day number since 1978-01-01, starting at 1, followed by BCD HH MM SS). |
| 08 / 0A | Set the board RTC. Write the 16-bit guest address of the corresponding clock record, low byte first. |
| 0B / 0D / 12 | Unsupported banking queries. Reply with zero. |
| 0C | Consume and ignore the legacy bank selector byte. |
| 0E | Reset the parser, filename enumeration and command-tail address. |
| 10 / 11 | Attach ACIA1 output and read status / detach output. |
| 13 / 14 | Ignore legacy CPU type requests. |
| 15 / 16 | Unsupported periodic interrupt controls (ignored). |
| 17 / 18 / 21 | Consume and ignore two legacy interrupt parameter bytes. |
| 19 / 1A | Reset stopwatch / read latched 16-bit elapsed milliseconds. |
| 1B | Legacy idle command. Returns immediately. |
| 1C / 1D | Read path separator / read successive NUL-terminated wildcard matches, ending with an empty name. |
| 1E | Unsupported URL fetch (ignored; `SIMH003` causes `URL.COM` to exit). |
| 1F / 20 | Read / write 16-bit CPU frequency in kHz. Zero selects maximum speed. |
| 22 | Write the four-byte command-tail address (upper two bytes must be zero). |

Finish writing the parameters before issuing another command. If a
parameter is due, even `0Eh` counts as data. The FEh reset preserves
the stopwatch, CPU speed and tape attachments.

Both formats use the same board RTC as the monitor's `date` command,
standalone ZSDOS and FAT timestamps. **Commands 08h and 0Ah change the
board clock.** The change survives guest exit and Z80 reset.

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

SIMH banking commands `0Bh–0Dh` and `12h` are unused because the regenerated
AltairZ80 CP/M 3 BIOS uses the native two-window 512 KiB RAM mapper on port
78h. It keeps physical page 1 mapped at 8000h–FFFFh, selecting page 0 or
pages 2–15 below 8000h for logical banks 0–14. The bank-switch routine
executes in common RAM.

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
You can also send `1Dh` before each name.
Use `0Eh` to abandon the search before starting another one.

For the ACIA1 reader, `04h` opens an existing input file. For the punch, `10h`
creates or **truncates** the output file. Read FEh once for status, zero on
success or one on failure. Either command can replace a file attached to that
direction, but fails if the direction uses a UART. Transfer data through the
[ACIA1 ports]. Guest exit and Z80 reset close files attached through FEh.

## SIMH hard disk controller (FDh)

The stock firmware includes HDSK at `FDh` for AltairZ80 compatibility
independently of the SIMH pseudo-device. HDSK units 0–3 map to monitor image
slots 8–11 (`I:`–`L:`). Geometry defaults by drive letter and image size, and
`mount` accepts an optional `[128|512]` sector-size override:

- Slots `A:`–`H:` (0–7) hold either 137-byte Altair/AltairZ80 floppies (77 or
  254 tracks) or 512-byte raw block disks for RomWBW and native `CTRL`/`DATA`
  (`20h–2Fh`). Each OS sees only the drives matching its controller; the other
  type appears empty.
- Slots `I:`–`L:` (8–11) hold SIMH `FDh` hard disks. An exact 8 MiB image
  (8,388,608 bytes) defaults to AltairZ80 128-byte geometry and appears in
  `mount` with the suffix `HDSK SIMH`. Other nonempty 512-byte multiples
  (excluding standard floppy sizes) default to 512-byte geometry (256 sectors
  per track, up to 8192 tracks). Pass `512` (for example,
  `mount I: HD.IMG 512`) to mount an exact 8 MiB image with 512-byte `FDh`
  geometry, or `128` to require AltairZ80 geometry on an exact 8 MiB image.

The BIOS determines how many HDSK units CP/M can use. The supplied
CP/M 2.2 disk maps units 0–1 to `I:` and `J:`. The supplied CP/M 3 disk
maps units 0–3 to `I:` through `L:`.

AltairZ80 hard disks use 8 MiB images with 2048 tracks, 4096 bytes per
track, six reserved tracks and 4096-byte allocation blocks. Each track
contains 32 sectors of 128 bytes. Mount one directly with `mount I: I.DSK`.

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

```mermaid
stateDiagram-v2
    accTitle: SIMH FDh hard disk staged write lifecycle
    [*] --> Idle
    Idle --> Params: OUT 03h (write)
    Params --> Params: OUT unit, sector, track(2), addr(1)
    Params --> Staged: 6th OUT (addr hi) -> DMA read from RAM
    Staged --> Idle: IN status (writes & syncs block -> 0/1)
    Params --> Idle: 32x OUT 01h recovery
    Staged --> Idle: OUT (any) / unmount / native 20h–2Fh
```

The final address OUT stages the guest-memory transfer while the AVR
owns the bus. The status IN accepts a write. A reset before that IN,
unmounting the target image (even if another image replaces it in the
same slot), or issuing a native block command (`20h–2Fh`) cancels the
staged write.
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
inspect configured and detected peripherals. Normal guest exit resets the four
control bytes and syncs any attached ACIA output files. Monitor attachments and
file positions persist unless a guest detaches or replaces them.

Programs that need to open files themselves can use the [native FAT calls].

[J4 jumper settings]: classic-jumpers.md#j4-io-wait-address
[attach]: monitor-commands.md#io-and-terminal
[survey]: monitor-commands.md#peripheral-survey
[control interface reference]: control-interface.md
[native FAT calls]:
  control-interface.md#native-fat-files-and-directories-30h4fh
[ACIA1 ports]: #acia-serial-ports
[SIMH reader]: #simh-files-and-paper-tape
