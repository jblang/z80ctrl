# AVR hardware interface

The firmware selects its ATmega1284P or AVR128DB64 drivers at compile time.
The AVR and peripherals group in the generated reference covers the driver
interfaces. The same documentation is available in the headers.

- [GPIO pins, latches, and pull-ups](avr_gpio.h)
- [UART pin routing, queues, and baud changes](avr_uart.h)
- [SPI pins, clock rates, and modes](avr_spi.h)
- [Timer callbacks and PWM routing](avr_timer.h)
- [Generate the firmware reference](../../../docs/developer/build-docs.md#generate-the-firmware-reference)

The host tests check the interface against installed AVR headers.
The SPI, UART, and timer mock tests exercise register behavior. For releases,
build and inspect the firmware with the intended board's AVR toolchain, then
verify the UART pin route and timer waveform on hardware.

- [AVR header tests](../../../firmware/test/avr)
- [Firmware builds and testing](../../../docs/developer/firmware-build.md#build-the-firmware)
