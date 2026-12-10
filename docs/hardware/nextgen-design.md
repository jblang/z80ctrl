# z80ctrl NG

This design uses Microchip's [AVR128DB64](https://www.microchip.com/en-us/product/avr128db64).
The PCB still awaits hardware verification. The [host tests](../guides/developer.md#run-the-host-tests)
cover the AVR128DB64 GPIO, UART, SPI, and timer drivers. The breadboard
PlatformIO target is disabled.

- [KiCad project and board files](../../hardware/nextgen/)
- [Next-generation schematic](../../hardware/nextgen/z80ctrlng.pdf)
- [Wait logic lookup tables](../reference/nextgen-wait-logic.md)

The AVR128DB64 changes how the board connects to the bus and peripherals.

- The 64-pin AVR connects directly to the RC2014 bus. Parallel access
  removes the SPI expander transactions required on the classic board.
- Configurable logic inside the AVR asserts WAIT on I/O requests.
- One I/O port runs at 3.3 V and connects directly to the SD card and
  other 3.3 V peripherals.
- The single-wire UPDI interface supports debugging in MPLAB X with a
  PICkit. It also lets the USB-to-serial adapter program a blank AVR.
- The fine-pitch TQFP package leaves room for 512 KiB of banked RAM and
  an RTC. A board assembly service can fit the surface-mount parts.

![Front Render](../../hardware/nextgen/z80ctrlng-front.png)

## RAM

This board combines the controller with the RAM and RTC from the
companion board. The CPU stays on its own board so you can choose
which processor to use.

| Bank switch | Address mapping |
| --- | --- |
| Enabled | Two 32 KiB windows into 512 KiB of RAM. The upper and lower halves of the 74HCT574 register hold the bank numbers for the upper and lower windows. A15 selects the window through the 74HCT257 multiplexer. |
| Disabled | The slide switch disables the multiplexer output and connects A15 directly to SRAM. A CPU with extra address lines can drive A16–A18 from the bus. |

The AVR connects directly to A16–A18, so it can reach all 512 KiB in
either mode. Firmware decodes writes to the bank register at a
configurable I/O port and updates the 74HCT574 when the CPU changes banks.

The RAM and bank logic use DIP packages. If your computer already has
RAM and ROM, as the SC126 does, you should be able to leave the RAM
socket empty. Leaving out both the RAM and the bank logic frees A0–A18,
D0–D7, and the Z80 control pins for GPIO. You can then use the board for
AVR development and connect peripherals through a passive RCBus backplane.

## MicroSD Card

The board incorporates a MicroSD card holder that the AVR controls over SPI on its 3.3 V port.

## RTC

The PCF8563T real-time clock provides timestamps for files stored on
the SD card. A CR1216 coin cell keeps the clock running when the board
is off. Other peripherals can share its I2C bus if they use different
addresses.

- [NXP PCF8563T](https://www.nxp.com/part/PCF8563T)

## USB Adapter

The on-board CH340C USB-to-serial adapter connects z80ctrl to a host
computer over a Micro USB cable.

Set the PROG EN slide switch to program the AVR over UPDI using the
same USB connection. The AVR can be blank.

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

- Jumpers on the serial header connect the second 5 V UART to RX1 or RX2
  and TX1 or TX2 on the RCBus.
- To bring 3.3 V SPI, I2C, or UART signals to D8–D15, bridge the corresponding
  surface-mount jumpers.
