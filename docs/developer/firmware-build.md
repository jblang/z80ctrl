# Firmware builds and unit tests

## Build Rev 6

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
and build the firmware.

```sh
pio run -e rev6
```

You can build from the [repository root](../../platformio.ini) or the
[`firmware/` directory](../../firmware/platformio.ini). Both projects load
the same [AVR settings](../../firmware/avr.ini) and
[host settings](../../firmware/host.ini). The Rev 6 environment selects
the ATmega1284P at 20 MHz, `BANK_PORT=0x78`, and the optional peripherals.
The build writes `firmware/.pio/build/rev6/firmware.hex` and prints the flash
and static RAM footprint.

See the [firmware installation guide](../guides/firmware-installation.md#select-firmware-features)
for build options. The [earlier size measurements] cover the switches at
`f37047b`. To compare current builds, use the [Rev 6 board tests].

## Run the host tests

PlatformIO builds the C tests with the native compiler on Linux or macOS.
On Windows use `host-win` to get PlatformIO's MinGW toolchain. The host
tests and Rev 6 build work without RomWBW or the host tool downloads.

```sh
pio run -e host -t check
```

Use `-t sanitize` for a separate ASan and UBSan build on supported hosts.
This target fails if the compiler lacks sanitizer support. Both targets
rerun the tests on every invocation. AVR header checks require Clang with
AVR support and the AVR headers installed by the Rev 6 build. If Clang
doesn't recognize a device such as AVR128DB64, the peripheral checks
skip just that device and print a warning. Linux CI sets
`Z80CTRL_REQUIRE_AVR_HEADERS=1` to require both devices. You can set the
same variable locally.

Build Rev 6 first so PlatformIO installs the AVR headers. To use a
toolchain installed elsewhere, set `AVR_INCLUDE_DIR` to the directory
containing `avr/io.h`. To run only the GPIO and peripheral syntax checks
and require both devices, run `pio run -e host -t avr-headers`. When
you combine `check` and `sanitize`, they share one set of header checks.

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

### CP/M record I/O regression

The [CP/M file test](../../firmware/test/cpmfs_mock_test.c) exercises the two
open file slots used for [mapped-drive copies](romwbw-port.md#copy-between-local-and-mapped-drives).
In `test_warm_pair_and_seek`, the mock opens the source, creates the
destination, then alternates reads and writes for 130 records. That crosses
a 16 KiB extent boundary. The open, directory-read, metadata-lookup and sync
counts must all stay at their starting values throughout that loop. The test
also reads the first and last records by number, closes the cache, reopens
the copy and checks its length and every byte against the source.

[earlier size measurements]: plans/complete/firmware-feature-flags.md#rev-6-size
[Rev 6 board tests]: plans/guest-service-board-tests.md#compare-stock-and-reduced-builds-on-rev-6
