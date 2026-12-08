# z80ctrl firmware

The PlatformIO `rev6` target builds firmware for the classic z80ctrl Rev 6 board,
which uses an ATmega1284P running at 20 MHz. Both ATmega1284P and AVR128DB64 have
GPIO, UART, SPI, and timer backend tests. The AVR128DB64 next-generation board
definition is still disabled in PlatformIO.

## Build

With PlatformIO Core installed, run the build from the `firmware` directory.

```sh
pio run -e rev6
```

The default output is `.pio/build/rev6/firmware.hex`. `platformio.ini` selects
the board, clock, and peripherals. Rev 6 uses the Arduino upload protocol at
115200 baud. Choose the serial port for your board when uploading or opening
the monitor.

The build enables `-Wall`. Missing returns, uninitialized values, and
incompatible pointer types are errors.

## Run the host tests

Use Python 3 and Clang with AddressSanitizer, UndefinedBehaviorSanitizer, and
AVR target support. Build `rev6` first to install the AVR headers, or set
`AVR_INCLUDE_DIR` to the include directory containing `avr/io.h`.

```sh
python3 test/run_host_tests.py
```

The runner exercises the firmware against mocked devices and guest memory. It
also syntax-checks the GPIO, UART, SPI, timer, and chip-select interfaces against
both MCU header sets. The verification report records individual commands,
build sizes, and review coverage. The backend notes cover pin routes and clock
configuration. [Test report](test/README) · [AVR backend notes](lib/avr/README.md)

## CP/M and hardware verification

Use the checked-in `guest/bdos.bin` from this repository on the SD card for
direct `.COM` launches. The monitor checks the current directory and then the
SD card root. The FAT-backed BDOS maps the current directory to `A:`, user 0.
Use disk-image boot for software that needs raw CP/M sectors. Rebuild the guest
stub with the guest Makefile after changing `guest/bdos.asm`, and place
`bdos.bin` on the SD card.
[Guest test guide](../guest/TESTS.md) · [Native z80ctrl programming tutorial](../guest/README.md#write-native-z80ctrl-programs)

Before publishing a build, use a Rev 6 board to check the console, memory banking,
SD file I/O, CP/M program and disk-image startup, and serial file transfers. Exercise
RTC and video functions on hardware with those peripherals fitted. Board bring-up
also needs UART pin-route, timer waveform, and Z80 bus timing checks. The test
report records the checks performed for this review. [Test report](test/README)

The RomWBW and CP/NET implementation record includes the port map, firmware
interfaces, and Rev 6 results. The separate documentation plan tracks the
reference and setup-guide work. [Implementation record](ROMWBW_CPNET.md) · [Documentation plan](../DOCS_PLAN.md)
