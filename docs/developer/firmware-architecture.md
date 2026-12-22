# Firmware architecture

The AVR runs the monitor, controls the Z80 bus, and services I/O requests
from the guest. The [source map](#source-map) locates each subsystem.
For a particular change, see the [monitor implementation](monitor-implementation.md)
or look up the [handler and its host tests](firmware-build.md#handlers-and-matching-tests).

## Bus ownership during `loadbin` and `run`

At the monitor prompt, the AVR owns the Z80 bus. The [`loadbin` handler][load command]
passes `mem_write_banked` to the file loader and returns to the prompt
after the transfer. The [`run` handler][run command] resumes execution,
or resets the Z80 first if you supply a start address.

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

When the running guest writes `SYS_GET_ARGS` to the DMA port, the
[port dispatcher](../../firmware/lib/bus/io.c) samples the opcode while
the board holds /WAIT low. Asserting /BUSRQ releases /WAIT so the Z80
can finish the cycle and grant the bus. The AVR can then write the
reply to RAM.

```mermaid
sequenceDiagram
    accTitle: Bus handoff for a successful SYS_GET_ARGS request
    participant Z as Z80
    participant A as AVR firmware
    participant M as Z80 RAM
    Z->>A: OUT to DMA port (SYS_GET_ARGS, 13h)
    Note over A: dma_command schedules execute
    A->>Z: Assert /BUSRQ, releasing /WAIT
    Z-->>A: Grant bus (/BUSACK low)
    A->>M: Write 8-byte mailbox reply and argument strings
    A->>Z: Release bus
    Z->>M: Read reply
```

If the bus request times out, the dispatcher clears the pending callback
without running it. See the [Rev 6 schematic] for the signal wiring and
the **Z80 bus and memory** and **Emulated devices** groups in the
[generated firmware reference] for the handlers.

When changing a guest service, check its [wire layout and status codes](../reference/dma-and-byte-io.md)
and the [assembly calling conventions](../reference/guest-assembly.md).
For the drivers that use these services under RomWBW, see the
[RomWBW port](romwbw-port.md).

## Source map

| Location | Responsibility |
| --- | --- |
| [src](../../firmware/src) | Startup, command dispatch, file and memory operations, and CP/M and RomWBW loaders. |
| [include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | DMA mailbox, z80ctrl control ports, IOX GPIO, MSX keyboard and calendar conversions. |
| [lib/emulation/fat](../../firmware/lib/emulation/fat) | Native FAT commands, access checks, file handles, directory cursors and path operations. |
| [lib/emulation/bdos](../../firmware/lib/emulation/bdos) | Shared BDOS mailbox, standalone launch, exported drives and CP/M file operations. |
| [lib/emulation/simh](../../firmware/lib/emulation/simh) | SIMH pseudo-device, serial ports, mounted images and disk controllers. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | Terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, ZMODEM, disassembler, and string parsing. |

For a guest I/O request, start in [io.c](../../firmware/lib/bus/io.c).
The low byte of the port address selects the handler. These are the stock
assignments.

| Port | Where to follow the request |
| --- | --- |
| 05h–06h | [control.c](../../firmware/lib/emulation/control.c) selects the timer, UART routing status or [IOX GPIO](../../firmware/lib/emulation/iox.c). |
| 07h | [dma.c](../../firmware/lib/emulation/dma.c) handles mailbox selection and launch arguments. It sends file requests to [fat.c](../../firmware/lib/emulation/fat/fat.c) and opcode 50h to [bdos_execute]. |
| 08h–0Ah, FDh | [floppy.c](../../firmware/lib/emulation/simh/floppy.c) and [hdsk.c](../../firmware/lib/emulation/simh/hdsk.c) use [image.c](../../firmware/lib/emulation/simh/image.c) for mounts and [sector.c](../../firmware/lib/emulation/simh/sector.c) for transfers. |
| 10h–17h | [acia.c](../../firmware/lib/emulation/simh/acia.c) routes four 6850 pairs to UARTs or files. The SIMH [reader and punch](../../firmware/lib/emulation/simh/tape.c) use ACIA1. |
| A9h–AAh | [msxkey.c](../../firmware/lib/emulation/msxkey.c) translates UART input into keyboard matrix rows. |
| FEh | [simh.c](../../firmware/lib/emulation/simh/simh.c) decodes commands for tape, file searches, timers, CPU speed, clocks and interrupts. |

The disk controllers and serial ports work with the FEh pseudo-device
disabled. [clock.c](../../firmware/lib/emulation/simh/clock.c) handles
FEh clock snapshots and reads guest records during the deferred bus
handoff. SIMH, standalone ZSDOS and CP/NET share the board RTC through
[calendar.c](../../firmware/lib/emulation/calendar.c).

Standalone ZSDOS and CP/NET both enter [bdos_execute]. For a file call,
[drive.c] selects the directory and checks write protection. Follow the
operation from there. For example, [record.c] moves data between guest RAM
and FatFs, [cache.c] reuses open handles, and [fcb.c] updates extent fields.
See [handlers and matching tests] for the other operations.

Look for public functions by module prefix, such as `bdos_`, `fat_`,
`simh_` or `acia_`. For example, [bdos.h] declares the BDOS interface.
The prefixes of helpers in [internal.h] identify their files, such as
`record_transfer()` and `cache_open_record()`.

[bdos_execute]: ../../firmware/lib/emulation/bdos/bdos.c
[bdos.h]: ../../firmware/lib/emulation/bdos/bdos.h
[internal.h]: ../../firmware/lib/emulation/bdos/internal.h
[drive.c]: ../../firmware/lib/emulation/bdos/drive.c
[fcb.c]: ../../firmware/lib/emulation/bdos/fcb.c
[handlers and matching tests]: firmware-build.md#handlers-and-matching-tests

[record.c]: ../../firmware/lib/emulation/bdos/record.c
[cache.c]: ../../firmware/lib/emulation/bdos/cache.c
[load command]: ../../firmware/src/file.c
[run command]: ../../firmware/src/z80.c
[Rev 6 schematic]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[generated firmware reference]: build-docs.md#generate-the-firmware-reference
