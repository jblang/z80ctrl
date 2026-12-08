# Firmware architecture

Use this map to find the handler for a monitor command or Z80 request.
The reference build is the ATmega1284P Rev 6 configuration. Read the matching
[classic schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf) when
working on GPIO routing, /WAIT, or bus ownership.

## Source map

| Location | Responsibility |
| --- | --- |
| [firmware/src](../../firmware/src) | Startup, command dispatch, file and memory operations, and CP/M and RomWBW loaders. |
| [firmware/include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | Byte channels, DMA, Altair floppy, block images, FAT handles, standalone BDOS, and CP/NET. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | Terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, disassembler, and string parsing. |

## Startup and monitor commands

`main()` initializes the terminal and enables interrupts for its UART
queues before printing the banner. It initializes the bus and port map,
configures the enabled video and sound hardware, installs the system tick
hook, and mounts the SD card. `cli_start()` tries `autoexec.z8c` and then
enters the interactive loop. [Startup](../../firmware/src/z80ctrl.c) ·
[CLI](../../firmware/src/cli.c)

The dispatcher reads a bounded line, splits it into arguments, and searches
the command table in AVR flash. A built-in receives `argc` and `argv` after
the dispatcher checks argument counts. Unrecognized command names enter
the CP/M and native-program lookup. The command table supplies names,
aliases, usage, and handlers. [Command table](../../firmware/src/cli_commands.h) ·
[Dispatch mock](../../firmware/test/cli_mock_test.c)

## From a Z80 port write to a DMA handler

1. The monitor loads the guest while the AVR owns the bus. The Z80 run
   loop releases the bus and starts the clock. It polls /WAIT, which the
   board asserts for the I/O addresses selected by `J4`.
   [Bus handoff](../../firmware/lib/bus/bus.c) · [Run loop](../../firmware/lib/bus/z80.c)
2. `iorq_dispatch()` checks /RD or /WR and selects the device using the
   low eight address bits. Separate read and write maps allow direction-specific
   aliases. Byte-channel endpoints pass values directly to their selected
   UART, ACIA, IOX, or FAT backend.
   [Device table](../../firmware/lib/bus/io_devices.h) ·
   [Dispatch](../../firmware/lib/bus/io.c) · [Channels](../../firmware/lib/emulation/channel.c)
3. On port `0x07`, the command byte after the two mailbox address bytes
   schedules a deferred DMA handler. The dispatcher requests the bus and
   invokes the handler after bus acquisition. The handler validates and
   transfers the mailbox and buffers in the guest's current bank mapping.
   It writes the results before the dispatcher hands the bus back.
   [DMA service](../../firmware/lib/emulation/dma.c) ·
   [Memory](../../firmware/lib/bus/memory.c)
4. At guest exit, the run loop releases guest resources, resets the
   timer and serial services, and reacquires the bus for the monitor.
   [Run loop cleanup](../../firmware/lib/bus/z80.c)

See the [DMA and byte-I/O reference](../reference/dma-and-byte-io.md) for
wire layouts. Use the [I/O map mock](../../firmware/test/io_mock_test.c),
[DMA mock](../../firmware/test/dma_mock_test.c), and
[channel mock](../../firmware/test/channel_mock_test.c) to check affected
paths before running the [guest suites](../../guest/TESTS.md) on a board.

## Storage paths

Monitor file commands and guest FAT handles use FatFs on the SD card.
The block and Altair controllers address file contents as disk sectors.
They share the mounted images but apply different sector geometry. The
Altair boot loader reads the boot sector and loads the embedded SIMH
boot code needed by the SIMH BIOS. [Disk mounts](../../firmware/lib/emulation/diskimg.c) ·
[Floppy controller](../../firmware/lib/emulation/floppy.c) ·
[Embedded boot code](../../firmware/lib/emulation/simhboot.h)

Standalone BDOS and CP/NET share the FCB and FAT-to-CP/M file mapping.
FatFs reaches the SD interface through its disk I/O adapter. The block
and filesystem paths coordinate flushing and protect mounted images from
conflicting writes. [CP/M file mapping](../../firmware/lib/emulation/cpmfs.c) ·
[FCB](../../firmware/lib/emulation/fcb.c) · [Disk I/O adapter](../../firmware/lib/fatfs/diskio.c) ·
[SD driver](../../firmware/lib/peripherals/mmc.c)

## Console, debugger, and peripherals

The UART driver fills and drains interrupt-driven RX and TX queues.
Terminal wrappers adapt the primary UART for monitor input and output.
The debugger controls the clock, observes cycles, and delegates
instruction decoding to a disassembler that consumes bytes through
a callback. The monitor's load and save commands use Intel HEX or
binary memory streams. [AVR routing notes](../../firmware/lib/avr/README.md) ·
[Terminal](../../firmware/lib/util/term.c) · [Disassembler](../../firmware/lib/util/disasm.c) ·
[Intel HEX](../../firmware/lib/util/ihex.c)

The SPI backend serves the SD card and MCP23S17. Chip select routing is
board-dependent. The expander supplies both Z80 bus signals and optional
external GPIO. The video driver initializes TMS9918A text mode and can
write characters as well as video RAM and registers. SST flash erase and
write require a build with `SST_FLASH`. [Chip selects](../../firmware/lib/peripherals/chipsel.c) ·
[Expander](../../firmware/lib/iox/mcp23s17.c) · [Video](../../firmware/lib/peripherals/tms9918.c) ·
[Flash](../../firmware/lib/peripherals/sst39sf0x0.c)
