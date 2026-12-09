# z80ctrl NG

This is a new design for z80ctrl using Microchip's AVR128DB64
microcontroller. The PCB is awaiting hardware verification. The host
suite tests the AVR128DB64 GPIO, UART, SPI, and timer implementations,
and the PlatformIO target for the breadboard is disabled.

- [Microchip AVR128DB64](https://www.microchip.com/en-us/product/avr128db64)
- [KiCad project and board files](../../hardware/nextgen/)
- [Next-generation schematic](../../hardware/nextgen/z80ctrlng.pdf)
- [Wait logic lookup tables](../reference/nextgen-wait-logic.md)
- [Build and test guide](../development/build-and-test.md)

This next-gen AVR has several advantages over the ATmega1284P used in the original design:

- It's a 64-pin part with more than enough I/O to interface with the RC2014 bus without an I/O expander. This will allow much faster data transfers since all signals are accessed in parallel rather than serially.
- It has built-in configurable logic used to assert the wait signal on I/O requests without external glue logic.
- It has multi-voltage I/O where one port can run at 3.3V to interface the SD card and other peripherals directly without level shifters.
- It has UPDI single-wire programming and debug interface, so it's possible to actually use the debugger in MPLAB X with a PicKit, without sacrificing too many pins to JTAG. UPDI also allows the part to be programmed directly from the USB to serial converter without a bootloader.
- The TQFP package leaves enough space to incorporate 512KB of RAM with optional bank switching and an RTC on the same board.
- The one disadvantage is that it's a fine-pitched surface mount part, but now that PCB manufacturers offer board assembly service, it is possible to order a board with the surface mount components pre-populated.

![Front Render](../../hardware/nextgen/z80ctrlng-front.png)

## RAM

This board combines features of the original z80ctrl board plus the RAM and RTC from the companion CPU/RAM/RTC board. The CPU remains on a separate board so that z80ctrl can be used with different CPUs.

The RAM uses the same bank switching scheme as the original board, with two 32K windows into 512K of RAM:
- The active banks for the upper and lower windows are stored in the upper and lower nybbles of a 74HCT574 8-bit register.
- A 74HCT257 multiplexer selects between the two windows based on state of A15.
- Bank switching on this board can be disabled via the slide switch, in which case A15 is connected directly to the SRAM and the output of the 74HCT257 is disabled.
- A16-A18 are connected directly to the bus, so with bank switching disabled, a CPU with more address lines can be used.
- The AVR is connected to A16-A18 directly as well so it can work with all 512KB of RAM in either mode.
- Instead of using a 74HCT138 decoder to bank register, it is controlled directly by the AVR. The AVR will listen on a configurable I/O port for bank changes from the CPU and update the flip-flop as needed.

The RAM and bank logic chips are still DIPs to keep the retro vibe, and for practical reasons as well:
- It should still be possible to use z80ctrl for SBCs like the SC126, which already has RAM and ROM, by leaving the RAM on the z80ctrl unpopulated.
- Choosing not to populate the RAM and logic chips allows using the z80ctrl as a stand-alone AVR dev board.
  - Without these chips populated, all the pins used for A0-A18 and D0-D7, and the Z80 control singals can used as GPIO.
  - The passive RCBus backplane can be used to connect non-retro components over the bus.

## MicroSD Card

The board incorporates a MicroSD card holder that the AVR controls over SPI on its 3.3V port.

## RTC

The PCF8563T real-time clock provides timestamps for files stored on
the SD card. A CR1216 coin cell keeps the clock running when the board
is off. Other peripherals can share its I2C bus if they use different
addresses.

- [NXP PCF8563T](https://www.nxp.com/part/PCF8563T)

## USB Adapter

The on-board CH340C USB-to-serial adapter connects z80ctrl to a host
computer over a Micro USB cable.

Using the PROG EN slide switch, it's also possible to enable programming of the chip via UPDI without a bootloader installed using the same USB connection used for serial communication.

- [CH340C datasheet](https://cdn.sparkfun.com/assets/9/3/0/2/e/ch3402CDS.pdf)

## UEXT Bus

The UEXT header brings out the 3.3 V SPI, I2C, and UART signals for
peripherals. An Olimex ESP8266 module running ESP-AT firmware can give
z80ctrl network access over the UART. The AVR can also provide a
parallel interface to peripherals through I/O requests on the RCBus.

- [Olimex UEXT modules](https://www.olimex.com/Products/Modules/UEXT/)
- [Olimex ESP8266 module](https://www.olimex.com/Products/IoT/ESP8266/MOD-WIFI-ESP8266/open-source-hardware)
- [ESP-AT firmware](https://github.com/espressif/esp-at)

## Optional RCBus Connections

- The second 5V UART can be connected or disconnected from RX1 or RX2 and TX1 or TX2 signals on the RCbus using jumpers on the serial header.
- 3.3V SPI, I2C, and UART signals can be optionally exported onto the D8-D15 pins by creating a solder bridge on the corresponding surface mount jumpers.
