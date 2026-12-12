# z80ctrl

z80ctrl is an AVR-based bootloader, debugger, and I/O controller for
Z80 retrocomputers. On an extended RC2014 backplane it provides the clock,
serial interface, boot loader, and SD storage.

- Run native z80ctrl programs and standalone CP/M applications from a FAT32 SD card.
- Boot Altair/SIMH disk images or a z80ctrl build of RomWBW. With CP/NET,
  RomWBW guests can access directories exported from the SD card.
- Inspect memory, disassemble instructions, single-step the Z80, and set
  breakpoints and watchpoints from the serial monitor.
- Expand the SPI bus with GPIO and a battery-backed clock.

![Assembled classic z80ctrl Rev 6 board](board.jpg)

## Get started

- [What you can do with z80ctrl](docs/overview.md)
- [Choose documentation by task and board revision](docs/README.md)
- [Getting started with z80ctrl hardware](docs/hardware/getting-started.md)
- [Firmware installation](docs/guides/firmware-installation.md)
- [Run a program from the monitor](docs/guides/monitor.md#run-your-first-program)
- [Test the monitor and guest software without a board](docs/guides/host-integration.md)
- [Build and test the firmware](docs/guides/developer.md#build-rev-6)

## Latest development build

Get the Rev 6 firmware, guest programs, and RomWBW in a single ZIP. Extract
it on your computer. Use `firmware/firmware.hex` to update the board and
copy the contents of `sd_card/` to the root of a FAT32 SD card.

- [Download the latest Rev 6 package](https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip)
- [Boot RomWBW on the 512 KiB CPU/RAM/RTC companion board](docs/guides/romwbw.md)

## Off-site resources

- [Hackaday project page](https://hackaday.io/project/158338-z80ctrl)
- [YouTube project playlist](https://www.youtube.com/watch?v=M8EIAxMpA-o&list=PLwP_dSEH4Oi_jAljWQ1H-TBiBL34LqYYm)
- [RC2014 discussion group](https://groups.google.com/forum/#!forum/rc2014-z80)
- [Retro-computing discussion group](https://groups.google.com/g/retro-comp)

## License

See the [license and third-party attribution](LICENSE.md).
