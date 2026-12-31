# Firmware architecture

This page is for anyone navigating or modifying code under `firmware/`. The AVR
acts as three things in one binary: the serial monitor, the Z80 bus master, and
an emulated-I/O coprocessor. Start with the [source map] to find a directory,
look up a subsystem in [handlers and matching tests], or jump to [where to go
next] for deeper guides.

## System layers and execution model

```mermaid
---
title: Firmware layers and AVR/host portability seam
---
block-beta
    columns 6

    src["src/ — Monitor CLI, file & memory commands, guest loaders"]:6

    bus["lib/bus/ — Bus control, run/debug loops,<br/>IORQ dispatch, banked memory"]:3
    emu["lib/emulation/ — Control framing, native FAT,<br/>BDOS/CP/NET, SIMH, ACIA, IOX, MSX"]:3

    per["lib/peripherals/ & lib/iox/<br/>SD, RTC, TMS9918A, SN76489, flash, MCP23S17"]:2
    fat["lib/fatfs/<br/>FatFs & diskio"]:2
    util["lib/util/<br/>harvard.h, disasm, ZMODEM/HEX, strings"]:2

    avr["lib/avr/ — ATmega1284P & AVR128DB64 HAL<br/>GPIO, UART, SPI, timer"]:3
    host["Host builds (Z80CTRL_HOST)<br/>board.c + RZ80, fat_image.h, unit mocks"]:3
```

The firmware is single-threaded with no RTOS. Foreground code runs either the
monitor CLI or one of the Z80 execution loops. Interrupts stay deliberately
narrow: UART0/1 RX/TX ring buffers (plus the break-key `WATCH_FLAG` and the
ZMODEM double-buffered RX hook) and a 100 Hz system timer feeding FatFs
`disk_timerproc` and monotonic timing.

On AVR targets, [harvard.h] keeps command tables, strings, and disassembler
tables in flash (`PROGMEM`) to protect the ATmega1284P's 16 KiB SRAM; on host
builds (`Z80CTRL_HOST`), those helpers compile as ordinary memory accesses.
Keep stack frames and static buffers bounded and check costs with [measuring
size and speed].

## Startup and hardware detection

Execution begins in `main()` in [z80ctrl.c](../../firmware/src/z80ctrl.c):

1. `term_init()` and `sei()` — start the console UART and enable interrupts
   before printing the banner, because startup output exceeds the TX FIFO.
2. `bus_init()` — claim bus ownership and configure the MCP23S17 expander ports
   and pull-ups.
3. `iorq_init()` — on Rev 5 and Rev 6 (when compiled with `IOWAIT_ALL`), probe
   J4 with `CLK` stopped to detect the active `/WAIT` quadrant.
4. `mem_detect()` — probe guest RAM and autodetect unbanked 64 KiB, two-window
   `MM_Z80CTRL`, or four-window `MM_Z2`.
5. `sn76489_mute()`, `ffw_init()`, and `tms_init()` — silence optional sound,
   mount the SD card with FatFs, and initialize optional video.
6. `cli_start()` — execute `/AUTOEXEC.Z8C` if present, then enter the monitor
   prompt for the lifetime of the firmware.

<a id="bus-ownership-during-loadbin-and-run"></a>

## Bus ownership and execution states

At the monitor prompt, the AVR owns the Z80 bus, so commands such as
`loadbin` (via `mem_write_banked`), `savebin` and `dump` access RAM directly.
Starting a guest with `run`, `boot` or `romwbw` hands the bus to the Z80. A
break (`Ctrl+]`, `HALT` or a breakpoint) pauses the guest and returns bus
control to the AVR while keeping open handles and control state until `run` or
`step` resumes or `reset` releases them.

```mermaid
stateDiagram-v2
    accTitle: Bus ownership across monitor, guest execution, and I/O handoff
    [*] --> Monitor

    state "AVR owns bus" as avr {
        Monitor: Monitor prompt
        Transfer: File or memory transfer
        Paused: Guest paused (handles & control state kept)

        Monitor --> Transfer: loadbin / savebin / dump
        Transfer --> Monitor: complete
        Paused --> Monitor: reset (releases handles)
    }

    state "Z80 owns bus" as z80 {
        Running: Z80 executing from RAM
        Wait: Held on /WAIT (J4 I/O port)
        Handoff: /BUSRQ → /BUSACK window

        Running --> Wait: IN / OUT on waited port
        Wait --> Handoff: AVR asserts /BUSRQ (releases /WAIT)
        Handoff --> Running: sync reply or DMA → release /BUSRQ
    }

    Monitor --> Running: run [addr] / boot / romwbw
    Paused --> Running: run / step
    Running --> Paused: Ctrl+], HALT, breakpoint
```

### Fast run loop vs. software-clocked debugger

Both execution engines live in [z80.c](../../firmware/lib/bus/z80.c):

- **`z80_run` (fast path).** Hardware PWM drives `CLK` (up to 10 MHz on a
  20 MHz AVR). The tight poll loop checks `/WAIT` (entering `iorq_dispatch()`),
  `WATCH_FLAG` (`Ctrl+]`), and `IOXINT`, reading `IOX_INTCAP` over SPI only
  when `/HALT` or `/RESET` asserts.
- **`z80_debug` (debugger path).** PWM stops and `debug_clock_edge` toggles
  `CLK` in software. `debug_filter_miss` skips unnecessary SPI bus snapshots,
  `instruction_start` tracks M1 prefix boundaries across stops, and the loop
  evaluates address and port breakpoints and watches (`opfetch`, `memrd`,
  `memwr`, `iord`, `iowr`).

<a id="from-a-port-write-to-a-dma-reply"></a>

## Guest I/O dispatch and DMA handoff

While the board holds `/WAIT` low during a port cycle, the Z80 still owns the
bus. The AVR asserts `/BUSRQ` to release `/WAIT` and waits for `/BUSACK`
before driving RAM, even on synchronous port replies. A deferred DMA callback
such as a native FAT read simply uses that granted bus window to copy data
into RAM before returning control to the Z80.

```mermaid
sequenceDiagram
    autonumber
    accTitle: Bus handoff for a native FAT file read
    participant Z as Z80
    participant W as Wait latch (J4)
    participant A as AVR firmware
    participant M as Z80 RAM

    Z->>W: OUT CTRL (READ opcode)
    W-->>Z: Hold /WAIT low
    W->>A: Port request sampled
    activate A
    Note over A: Control dispatcher schedules DMA callback
    A->>W: Assert /BUSRQ (releases /WAIT)
    alt Bus granted
        Z-->>A: Assert /BUSACK low
        A->>M: Write file contents
    else Bus request times out
        Note over A: Clear pending callback and set FFh reply
    end
    A->>Z: Release /BUSRQ (return bus)
    deactivate A
    Z->>A: IN DATA (reply or FFh)
```

For any guest I/O request, start in [io.c]. The low byte of the port address
selects the handler. These are the stock assignments:

| Port | Where to follow the request |
| --- | --- |
| 05h–06h | [control.c](../../firmware/lib/emulation/control.c) frames the command and DATA stream, including SYSINFO, timer, RTC, block disk (`20h–2Fh`), [IOX GPIO and SPI](../../firmware/lib/emulation/iox.c), [native FAT](../../firmware/lib/emulation/fat/fat.c) and [BDOS](../../firmware/lib/emulation/bdos/bdos.c). |
| 08h–0Ah, FDh | [floppy.c](../../firmware/lib/emulation/simh/floppy.c) and [hdsk.c](../../firmware/lib/emulation/simh/hdsk.c) use [image.c](../../firmware/lib/emulation/simh/image.c) for mounts and [sector.c](../../firmware/lib/emulation/simh/sector.c) for transfers. |
| 10h–17h | [acia.c](../../firmware/lib/emulation/simh/acia.c) routes four 6850 pairs to UARTs or files. The SIMH [reader and punch](../../firmware/lib/emulation/simh/tape.c) use ACIA1. |
| A9h–AAh | [msxkey.c](../../firmware/lib/emulation/msxkey.c) translates UART input into keyboard matrix rows. |
| FEh | [simh.c](../../firmware/lib/emulation/simh/simh.c) decodes commands for tape, file searches, timers, CPU speed, clocks and interrupts. |

The disk controllers and serial ports work with the FEh pseudo-device disabled.
[clock.c] handles FEh clock snapshots and reads guest records during the
deferred bus handoff. SIMH, standalone ZSDOS and CP/NET share the board RTC
through [calendar.c].

Standalone ZSDOS and CP/NET both enter [bdos_control_execute]. For a file call,
[drive.c] selects the directory and checks write protection. From there,
[record.c] moves data between guest RAM and FatFs, [cache.c] reuses open
handles, and [fcb.c] updates extent fields.

## Build configuration and board targets

- **Feature flags.** [emulation_config.h] defines compile-time `FEAT_*`
  switches and derived guards such as `FEAT_HARD_DISK`, `FEAT_DISK_IMAGES`, and
  `FEAT_CPM_FAT`. See [custom firmware] for supported combinations and port
  overrides.
- **Board revisions.** `BOARD_REV` selects [bus_rev34.h] (Rev 3/4) or
  [bus_rev56.h] (Rev 5/6) for direct-AVR versus MCP23S17 signal routing.
- **MCU HAL.** [AVR driver interfaces] documents the GPIO, UART, SPI, and timer
  backends for the ATmega1284P and AVR128DB64.
- **PlatformIO environments.** [avr.ini] holds shared AVR compiler and linker
  flags; [host.ini] configures native host builds and tool targets. See
  [firmware builds and unit tests] for build commands.

## Source map

| Location | Responsibility |
| --- | --- |
| [src](../../firmware/src) | Startup, command dispatch, file/memory operations, CP/M and RomWBW loaders, plus [hardware](../../firmware/src/hardware.c), [ColecoVision](../../firmware/src/coleco.c), and [benchmark](../../firmware/src/benchmark.c) commands. |
| [include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | Native control commands, [program loader](../../firmware/lib/emulation/dma.c), IOX GPIO, MSX keyboard and calendar conversions. |
| [lib/emulation/fat](../../firmware/lib/emulation/fat) | Native FAT commands, access checks, file handles, directory cursors and path operations. |
| [lib/emulation/bdos](../../firmware/lib/emulation/bdos) | Shared BDOS service, standalone launch, exported drives and CP/M file operations. |
| [lib/emulation/simh](../../firmware/lib/emulation/simh) | SIMH pseudo-device, serial ports, mounted images and disk controllers. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | `harvard.h`, terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, ZMODEM, disassembler, and string parsing. |

Look for public functions by module prefix, such as `bdos_`, `fat_`,
`simh_` or `acia_`. For example, [bdos.h] declares the BDOS interface.
The prefixes of helpers in [internal.h] identify their files, such as
`record_transfer()` and `cache_open_record()`.

## Handlers and matching tests

Find the subsystem you're changing, then run its mocks with the [host tests].

| Change | Start in the source | Host mocks |
| --- | --- | --- |
| Startup and command dispatch | [Startup](../../firmware/src/z80ctrl.c), [CLI](../../firmware/src/cli.c), [search path](../../firmware/lib/util/searchpath.c), [command table](../../firmware/src/cli_commands.h), [hardware](../../firmware/src/hardware.c), [ColecoVision](../../firmware/src/coleco.c), [benchmark](../../firmware/src/benchmark.c) | [Dispatch and guest launch](../../firmware/test/cli_mock_test.c) |
| Bus handoff, port mapping, and guest exit | [Bus control](../../firmware/lib/bus/bus.c), [run and debug loops](../../firmware/lib/bus/z80.c), [I/O dispatcher](../../firmware/lib/bus/io.h) | [Reset timing](../../firmware/test/bus_reset_mock_test.c), [I/O map and run loop](../../firmware/test/io_mock_test.c) |
| Native control interface | [Command framing](../../firmware/lib/emulation/control.c), [program arguments](../../firmware/lib/emulation/dma.c), [native FAT](../../firmware/lib/emulation/fat/fat.h), [shared BDOS](../../firmware/lib/emulation/bdos/bdos.h) | [z80ctrl ports](../../firmware/test/control_mock_test.c), [DMA and args](../../firmware/test/dma_mock_test.c), [bus dispatch](../../firmware/test/io_mock_test.c) |
| ACIA serial ports and paper tape | [Registers and attachments](../../firmware/lib/emulation/simh/acia.c), [reader and punch](../../firmware/lib/emulation/simh/tape.c) | [ACIA](../../firmware/test/acia_mock_test.c) |
| IOX GPIO | [GPIO](../../firmware/lib/emulation/iox.c), [MCP23S17 driver](../../firmware/lib/iox/mcp23s17.c) | [Expander and SPI bus](../../firmware/test/iox_mock.c) |
| MSX keyboard | [Matrix and row scans](../../firmware/lib/emulation/msxkey.c) | [UART input and modifiers](../../firmware/test/msxkey_mock_test.c) |
| Memory transfers and file loading | [Memory](../../firmware/lib/bus/memory.c), [streams](../../firmware/lib/bus/memstream.c), [monitor file commands](../../firmware/src/file.c) | [Memory and file transfers](../../firmware/test/memory_transfer_mock_test.c), [16-bit wrap](../../firmware/test/memory16_mock.c) |
| SIMH commands and timing | [Pseudo-device](../../firmware/lib/emulation/simh/simh.c), [file searches and tape paths](../../firmware/lib/emulation/simh/files.c), [CPU speed and stopwatch](../../firmware/lib/emulation/simh/timing.c), [RTC transfers](../../firmware/lib/emulation/simh/clock.c) | [Commands](../../firmware/test/simh_mock_test.c), [clocks](../../firmware/test/simh_clock_mock_test.c) |
| Mounted images and controllers | [Mounts and image formats](../../firmware/lib/emulation/simh/image.c), [sector and block I/O](../../firmware/lib/emulation/simh/sector.c), [floppy](../../firmware/lib/emulation/simh/floppy.c), [HDSK](../../firmware/lib/emulation/simh/hdsk.c), [AltairZ80 bootstrap](../../guest/assets/SIMHBOOT.BIN) | [Image slots and transfers](../../firmware/test/simh_image_mock_test.c), [Floppy](../../firmware/test/floppy_mock_test.c), [HDSK](../../firmware/test/simh_hdsk_mock_test.c) |
| Native FAT handles | [Dispatch and access checks](../../firmware/lib/emulation/fat/fat.c), [files](../../firmware/lib/emulation/fat/file.c), [directories](../../firmware/lib/emulation/fat/directory.c), [paths](../../firmware/lib/emulation/fat/path.c) | [FAT](../../firmware/test/fat_mock_test.c) |
| BDOS and CP/NET | [Function numbers](../../firmware/lib/emulation/bdos/calls.h), [dispatch](../../firmware/lib/emulation/bdos/bdos.c), [standalone launch](../../firmware/lib/emulation/bdos/launch.c), [drive selection and reset](../../firmware/lib/emulation/bdos/drive.c), [errors](../../firmware/lib/emulation/bdos/error.c), [drive shares](../../firmware/lib/emulation/bdos/share.c) | [BDOS](../../firmware/test/bdos_mock_test.c), [CP/NET](../../firmware/test/cpnet_mock_test.c), [launch](../../firmware/test/cli_mock_test.c) |
| BDOS file operations | [FCB handling](../../firmware/lib/emulation/bdos/fcb.c), [cache](../../firmware/lib/emulation/bdos/cache.c), [record I/O](../../firmware/lib/emulation/bdos/record.c), [open, close and size](../../firmware/lib/emulation/bdos/metadata.c), [paths](../../firmware/lib/emulation/bdos/path.c), [directory search](../../firmware/lib/emulation/bdos/search.c), [delete, rename and attributes](../../firmware/lib/emulation/bdos/mutate.c) | [File operations](../../firmware/test/bdos_files_mock_test.c), [CP/NET FAT image](../../firmware/test/cpnet_fat_image_test.c) |
| Serial, SPI, timer, and GPIO drivers | [AVR interfaces and pin routing](../../firmware/lib/avr/README.md), [chip selects](../../firmware/lib/peripherals/chipsel.c) | [UART](../../firmware/test/avr_uart_mock_test.c), [SPI](../../firmware/test/avr_spi_mock_test.c), [timer](../../firmware/test/avr_timer_mock_test.c), [header checks](../../firmware/test/avr) |
| Transfer formats and parsing | [Intel HEX](../../firmware/lib/util/ihex.c), [X/Ymodem](../../firmware/lib/util/xmodem.c), [ZMODEM](../../firmware/lib/util/zmodem.c), [disassembler](../../firmware/lib/util/disasm.c), [strings](../../firmware/lib/util/strutil.c) | [HEX](../../firmware/test/ihex_mock_test.c), [X/Ymodem](../../firmware/test/xmodem_mock_test.c), [ZMODEM](../../firmware/test/zmodem_mock_test.c), [disassembly](../../firmware/test/disasm_mock_test.c), [strings](../../firmware/test/strutil_mock_test.c) |
| Peripherals: SD, RTC, video, sound, and flash | [SD card](../../firmware/lib/peripherals/mmc.c), [RTC drivers](../../firmware/lib/peripherals), [TMS9918A](../../firmware/lib/peripherals/tms9918.c), [SN76489](../../firmware/lib/peripherals/sn76489.c), [SST flash](../../firmware/lib/peripherals/sst39sf0x0.c) | [DS1302](../../firmware/test/rtc_ds1302_mock_test.c), [DS1306](../../firmware/test/rtc_ds1306_mock_test.c), [multicolor names](../../firmware/test/tms_multicolor_mock_test.c) |
| Calendar conversions for BDOS, CP/NET and SIMH | [RTC and guest date formats](../../firmware/lib/emulation/calendar.c) | [Calendar](../../firmware/test/calendar_mock_test.c) |

## Where to go next

| Topic | Documentation |
| --- | --- |
| Monitor commands, guest loaders, floppy boot, ZMODEM | [Monitor implementation] |
| Guest OS runtimes | [Standalone ZSDOS runtime], [RomWBW port] |
| Wire protocols and port maps | [Control interface], [BDOS and CP/NET service], [I/O ports], [z80ctrl.asm reference] |
| Board wiring and MCU drivers | [Classic board design], [Rev 6 schematic], [AVR driver interfaces] |
| Builds, tests, and performance | [Firmware builds and unit tests], [Host integration tests], [Measuring size and speed], [Custom firmware] |
| Conventions and API reference | [Coding style], [generated firmware reference] |

[harvard.h]: ../../firmware/lib/util/harvard.h
[emulation_config.h]: ../../firmware/lib/emulation/emulation_config.h
[bus_rev34.h]: ../../firmware/lib/bus/bus_rev34.h
[bus_rev56.h]: ../../firmware/lib/bus/bus_rev56.h
[avr.ini]: ../../firmware/avr.ini
[host.ini]: ../../firmware/host.ini
[bdos_control_execute]: ../../firmware/lib/emulation/bdos/bdos.c
[bdos.h]: ../../firmware/lib/emulation/bdos/bdos.h
[internal.h]: ../../firmware/lib/emulation/bdos/internal.h
[drive.c]: ../../firmware/lib/emulation/bdos/drive.c
[fcb.c]: ../../firmware/lib/emulation/bdos/fcb.c
[handlers and matching tests]: #handlers-and-matching-tests
[record.c]: ../../firmware/lib/emulation/bdos/record.c
[cache.c]: ../../firmware/lib/emulation/bdos/cache.c
[Rev 6 schematic]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[generated firmware reference]: build-docs.md#generate-the-firmware-reference
[host tests]: firmware-build.md#run-the-host-tests
[firmware builds and unit tests]: firmware-build.md
[Host integration tests]: host-integration.md
[Measuring size and speed]: measuring-performance.md
[measuring size and speed]: measuring-performance.md
[Coding style]: coding-style.md
[Custom firmware]: ../guides/custom-firmware.md
[custom firmware]: ../guides/custom-firmware.md
[Classic board design]: ../hardware/classic-design.md
[AVR driver interfaces]: ../../firmware/lib/avr/README.md
[source map]: #source-map
[where to go next]: #where-to-go-next
[Monitor implementation]: monitor-implementation.md
[Standalone ZSDOS runtime]: zsdos-runtime.md
[RomWBW port]: romwbw-port.md
[Control interface]: ../reference/control-interface.md
[BDOS and CP/NET service]: ../reference/bdos-service.md
[I/O ports]: ../reference/io-ports.md
[z80ctrl.asm reference]: ../reference/guest-assembly.md
[io.c]: ../../firmware/lib/bus/io.c
[clock.c]: ../../firmware/lib/emulation/simh/clock.c
[calendar.c]: ../../firmware/lib/emulation/calendar.c
