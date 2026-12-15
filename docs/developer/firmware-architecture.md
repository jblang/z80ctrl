# Firmware architecture

If you're changing a monitor command, start with its entry in the
command table. If you're changing what happens when a program on the Z80
makes a request, start with the firmware handler for that request. The
tables here point to both the code and the host tests that exercise it.

## Source map

The [Rev 6 schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf) shows the GPIO connections, /WAIT signal, and bus ownership wiring.

| Location | Responsibility |
| --- | --- |
| [firmware/src](../../firmware/src) | Startup, command dispatch, file and memory operations, and CP/M and RomWBW loaders. |
| [firmware/include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | ACIA and z80ctrl ports, DMA, Altair floppy, block images, FAT handles, standalone BDOS, and CP/NET. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | Terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, ZMODEM, disassembler, and string parsing. |

## Handlers and matching tests

| Change | Start in the source | Host mocks |
| --- | --- | --- |
| Startup and command dispatch | [Startup](../../firmware/src/z80ctrl.c), [CLI](../../firmware/src/cli.c), [command table](../../firmware/src/cli_commands.h) | [Dispatch and guest launch](../../firmware/test/cli_mock_test.c) |
| Bus handoff, port mapping, and guest exit | [Bus control](../../firmware/lib/bus/bus.c), [run loop](../../firmware/lib/bus/z80.c), [I/O dispatcher](../../firmware/lib/bus/io.h) | [Reset timing](../../firmware/test/bus_reset_mock_test.c), [I/O map and run loop](../../firmware/test/io_mock_test.c) |
| DMA mailbox handling and byte I/O | [DMA](../../firmware/lib/emulation/dma.h), [z80ctrl ports](../../firmware/lib/emulation/control.c), [ACIA](../../firmware/lib/emulation/acia.h) | [DMA](../../firmware/test/dma_mock_test.c), [z80ctrl ports](../../firmware/test/control_mock_test.c), [ACIA](../../firmware/test/acia_mock_test.c) |
| IOX GPIO and SPI | [GPIO](../../firmware/lib/emulation/control.c), [SPI DMA](../../firmware/lib/emulation/dma.c), [MCP23S17 driver](../../firmware/lib/iox/mcp23s17.c) | [Expander and SPI bus](../../firmware/test/iox_mock.c), [DMA requests](../../firmware/test/dma_mock_test.c) |
| Memory transfers and file loading | [Memory](../../firmware/lib/bus/memory.c), [streams](../../firmware/lib/bus/memstream.c), [monitor file commands](../../firmware/src/file.c) | [Memory and file transfers](../../firmware/test/memory_transfer_mock_test.c) |
| Mounted images and floppy sectors | [Disk-image table](../../firmware/lib/emulation/diskimg.h), [floppy controller](../../firmware/lib/emulation/floppy.c), [AltairZ80 bootstrap](../../guest/assets/SIMHBOOT.BIN) | [Floppy and disk images](../../firmware/test/floppy_mock_test.c), [block DMA](../../firmware/test/dma_mock_test.c) |
| FAT handles, BDOS, and CP/NET | [FAT](../../firmware/lib/emulation/fat.h), [BDOS](../../firmware/lib/emulation/bdos.c), [CP/NET](../../firmware/lib/emulation/cpnet.c), [shared file mapping](../../firmware/lib/emulation/cpmfs.c), [FCB handling](../../firmware/lib/emulation/fcb.c) | [FAT](../../firmware/test/fat_mock_test.c), [BDOS](../../firmware/test/bdos_mock_test.c), [CP/M files](../../firmware/test/cpmfs_mock_test.c), [CP/NET](../../firmware/test/cpnet_mock_test.c) |
| Serial, SPI, timer, and GPIO drivers | [AVR interfaces and pin routing](../../firmware/lib/avr/README.md), [chip selects](../../firmware/lib/peripherals/chipsel.c) | [UART](../../firmware/test/avr_uart_mock_test.c), [SPI](../../firmware/test/avr_spi_mock_test.c), [timer](../../firmware/test/avr_timer_mock_test.c), [header checks](../../firmware/test/avr) |
| Transfer formats and parsing | [Intel HEX](../../firmware/lib/util/ihex.c), [X/Ymodem](../../firmware/lib/util/xmodem.c), [ZMODEM](../../firmware/lib/util/zmodem.c), [disassembler](../../firmware/lib/util/disasm.c), [strings](../../firmware/lib/util/strutil.c) | [HEX](../../firmware/test/ihex_mock_test.c), [X/Ymodem](../../firmware/test/xmodem_mock_test.c), [ZMODEM](../../firmware/test/zmodem_mock_test.c), [disassembly](../../firmware/test/disasm_mock_test.c), [strings](../../firmware/test/strutil_mock_test.c) |
| RTC and video | [RTC drivers](../../firmware/lib/peripherals), [TMS9918A](../../firmware/lib/peripherals/tms9918.c) | [DS1302](../../firmware/test/rtc_ds1302_mock_test.c), [DS1306](../../firmware/test/rtc_ds1306_mock_test.c), [multicolor names](../../firmware/test/tms_multicolor_mock_test.c) |
| ZSDOS and CP/NET clock calls | [Guest clock adapter](../../firmware/lib/emulation/cpmclock.c) | [Clock calls](../../firmware/test/cpmclock_mock_test.c) |

For the path from /WAIT through I/O dispatch to DMA execution, see the
**Z80 bus and memory** and **Emulated devices** groups in the
[generated firmware reference](build-docs.md#generate-the-firmware-reference).
When changing a guest service, check its [wire layout and status codes](../reference/dma-and-byte-io.md)
and the [assembly calling conventions](../reference/guest-assembly.md).

### Monitor and memory helpers

Each row in [cli_commands.h](../../firmware/src/cli_commands.h) supplies the
strings, handler and operand counts for one command. The dispatcher generates
three tables in the same order in AVR flash. Keep a feature guard around the
whole row. An empty help string hides an alias even in compact help builds.
Check argument limits and aliases in the dispatch mock with the feature
enabled and disabled.

- Use [parse_uint](../../firmware/lib/util/strutil.h) for a bounded number
  and its `_err` variant when the monitor should print the diagnostic.
  `filename_with_suffix` checks the destination size before writing.
- [ffw_write_exact](../../firmware/lib/util/ffwrap.h) reports a short write
  as `FR_DENIED` even when FatFs returns success. Use `ffw_write` to print
  the error as well. A partial write can leave bytes in the file.
- Hold the bus for the whole [memory transfer](../../firmware/lib/bus/memory.h).
  `mem_read16` and `mem_write16` use the current mapping and wrap through
  address zero. Check a service's buffer limits before calling them.
  The banked routines add `base_addr` and leave the last 64 KiB window
  selected. Use a `_P` writer for data in AVR program memory.

### Z80 disassembler

The [opcode map] defines the instruction families and their spellings.
The [decoder] turns them into tables in AVR flash. Both the monitor's
`disasm` command and its opcode watch use the same decoder.

To decode one instruction, pass a `DISASM_TEXT_SIZE` buffer and a byte
callback to `disasm`. Use `disasm_ctx` when the callback needs a context.
The return value counts output characters. Count callback reads for the
instruction length. The [C interface] documents both calls.

The [decoder tests] check the text and byte consumption. The [assembler
comparison] checks complete monitor listings. For the size of the code
and tables, see the [Rev 6 measurements].

### Follow a CP/M file copy

Suppose you copy a file from one shared directory to another in
RomWBW. NDOS looks at the drive letter to decide where to send each
request. For a local drive, NDOS passes the request to the system BDOS.
For a mapped drive it calls SNIOS, which sends the AVR one [50h request](../reference/dma-and-byte-io.md#shared-bdos-service-0x50)
for each 128-byte record. This reaches the same [BDOS handler](../../firmware/lib/emulation/bdos.c)
that standalone ZSDOS uses. If both files are on local disks, you can
see block DMA in the trace without seeing a single mapped record request.

A copy reads a record from the source, writes it to the destination,
then goes back to the source for the next record. Both files fit in
the [two FAT file slots](../../firmware/lib/emulation/cpmfs.c), so the
AVR can keep them open for the whole copy. The clients also share one
directory cursor. The handler holds one record on the AVR stack and
usually only has to write back the FCB fields that changed. Requests
for file metadata don't need the record buffer.

The [warm copy test](../../firmware/test/cpmfs_mock_test.c) does this
for 130 records, enough to cross a 16 KiB boundary. After the initial
opens, there should be no more opens, directory reads, metadata lookups
or syncs in the copy loop. The test closes the copy, reopens it and
checks the data. If you're timing this on a board, include the final
close and use the same card, clock and file for each run.

[opcode map]: ../../firmware/lib/util/disasm_opcodes.h
[decoder]: ../../firmware/lib/util/disasm.c
[C interface]: ../../firmware/lib/util/disasm.h
[decoder tests]: ../../firmware/test/disasm_mock_test.c
[assembler comparison]: host-integration.md#check-the-assembler-listing
[Rev 6 measurements]: plans/complete/disassembler-size.md
