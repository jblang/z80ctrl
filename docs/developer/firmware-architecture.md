# Firmware architecture

The AVR runs the monitor, controls the Z80 bus, and services I/O requests from
the guest. The [source map] locates each subsystem. For a particular change,
see the [monitor implementation] or look up the [handler and its host tests].

## Bus ownership during `loadbin` and `run`

At the monitor prompt, the AVR owns the Z80 bus. The [`loadbin` handler][load
command] passes `mem_write_banked` to the file loader and returns to the prompt
after the transfer. The [`run` handler][run command] resumes execution, or
resets the Z80 first if you supply a start address.

```mermaid
flowchart TD
    accTitle: Bus ownership from the monitor prompt to a running Z80 and back
    accDescr: The AVR holds the bus while loadbin copies the program. Run gives the bus to the Z80. On a break the AVR takes it back.
    monitor["Monitor prompt<br/>AVR owns the bus"]
    monitor -->|loadbin| load["Read the file with FatFs<br/>and write it to Z80 RAM"]
    load -->|Load complete| monitor
    monitor -->|run| start["AVR releases the bus<br/>and starts the clock"]
    start --> guest["Z80 executes from RAM<br/>AVR services emulated ports"]
    guest -->|Break condition| stop["AVR stops the clock<br/>and reclaims the bus"]
    stop --> monitor
```

## From a port write to a DMA reply

When the running guest issues a prepared native FAT read, the [port dispatcher]
samples the byte while the board holds /WAIT low. Asserting /BUSRQ releases
/WAIT so the Z80 can finish the cycle and grant the bus. The AVR can then write
the file contents to RAM and make the reply available on DATA.

```mermaid
sequenceDiagram
    accTitle: Bus handoff for a successful native file read
    participant Z as Z80
    participant A as AVR firmware
    participant M as Z80 RAM
    Z->>A: OUT to CTRL (READ opcode)
    Note over A: Control dispatcher schedules execution
    A->>Z: Assert /BUSRQ, releasing /WAIT
    Z-->>A: Grant bus (/BUSACK low)
    A->>M: Write file contents
    A->>Z: Release bus
    Z->>A: Read DATA reply
```

If the bus request times out, the dispatcher clears the pending callback
without running it. See the [Rev 6 schematic] for the signal wiring and
the **Z80 bus and memory** and **Emulated devices** groups in the
[generated firmware reference] for the handlers.

When changing a guest service, check its [wire layout and status codes] and the
[assembly calling conventions]. For the drivers that use these services under
RomWBW, see the [RomWBW port].

## Source map

| Location | Responsibility |
| --- | --- |
| [src](../../firmware/src) | Startup, command dispatch, file and memory operations, and CP/M and RomWBW loaders. |
| [include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | Native control commands, [program loader](../../firmware/lib/emulation/dma.c), IOX GPIO, MSX keyboard and calendar conversions. |
| [lib/emulation/fat](../../firmware/lib/emulation/fat) | Native FAT commands, access checks, file handles, directory cursors and path operations. |
| [lib/emulation/bdos](../../firmware/lib/emulation/bdos) | Shared BDOS service, standalone launch, exported drives and CP/M file operations. |
| [lib/emulation/simh](../../firmware/lib/emulation/simh) | SIMH pseudo-device, serial ports, mounted images and disk controllers. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | Terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, ZMODEM, disassembler, and string parsing. |

For a guest I/O request, start in [io.c]. The low byte of the port address
selects the handler. These are the stock assignments.

| Port | Where to follow the request |
| --- | --- |
| 05h–06h | [control.c](../../firmware/lib/emulation/control.c) frames the command and DATA stream, including SYSINFO, timer, [IOX GPIO and SPI](../../firmware/lib/emulation/iox.c), [native FAT](../../firmware/lib/emulation/fat/fat.c) and [BDOS](../../firmware/lib/emulation/bdos/bdos.c). |
| 08h–0Ah, FDh | [floppy.c](../../firmware/lib/emulation/simh/floppy.c) and [hdsk.c](../../firmware/lib/emulation/simh/hdsk.c) use [image.c](../../firmware/lib/emulation/simh/image.c) for mounts and [sector.c](../../firmware/lib/emulation/simh/sector.c) for transfers. |
| 10h–17h | [acia.c](../../firmware/lib/emulation/simh/acia.c) routes four 6850 pairs to UARTs or files. The SIMH [reader and punch](../../firmware/lib/emulation/simh/tape.c) use ACIA1. |
| A9h–AAh | [msxkey.c](../../firmware/lib/emulation/msxkey.c) translates UART input into keyboard matrix rows. |
| FEh | [simh.c](../../firmware/lib/emulation/simh/simh.c) decodes commands for tape, file searches, timers, CPU speed, clocks and interrupts. |

The disk controllers and serial ports work with the FEh pseudo-device disabled.
[clock.c] handles FEh clock snapshots and reads guest records during the
deferred bus handoff. SIMH, standalone ZSDOS and CP/NET share the board RTC
through [calendar.c].

Standalone ZSDOS and CP/NET both enter [bdos_control_execute]. For a file call,
[drive.c] selects the directory and checks write protection. Follow the
operation from there. For example, [record.c] moves data between guest RAM
and FatFs, [cache.c] reuses open handles, and [fcb.c] updates extent fields.
See [handlers and matching tests] for the other operations.

Look for public functions by module prefix, such as `bdos_`, `fat_`,
`simh_` or `acia_`. For example, [bdos.h] declares the BDOS interface.
The prefixes of helpers in [internal.h] identify their files, such as
`record_transfer()` and `cache_open_record()`.

## Handlers and matching tests

Find the subsystem you're changing, then run its mocks with the [host tests].

| Change | Start in the source | Host mocks |
| --- | --- | --- |
| Startup and command dispatch | [Startup](../../firmware/src/z80ctrl.c), [CLI](../../firmware/src/cli.c), [program and script search path](../../firmware/lib/util/searchpath.c), [command table](../../firmware/src/cli_commands.h) | [Dispatch and guest launch](../../firmware/test/cli_mock_test.c) |
| Bus handoff, port mapping, and guest exit | [Bus control](../../firmware/lib/bus/bus.c), [run loop](../../firmware/lib/bus/z80.c), [I/O dispatcher](../../firmware/lib/bus/io.h) | [Reset timing](../../firmware/test/bus_reset_mock_test.c), [I/O map and run loop](../../firmware/test/io_mock_test.c) |
| Native control interface | [Command framing](../../firmware/lib/emulation/control.c), [program arguments](../../firmware/lib/emulation/dma.c), [native FAT](../../firmware/lib/emulation/fat/fat.h), [shared BDOS](../../firmware/lib/emulation/bdos/bdos.h) | [z80ctrl ports](../../firmware/test/control_mock_test.c), [bus dispatch](../../firmware/test/io_mock_test.c) |
| ACIA serial ports and paper tape | [Registers and attachments](../../firmware/lib/emulation/simh/acia.c), [reader and punch](../../firmware/lib/emulation/simh/tape.c) | [ACIA](../../firmware/test/acia_mock_test.c) |
| IOX GPIO | [GPIO](../../firmware/lib/emulation/iox.c), [MCP23S17 driver](../../firmware/lib/iox/mcp23s17.c) | [Expander and SPI bus](../../firmware/test/iox_mock.c) |
| MSX keyboard | [Matrix and row scans](../../firmware/lib/emulation/msxkey.c) | [UART input and modifiers](../../firmware/test/msxkey_mock_test.c) |
| Memory transfers and file loading | [Memory](../../firmware/lib/bus/memory.c), [streams](../../firmware/lib/bus/memstream.c), [monitor file commands](../../firmware/src/file.c) | [Memory and file transfers](../../firmware/test/memory_transfer_mock_test.c) |
| SIMH commands, time and interrupts | [Pseudo-device](../../firmware/lib/emulation/simh/simh.c), [file searches and tape paths](../../firmware/lib/emulation/simh/files.c), [timers and CPU speed](../../firmware/lib/emulation/simh/timing.c), [RTC transfers](../../firmware/lib/emulation/simh/clock.c), [interrupts](../../firmware/lib/emulation/simh/irq.c) | [Commands](../../firmware/test/simh_mock_test.c), [clocks](../../firmware/test/simh_clock_mock_test.c), [interrupts](../../firmware/test/simh_irq_mock_test.c) |
| Mounted images and controllers | [Mounts and image formats](../../firmware/lib/emulation/simh/image.c), [sector and block I/O](../../firmware/lib/emulation/simh/sector.c), [floppy](../../firmware/lib/emulation/simh/floppy.c), [HDSK](../../firmware/lib/emulation/simh/hdsk.c), [AltairZ80 bootstrap](../../guest/assets/SIMHBOOT.BIN) | [Image slots and transfers](../../firmware/test/simh_image_mock_test.c), [Floppy](../../firmware/test/floppy_mock_test.c), [HDSK](../../firmware/test/simh_hdsk_mock_test.c) |
| Native FAT handles | [Dispatch and access checks](../../firmware/lib/emulation/fat/fat.c), [files](../../firmware/lib/emulation/fat/file.c), [directories](../../firmware/lib/emulation/fat/directory.c), [paths](../../firmware/lib/emulation/fat/path.c) | [FAT](../../firmware/test/fat_mock_test.c) |
| BDOS and CP/NET | [Function numbers](../../firmware/lib/emulation/bdos/calls.h), [dispatch](../../firmware/lib/emulation/bdos/bdos.c), [standalone launch](../../firmware/lib/emulation/bdos/launch.c), [drive selection and reset](../../firmware/lib/emulation/bdos/drive.c), [errors](../../firmware/lib/emulation/bdos/error.c), [drive shares](../../firmware/lib/emulation/bdos/share.c) | [BDOS](../../firmware/test/bdos_mock_test.c), [CP/NET](../../firmware/test/cpnet_mock_test.c), [launch](../../firmware/test/cli_mock_test.c) |
| BDOS file operations | [FCB handling](../../firmware/lib/emulation/bdos/fcb.c), [cache](../../firmware/lib/emulation/bdos/cache.c), [record I/O](../../firmware/lib/emulation/bdos/record.c), [open, close and size](../../firmware/lib/emulation/bdos/metadata.c), [paths](../../firmware/lib/emulation/bdos/path.c), [directory search](../../firmware/lib/emulation/bdos/search.c), [delete, rename and attributes](../../firmware/lib/emulation/bdos/mutate.c) | [File operations](../../firmware/test/bdos_files_mock_test.c), [CP/NET FAT image](../../firmware/test/cpnet_fat_image_test.c) |
| Serial, SPI, timer, and GPIO drivers | [AVR interfaces and pin routing](../../firmware/lib/avr/README.md), [chip selects](../../firmware/lib/peripherals/chipsel.c) | [UART](../../firmware/test/avr_uart_mock_test.c), [SPI](../../firmware/test/avr_spi_mock_test.c), [timer](../../firmware/test/avr_timer_mock_test.c), [header checks](../../firmware/test/avr) |
| Transfer formats and parsing | [Intel HEX](../../firmware/lib/util/ihex.c), [X/Ymodem](../../firmware/lib/util/xmodem.c), [ZMODEM](../../firmware/lib/util/zmodem.c), [disassembler](../../firmware/lib/util/disasm.c), [strings](../../firmware/lib/util/strutil.c) | [HEX](../../firmware/test/ihex_mock_test.c), [X/Ymodem](../../firmware/test/xmodem_mock_test.c), [ZMODEM](../../firmware/test/zmodem_mock_test.c), [disassembly](../../firmware/test/disasm_mock_test.c), [strings](../../firmware/test/strutil_mock_test.c) |
| RTC and video | [RTC drivers](../../firmware/lib/peripherals), [TMS9918A](../../firmware/lib/peripherals/tms9918.c) | [DS1302](../../firmware/test/rtc_ds1302_mock_test.c), [DS1306](../../firmware/test/rtc_ds1306_mock_test.c), [multicolor names](../../firmware/test/tms_multicolor_mock_test.c) |
| Calendar conversions for BDOS, CP/NET and SIMH | [RTC and guest date formats](../../firmware/lib/emulation/calendar.c) | [Calendar](../../firmware/test/calendar_mock_test.c) |

[bdos_control_execute]: ../../firmware/lib/emulation/bdos/bdos.c
[bdos.h]: ../../firmware/lib/emulation/bdos/bdos.h
[internal.h]: ../../firmware/lib/emulation/bdos/internal.h
[drive.c]: ../../firmware/lib/emulation/bdos/drive.c
[fcb.c]: ../../firmware/lib/emulation/bdos/fcb.c
[handlers and matching tests]: #handlers-and-matching-tests
[record.c]: ../../firmware/lib/emulation/bdos/record.c
[cache.c]: ../../firmware/lib/emulation/bdos/cache.c
[load command]: ../../firmware/src/file.c
[run command]: ../../firmware/src/z80.c
[Rev 6 schematic]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[generated firmware reference]: build-docs.md#generate-the-firmware-reference
[host tests]: firmware-build.md#run-the-host-tests
[source map]: #source-map
[monitor implementation]: monitor-implementation.md
[handler and its host tests]: #handlers-and-matching-tests
[port dispatcher]: ../../firmware/lib/bus/io.c
[wire layout and status codes]: ../reference/control-interface.md
[assembly calling conventions]: ../reference/guest-assembly.md
[RomWBW port]: romwbw-port.md
[io.c]: ../../firmware/lib/bus/io.c
[clock.c]: ../../firmware/lib/emulation/simh/clock.c
[calendar.c]: ../../firmware/lib/emulation/calendar.c
