# Firmware builds and unit tests

This page is for anyone changing the AVR firmware. It covers building the
firmware images and running the unit tests on your computer. To choose features
and upload the result, see [Build custom firmware]. To find the test for a
source file, see [handlers and matching tests].

<a id="build-rev-6"></a>

## Build the firmware

Install [PlatformIO Core] and build the firmware.

```sh
pio run -e rev6 -e rev4
```

You can build from the [repository root] or the [`firmware/` directory]. Both
projects load the same [AVR settings] and [host settings]. Both environments
select the ATmega1284P at 20 MHz, autodetected banking (`FEAT_BANKING=1`) and
video (`FEAT_TMS9918=1`), and the optional peripherals. The build writes
`firmware/.pio/build/<env>/firmware.hex` and prints the flash and static RAM
footprint.

See [Select firmware features] for build options. The [earlier size
measurements] cover the switches at `f37047b`. When changing a switch, [test
the affected configuration].

## Run the host tests

PlatformIO builds the C tests with the native compiler on Linux or macOS.
On Windows use `host-win` to get PlatformIO's MinGW toolchain. Most host mocks
target Rev 6, with `z80-rev34` covering the Rev 3/4 `z80_run()` polling loop.
The host tests and firmware builds work without RomWBW or the host tool
downloads.

```sh
pio run -e host -t check
```

Use `-t sanitize` for a separate ASan and UBSan build on supported hosts.
This target fails if the compiler lacks sanitizer support. Both targets
rerun the tests on every invocation. AVR header checks require Clang with
AVR support and the AVR headers installed by an AVR firmware build. If Clang
doesn't recognize a device such as AVR128DB64, the peripheral checks
skip just that device and print a warning. Linux CI sets
`Z80CTRL_REQUIRE_AVR_HEADERS=1` to require both devices. You can set the
same variable locally.

Build either AVR environment first so PlatformIO installs the AVR headers. To use a
toolchain installed elsewhere, set `AVR_INCLUDE_DIR` to the directory
containing `avr/io.h`. To run only the GPIO and peripheral syntax checks
and require both devices, run `pio run -e host -t avr-headers`. When
you combine `check` and `sanitize`, they share one set of header checks.

### CP/M record I/O regression

The [CP/M file test] exercises the two open file slots used for [mapped-drive
copies]. In `test_warm_pair_and_seek`, the mock opens the source, creates the
destination, then alternates reads and writes for 130 records. That crosses a
16 KiB extent boundary. The open, directory-read, metadata-lookup and sync
counts must all stay at their starting values throughout that loop. The test
also reads the first and last records by number, closes the cache, reopens the
copy and checks its length and every byte against the source.

[Build custom firmware]: ../guides/custom-firmware.md
[Select firmware features]:
  ../guides/custom-firmware.md#select-firmware-features
[handlers and matching tests]:
  firmware-architecture.md#handlers-and-matching-tests
[earlier size measurements]:
  plans/complete/firmware/firmware-feature-flags.md#rev-6-size
[test the affected configuration]:
  hardware-validation.md#reduced-feature-builds
[PlatformIO Core]: https://docs.platformio.org/en/latest/core/installation/index.html
[repository root]: ../../platformio.ini
[`firmware/` directory]: ../../firmware/platformio.ini
[AVR settings]: ../../firmware/avr.ini
[host settings]: ../../firmware/host.ini
[CP/M file test]: ../../firmware/test/bdos_files_mock_test.c
[mapped-drive copies]: romwbw-port.md#copy-between-local-and-mapped-drives
