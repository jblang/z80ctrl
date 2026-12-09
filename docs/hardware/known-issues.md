# Known issues for classic revisions

For a new z80ctrl build, use Rev 6. Rev 3 and 4 are also still supported
by the firmware. Avoid Rev 1, Rev 2, and Rev 5, which contain design
errors and are unsupported.

Avoid Rev 1 of the CPU/RAM/RTC companion board and Rev 1 of the SPI I/O
expander. Both have design errors.

If you already have a board, the revision printed on the PCB tells you
which notes apply. The Rev 6 installation guide covers problems with
the serial console and SD card during setup.

- [Rev 6 installation troubleshooting](../guides/firmware-installation.md#installation-troubleshooting)

## REV1 Board

- The CTS and VCC pins are swapped on both serial connectors, which puts
  the adapter's power on the wrong pin if JP1 or JP2 is fitted. With the
  board powered from the backplane and both jumpers open, a standard
  serial adapter cable will work. If you want to power the board through
  a serial connector, swap the CTS and VCC wires in the adapter cable.

  - [JP1 and JP2 settings](../reference/classic-jumpers.md#jp1-and-jp2-on-rev-1-to-rev-4)
- The DTR trace near the edge of the board runs too close to the Serial 1 pads. On some boards, the solder mask near the ground pin does not cover the DTR trace, so a solder bridge can short them together. This can prevent the AVR from automatically resetting when programmed by avrdude and can damage the serial to USB adapter.  This issue occurred on two of the three OSH Park-manufactured boards that I received. Other boards built by Seeed Studio using the same design files did not exhibit this problem.  The problem can be fixed by cutting the Serial 1 DTR trace on either side of the GND pad and soldering a bodge wire from the DTR pad of the Serial 1 connector to the DTR pad of C7.

## REV1/REV2 Board

- The positions of SPIA0 and SPIA1 on the 74HCT139N are swapped. The firmware at the time worked around this by swapping `SD_SEL` and `AUX1_SEL` in `spi.h` when `BOARD_REV` was set to 1 or 2 in the Makefile. These two boards require historical firmware.
- It is possible for the serial connection to provide enough leakage current to keep the SD card powered and therefore it may not be reset properly on power up.  If the main RC2014 power switch is turned off while the serial adapter remains connected, the SD card may not work when the RC2014 is turned back on.  To fix this, either momentarily disconnect the serial adapter to remove all power to the board, or eject and reinsert the SD card to remove power and reset it.
- Newer features requiring outbound IORQ control are not supported on an unmodified REV1 or REV2 board.

## REV3/REV4 Board

If CP/M gets stuck during boot, the J4 setting is worth checking first.
A narrower range can let the Z80 move on to its next bus cycle before
the AVR has read the address of the I/O request. With J4 set to All,
the Z80 waits for z80ctrl on every I/O cycle.

- [J4 jumper settings](../reference/classic-jumpers.md#j4-io-wait-address)

## REV5 Board

### SD card power and the serial adapter

On Rev 5, the four transmit and receive pins at J5 connect directly to
the AVR's serial signals. A powered USB-to-serial adapter can feed
current through the AVR's input protection diodes even with the J6
power jumper open. This can leave the SD card partly powered when the
backplane is off, so the card may fail to initialize the next time the
board starts. To give a Rev 5 board a complete power cycle, disconnect
the serial adapter while the backplane is off.

Rev 6 adds four 1 kΩ series resistors, R3 through R6, between J5 and
the serial signals. The resistors limit the current from the adapter
so the SD card can reset when power is removed.

- [Rev 6 project log and the serial power fix](https://hackaday.io/project/158338-z80ctrl/log/184446-z80ctrl-rev-6-and-cpuramrtc-board)

### Serial jumpers and pushbuttons

On Rev 5, J6 pins 5–6 connect RX2 to the backplane, and pins 7–8
connect TX. Rev 6 puts TX on pins 5–6 and RX2 on pins 7–8. If you
copy the jumper positions from one board to the other, you can connect
the wrong serial signal. Use the labels beside J6 on your board.

- [J6 pin assignments for both revisions](../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6)

The Reset and Halt switches also have different footprints. Rev 5
uses the KSA0-series pattern, with holes spaced 7.62 × 5.08 mm. Rev 6
uses a 6 mm tactile switch footprint with holes spaced 6.5 × 4.5 mm.
Match replacement switches to the holes on the board you have.

- [Reset and Halt switch footprint change](https://github.com/jblang/z80ctrl/commit/a63ba71ef79e5b377e0e71f283d078b99fb8724f)

### Schematics and board layouts

The Rev 6 announcement describes the changes since Rev 3 and Rev 4.
The September 2020 Rev 5 schematic already connects `/WAIT` and the
I/O expander's interrupt output to the AVR. Its PCB already has the
J6 links for connecting the serial signals to the backplane.

- [Archived Rev 5 KiCad schematic](https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.sch)
- [Archived Rev 5 KiCad board](https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.kicad_pcb)
- [Rev 6 schematic PDF](../../hardware/classic/z80ctrl_schematic_REV6.pdf)
- [Rev 6 KiCad board](../../hardware/classic/z80ctrl.kicad_pcb)
