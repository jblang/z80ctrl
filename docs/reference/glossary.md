# Glossary

These are the short names you'll meet most often in the z80ctrl guides.

## Hardware

- **AVR.** The microcontroller on the z80ctrl board. It runs the monitor and
  handles I/O for the Z80.
- **Guest.** The Z80 and whatever it's running, as opposed to the AVR
  firmware.
- **IOX.** The [SPI I/O expander] board, or one of its MCP23S17 chips.
- **Rev.** A circuit board revision, such as Rev 6. The control interface has
  its own revision number, described below.
- **Wait range.** The I/O addresses for which z80ctrl makes the Z80 wait. You
  choose it with [jumper J4].

## Talking to the AVR

- **Control interface.** The two I/O ports, CTRL and DATA, that Z80 programs
  use to [ask the AVR for services]. **Control interface revision 1** is the
  version of that protocol. The firmware and guest programs must agree on it,
  whichever board you have.
- **DMA.** Direct memory access. The AVR takes over the bus and reads or
  writes the Z80's RAM itself.
- **PRG.** A [native z80ctrl program] with a six-byte header.
- **SYSINFO.** The control command a program uses to [find out what the
  firmware supports].

## CP/M and file sharing

- **BDOS.** The part of CP/M that programs call to use files and the console.
- **CP/NET.** Software that gives a directory on the SD card a drive letter
  inside CP/M.
- **FCB.** File control block, the 36-byte record a CP/M program uses to name
  a file and keep its place in it.
- **NDOS.** The part of CP/NET that decides whether a file request goes to a
  local disk or a shared directory.
- **Requester** or **client.** The CP/NET software that runs on the Z80.
- **Share** or **export.** An SD card directory you've made available to CP/M
  with the monitor's [`share` command].
- **SNIOS.** The part of the CP/NET requester that talks to z80ctrl.
- **ZSDOS.** A replacement for the CP/M 2.2 BDOS. z80ctrl uses a version of it
  to [run COM files from the SD card].

## Disk images

- **HBIOS.** The part of RomWBW that talks to the hardware.
- **HDSK.** The hard disk controller z80ctrl emulates. It comes from the SIMH
  AltairZ80 simulator, and RomWBW uses it to read disk images.
- **SIMH.** A collection of computer simulators. z80ctrl can use [disk images]
  made for its AltairZ80 simulator.
- **Slice.** One of the 8 MiB CP/M disks inside a [RomWBW disk image].

[SPI I/O expander]: ../hardware/io-expander.md
[jumper J4]: classic-jumpers.md#j4-io-wait-address
[ask the AVR for services]: control-interface.md#control-transactions
[native z80ctrl program]: ../guides/native-programming.md
[find out what the firmware supports]: control-interface.md#sysinfo-01h
[`share` command]: monitor-commands.md#disk-images-and-directory-exports
[run COM files from the SD card]: ../guides/cpm-on-fat.md
[disk images]: ../guides/altairz80-disk-images.md
[RomWBW disk image]: ../guides/romwbw.md
