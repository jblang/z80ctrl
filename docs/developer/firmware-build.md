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
for build options and the [feature flag plan](plans/firmware-feature-flags.md)
for size measurements and board checks.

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

## Build the guest programs

Use the [guest build guide](../../guest/README.md#build-the-guest-software)
to assemble the 13 Z80 programs and compare the binaries with SjASMPlus.
For the ROM and combo disk, follow the [RomWBW build instructions](../guides/romwbw.md#build-the-rom-and-disk-image).

## CP/M record I/O regression

The [CP/M file test](../../firmware/test/cpmfs_mock_test.c) exercises the two
open file slots used for [mapped-drive copies](romwbw-port.md#copy-between-local-and-mapped-drives).
In `test_warm_pair_and_seek`, the mock opens the source, creates the
destination, then alternates reads and writes for 130 records. That crosses
a 16 KiB extent boundary. The open, directory-read, metadata-lookup and sync
counts must all stay at their starting values throughout that loop. The test
also reads the first and last records by number, closes the cache, reopens
the copy and checks its length and every byte against the source.
