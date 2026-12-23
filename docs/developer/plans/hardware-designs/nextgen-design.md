# Next-generation board

**Open · 2026-12-23.** The board is designed but hasn't been tried on hardware.
Work resumes when an AVR128DB64 board is available.

**Next.** Check the PCB and the [WAIT logic](#wait-logic) on that board. The
breadboard build is commented out in [avr.ini].

## Original plan

On the classic board the AVR reaches some Z80 signals through an SPI expander.
The [AVR128DB64] has 64 pins, enough to connect to the whole bus and read or
write it in parallel. Its built-in logic can also assert /WAIT when the Z80
makes an I/O request, and one of its ports runs at 3.3 V for the SD card and
other peripherals.

The small surface-mount package leaves room for 512 KiB of banked RAM and an
RTC on the same board. An assembly service can fit the surface-mount parts.

See the [KiCad project], the [schematic] and the render below. The [host tests]
cover the AVR128DB64 GPIO, UART, SPI and timer drivers.

![Render of the front of the next-generation board][front render]

## Steps

The original design listed no steps. These were suggested on 2026-12-23.

1. Program a blank AVR through the USB adapter and check the clock, serial
   console and 3.3 V port.
2. Check each row of the WAIT tables with a logic analyzer, including release
   on /BUSREQ.
3. Test RAM in both bank modes, then the RTC and SD card.
4. Restore the build target, run the host tests and record the results here.

## WAIT logic

The AVR's configurable custom logic uses three lookup tables to decide when to
hold the Z80. LUT 0 decodes the I/O address range. LUT 5 uses /M1 and /WR to
identify the cycle. LUT 4 drives /WAIT low for a selected cycle and releases it
when the AVR asserts /BUSREQ. In the tables, 0 is low, the active level for the
control signals.

### LUT 0

| A7 | A6 | IORQ | IOWAIT        |
|----|----|------|---------------|
| 0  | 0  | 0    | 0 = 0x00-0x3F |
| 0  | 0  | 1    | 1             |
| 0  | 1  | 0    | 0 = 0x40-0x7F |
| 0  | 1  | 1    | 1             |
| 1  | 0  | 0    | 0 = 0x80-0xBF |
| 1  | 0  | 1    | 1             |
| 1  | 1  | 0    | 0 = 0xC0-0xFF |
| 1  | 1  | 1    | 1             |

### LUT 5

| M1 | WR | IOWAIT | CYCLE       |
|----|----|--------|-------------|
| 0  | 0  | 0      | 1           |
| 0  | 0  | 1      | 1           |
| 0  | 1  | 0      | 0 = INTACK  |
| 0  | 1  | 1      | 0 = OPFETCH |
| 1  | 0  | 0      | 0 = IOWR    |
| 1  | 0  | 1      | 0 = MEMWR   |
| 1  | 1  | 0      | 0 = IORD    |
| 1  | 1  | 1      | 0 = MEMRD   |

### LUT 4

| MREQ | BUSRQ | CYCLE | WAIT       |
|------|-------|-------|------------|
| 0    | 0     | 0     | 1          |
| 0    | 0     | 1     | 1          |
| 0    | 1     | 0     | 0 = MWAIT  |
| 0    | 1     | 1     | 1          |
| 1    | 0     | 0     | 1          |
| 1    | 0     | 1     | 1          |
| 1    | 1     | 0     | 0 = IOWAIT |
| 1    | 1     | 1     | 1          |

## RAM

The board combines the controller with the RAM and RTC from the companion
board. The CPU stays on its own board so you can choose the processor.

| Bank switch | Address mapping |
| --- | --- |
| Enabled | Two 32 KiB windows into 512 KiB. A 74HCT574 holds both bank numbers, and A15 selects one through a 74HCT257. |
| Disabled | A15 goes straight to the RAM. A CPU with more address lines can drive A16–A18 from the bus. |

The AVR drives A16–A18 itself, so it can reach all 512 KiB in either mode. The
firmware decodes writes to the bank register at a configurable port and updates
the 74HCT574.

The RAM and bank logic use DIP packages. With a computer that already has
memory, such as the SC126, it should be possible to leave the RAM out. Leaving
out both the RAM and the bank logic frees the bus pins for GPIO, so the board
can be used for AVR development with a passive backplane.

## Peripherals

- **Storage.** A MicroSD holder is on the 3.3 V SPI port.
- **Clock.** A [PCF8563T] keeps time for file dates, with a CR1216 cell for
  backup. Other I2C devices can share its bus.
- **USB.** A [CH340C] provides the serial connection over Micro USB. With the
  PROG EN switch set, it programs the AVR over UPDI, even a blank one. A PICkit
  can connect there to debug in MPLAB X.
- **UEXT.** This header carries 3.3 V SPI, I2C and UART for [Olimex modules].
  An [ESP8266 module] running [ESP-AT] could provide a network connection.
- **RCBus.** Jumpers connect the second 5 V UART to RX1 or RX2 and TX1 or TX2.
  Solder jumpers bring 3.3 V SPI, I2C or UART signals to D8–D15.

[avr.ini]: ../../../../firmware/avr.ini
[AVR128DB64]: https://www.microchip.com/en-us/product/avr128db64
[CH340C]: https://cdn.sparkfun.com/assets/9/3/0/2/e/ch3402CDS.pdf
[ESP-AT]: https://github.com/espressif/esp-at
[ESP8266 module]: https://www.olimex.com/Products/IoT/ESP8266/MOD-WIFI-ESP8266/open-source-hardware
[front render]: ../../../../hardware/nextgen/z80ctrlng-front.png
[host tests]: ../../firmware-build.md#run-the-host-tests
[KiCad project]: ../../../../hardware/nextgen/
[Olimex modules]: https://www.olimex.com/Products/Modules/UEXT/
[PCF8563T]: https://www.nxp.com/part/PCF8563T
[schematic]: ../../../../hardware/nextgen/z80ctrlng.pdf
