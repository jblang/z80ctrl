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
the ATmega1284P at 20 MHz, autodetected banking (`FEAT_BANKING=1`) and
video (`FEAT_TMS9918=1`), and the optional peripherals.
The build writes `firmware/.pio/build/rev6/firmware.hex` and prints the flash
and static RAM footprint.

See the [firmware installation guide](../guides/firmware-installation.md#select-firmware-features)
for build options. The [earlier size measurements] cover the switches at
`f37047b`. When changing a switch, [test the affected configuration].

### Measure flash and static SRAM by module

Run the [size report] with a PlatformIO AVR environment. Add
`--symbols` to see which linked symbols account for each row.

```sh
python3 firmware/scripts/module_sizes.py rev6
```

The tool builds the selected image and a temporary copy with
`-ffat-lto-objects`. It uses the extra object files to match names to
source files only if the two HEX files are identical. All byte counts
come from the original ELF. The totals must match `avr-size`.

The report ranks z80ctrl modules by flash use. It lists FatFs separately
and includes it in the totals. Inlined code counts
with its caller. Names that match several files share a separate row.
Unmatched symbols, padding and other gaps count as unattributed.
Initialized data occupies both flash and SRAM. Static SRAM excludes
the stack and heap.

### Compare AVR compiler and linker options

Run the [flag comparison](../../firmware/scripts/avr_flags.py) from the
repository root with PlatformIO on PATH. Choose a new output directory
for each run.

```sh
python3 -B firmware/scripts/avr_flags.py --list
python3 -B firmware/scripts/avr_flags.py --output /tmp/avr-screen
```

Add `--extended` to either command to include alternative LTO partitions,
inlining limits, AVR branch costs, linker section order and individual
optimization passes. Use the default list for the shorter comparison.

The script captures the Rev 6 build commands and replays them with the
packaged toolchain. It checks the stock HEX against PlatformIO before
comparing release builds. Each directory contains the ELF, HEX and
commands for one configuration. Use `results.csv` for signed deltas and
SHA-256 hashes. Skip duplicate images in board tests.

Use `--candidate NAME` once per candidate to limit the comparison.
The script always includes `stock`, which preserves PlatformIO's
per-file optimization levels. Use `Os` to compile every module at
`-Os`. Other named trials start from that uniform setting so that
local optimizations cannot carry over. The `O2-hot` and `O3-hot` builds change
only the compilation of `bus/io.c`, `bus/memory.c`, `bus/z80.c`,
`emulation/dma.c` and `util/disasm.c`. The link still uses `-Os`.

For [board timings](hardware-validation.md#time-bus-operations), build
separate images with `--benchmark`. The size deltas in that run use
the instrumented stock image as their baseline.

```sh
python3 -B firmware/scripts/avr_flags.py --benchmark --output /tmp/avr-timing \
    --candidate strict-x+O2-bus-io \
    --candidate strict-x+no-loop-invariants+O2-bus-io
```

Both builds keep the default LTO partitioning. The size options apply
to compilation and linking. Only `lib/bus/io.c` uses `-O2`. Append
`+O2-bus-z80` to either name to include the debugger loop in
`lib/bus/z80.c`. The rest of the build keeps `-Os`.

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
| Startup and command dispatch | [Startup](../../firmware/src/z80ctrl.c), [CLI](../../firmware/src/cli.c), [program and script search path](../../firmware/lib/util/searchpath.c), [command table](../../firmware/src/cli_commands.h) | [Dispatch and guest launch](../../firmware/test/cli_mock_test.c) |
| Bus handoff, port mapping, and guest exit | [Bus control](../../firmware/lib/bus/bus.c), [run loop](../../firmware/lib/bus/z80.c), [I/O dispatcher](../../firmware/lib/bus/io.h) | [Reset timing](../../firmware/test/bus_reset_mock_test.c), [I/O map and run loop](../../firmware/test/io_mock_test.c) |
| DMA mailbox handling and byte I/O | [Mailbox selection and dispatch](../../firmware/lib/emulation/dma.c), [program arguments](../../firmware/lib/emulation/dma.h), [native FAT mailbox](../../firmware/lib/emulation/fat/fat.h), [shared BDOS mailbox](../../firmware/lib/emulation/bdos/bdos.h), [z80ctrl ports](../../firmware/lib/emulation/control.c) | [DMA](../../firmware/test/dma_mock_test.c), [z80ctrl ports](../../firmware/test/control_mock_test.c) |
| ACIA serial ports and paper tape | [Registers and attachments](../../firmware/lib/emulation/simh/acia.c), [reader and punch](../../firmware/lib/emulation/simh/tape.c) | [ACIA](../../firmware/test/acia_mock_test.c) |
| IOX GPIO | [GPIO](../../firmware/lib/emulation/iox.c), [MCP23S17 driver](../../firmware/lib/iox/mcp23s17.c) | [Expander and SPI bus](../../firmware/test/iox_mock.c) |
| MSX keyboard | [Matrix and row scans](../../firmware/lib/emulation/msxkey.c) | [UART input and modifiers](../../firmware/test/msxkey_mock_test.c) |
| Memory transfers and file loading | [Memory](../../firmware/lib/bus/memory.c), [streams](../../firmware/lib/bus/memstream.c), [monitor file commands](../../firmware/src/file.c) | [Memory and file transfers](../../firmware/test/memory_transfer_mock_test.c) |
| SIMH commands, time and interrupts | [Pseudo-device](../../firmware/lib/emulation/simh/simh.c), [file searches and tape paths](../../firmware/lib/emulation/simh/files.c), [timers and CPU speed](../../firmware/lib/emulation/simh/timing.c), [session clocks](../../firmware/lib/emulation/simh/clock.c), [interrupts](../../firmware/lib/emulation/simh/irq.c) | [Commands](../../firmware/test/simh_mock_test.c), [clocks](../../firmware/test/simh_clock_mock_test.c), [interrupts](../../firmware/test/simh_irq_mock_test.c) |
| Mounted images and controllers | [Mounts and image formats](../../firmware/lib/emulation/simh/image.c), [sector and block I/O](../../firmware/lib/emulation/simh/sector.c), [floppy](../../firmware/lib/emulation/simh/floppy.c), [HDSK](../../firmware/lib/emulation/simh/hdsk.c), [AltairZ80 bootstrap](../../guest/assets/SIMHBOOT.BIN) | [Image slots and transfers](../../firmware/test/simh_image_mock_test.c), [Floppy](../../firmware/test/floppy_mock_test.c), [HDSK](../../firmware/test/simh_hdsk_mock_test.c) |
| Native FAT handles | [Dispatch and access checks](../../firmware/lib/emulation/fat/fat.c), [files](../../firmware/lib/emulation/fat/file.c), [directories](../../firmware/lib/emulation/fat/directory.c), [paths](../../firmware/lib/emulation/fat/path.c) | [FAT](../../firmware/test/fat_mock_test.c) |
| BDOS and CP/NET | [Function numbers](../../firmware/lib/emulation/bdos/calls.h), [dispatch](../../firmware/lib/emulation/bdos/bdos.c), [standalone launch](../../firmware/lib/emulation/bdos/launch.c), [drive selection and reset](../../firmware/lib/emulation/bdos/drive.c), [errors](../../firmware/lib/emulation/bdos/error.c), [drive shares](../../firmware/lib/emulation/bdos/share.c) | [BDOS](../../firmware/test/bdos_mock_test.c), [CP/NET](../../firmware/test/cpnet_mock_test.c), [launch](../../firmware/test/cli_mock_test.c) |
| BDOS file operations | [FCB handling](../../firmware/lib/emulation/bdos/fcb.c), [cache](../../firmware/lib/emulation/bdos/cache.c), [record I/O](../../firmware/lib/emulation/bdos/record.c), [open, close and size](../../firmware/lib/emulation/bdos/metadata.c), [paths](../../firmware/lib/emulation/bdos/path.c), [directory search](../../firmware/lib/emulation/bdos/search.c), [delete, rename and attributes](../../firmware/lib/emulation/bdos/mutate.c) | [File operations](../../firmware/test/bdos_files_mock_test.c), [CP/NET FAT image](../../firmware/test/cpnet_fat_image_test.c) |
| Serial, SPI, timer, and GPIO drivers | [AVR interfaces and pin routing](../../firmware/lib/avr/README.md), [chip selects](../../firmware/lib/peripherals/chipsel.c) | [UART](../../firmware/test/avr_uart_mock_test.c), [SPI](../../firmware/test/avr_spi_mock_test.c), [timer](../../firmware/test/avr_timer_mock_test.c), [header checks](../../firmware/test/avr) |
| Transfer formats and parsing | [Intel HEX](../../firmware/lib/util/ihex.c), [X/Ymodem](../../firmware/lib/util/xmodem.c), [ZMODEM](../../firmware/lib/util/zmodem.c), [disassembler](../../firmware/lib/util/disasm.c), [strings](../../firmware/lib/util/strutil.c) | [HEX](../../firmware/test/ihex_mock_test.c), [X/Ymodem](../../firmware/test/xmodem_mock_test.c), [ZMODEM](../../firmware/test/zmodem_mock_test.c), [disassembly](../../firmware/test/disasm_mock_test.c), [strings](../../firmware/test/strutil_mock_test.c) |
| RTC and video | [RTC drivers](../../firmware/lib/peripherals), [TMS9918A](../../firmware/lib/peripherals/tms9918.c) | [DS1302](../../firmware/test/rtc_ds1302_mock_test.c), [DS1306](../../firmware/test/rtc_ds1306_mock_test.c), [multicolor names](../../firmware/test/tms_multicolor_mock_test.c) |
| Calendar conversions for BDOS, CP/NET and SIMH | [RTC and guest date formats](../../firmware/lib/emulation/calendar.c), [SIMH session offsets](../../firmware/lib/emulation/simh/clock.c) | [Calendar](../../firmware/test/calendar_mock_test.c), [session clocks](../../firmware/test/simh_clock_mock_test.c) |

### CP/M record I/O regression

The [CP/M file test](../../firmware/test/bdos_files_mock_test.c) exercises the two
open file slots used for [mapped-drive copies](romwbw-port.md#copy-between-local-and-mapped-drives).
In `test_warm_pair_and_seek`, the mock opens the source, creates the
destination, then alternates reads and writes for 130 records. That crosses
a 16 KiB extent boundary. The open, directory-read, metadata-lookup and sync
counts must all stay at their starting values throughout that loop. The test
also reads the first and last records by number, closes the cache, reopens
the copy and checks its length and every byte against the source.

[earlier size measurements]: plans/complete/firmware/firmware-feature-flags.md#rev-6-size
[size report]: ../../firmware/scripts/module_sizes.py
[test the affected configuration]: hardware-validation.md#reduced-feature-builds
