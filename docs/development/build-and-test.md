# Build and test the firmware

Use this guide to build the Rev 6 firmware and check a change on the host or
on a board. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html).
For the host suite, install Python 3 and Clang with ASan, UBSan, and AVR target
support. The runner can fall back to GCC for the C mocks.

## Build Rev 6

Run these commands from the repository root.

```sh
pio run -e rev6
python3 firmware/test/run_host_tests.py
```

The build produces `firmware/.pio/build/rev6/firmware.hex` and prints the
flash and static RAM footprint. The host runner prints `Host regression suite
passed.` on success. Read the lines above that summary for any skips. Build
first so PlatformIO installs the AVR headers for Clang's syntax checks. For a
toolchain installed elsewhere, set `AVR_INCLUDE_DIR` to its include directory
containing `avr/io.h`.

The root [PlatformIO shim](../../platformio.ini) uses the source, libraries,
and workspace under `firmware/`. From `firmware/` itself, run
`pio run -e rev6` and `python3 test/run_host_tests.py`. The
[firmware configuration](../../firmware/platformio.ini) selects the ATmega1284P
at 20 MHz, `BANK_PORT=0x78`, and the optional peripheral definitions. See the
[test report](firmware-test-report.md) for coverage and recorded results.

## Upload and open the monitor

Use a board with the [UART0 bootloader](../hardware/classic-assembly.md#install-a-bootloader).
Close other programs using the serial port. Run from the repository root and
replace `PORT` with your USB-to-TTL adapter's device, such as
`/dev/ttyUSB0`, `/dev/cu.usbserial-XXXX`, or `COM3`.

```sh
pio device list
pio run -e rev6 -t upload --upload-port PORT
pio device monitor -e rev6 --port PORT --baud 115200
```

The upload uses the Arduino serial protocol at 115200 baud. If the terminal
missed startup, reset the board and wait for `z80ctrl:/>`. Continue with
the [first program guide](../guides/monitor.md#run-your-first-program).

## Build the guest programs

Install GNU Make, z80asm, and SjASMPlus. From the root, run:

```sh
make -C guest ASSEMBLER=z80asm
make -C guest ASSEMBLER=sjasmplus
for assembler in z80asm sjasmplus; do
    for built in guest/build/"$assembler"/*; do
        cmp "$built" "guest/${built##*/}" || exit 1
    done
done
```

The Makefile builds into a separate ignored directory for each assembler.
The release copies of the five test `.prg` files, six example `.prg` files,
`cpmhello.com`, and `bdos.bin` are tracked under `guest/`. Update the tracked
binaries affected by a guest change after comparing the two assemblers.
Use the [assembler setup and examples](../guides/native-programming.md#build-native-z80ctrl-programs)
for host-specific setup.

## Validate on hardware

Use a disposable FAT32 card or a backup copy of your card. Keep a pristine
copy of every disk image used in a write test. Use `unmount` before removing an
image used by the firmware. Follow the
[Rev 6 board checklist](firmware-test-report.md#rev-6-hardware-checklist)
and the [guest suites](../../guest/TESTS.md) for equipment, fixtures, and expected
results. UART1 loopback needs a physical loopback on the UART1 connector.
RTC retention needs a fitted RTC and battery. Timing checks need a scope or
logic analyzer and the matching schematic.

Record the firmware commit, date, board revision, peripheral configuration,
tool versions, and observed results. For RomWBW, include the fork commit and
the image and slice actually booted. See the existing
[RomWBW and CP/NET verification record](../../firmware/ROMWBW_CPNET.md#verification-record).

## Check documentation changes

Run `python3 docs/development/check_links.py` from the repository root.
The script checks relative Markdown links and images and Markdown heading
fragments. Open changed pages on GitHub to verify rendered anchors and
external links. Follow the modified procedure from its stated prerequisites
and record the result beside the relevant verification notes.

The Doxygen configuration and API comment audit are tracked in the
[documentation plan](../plans/documentation-overhaul.md#3-generate-a-complete-firmware-code-reference-with-doxygen).
