# Known issues for classic revisions

For a new z80ctrl build, use Rev 6. If you have a Rev 3 or Rev 4, install the
[archived firmware for those boards]. The current packages and monitor guides
are for Rev 6, so some commands they describe are missing from the archived
version. Avoid Rev 1, Rev 2, and Rev 5, which contain design errors and are
unsupported.

Avoid Rev 1 of the CPU/RAM/RTC companion board and Rev 1 of the SPI I/O
expander. Both have design errors.

Read the revision printed on your PCB to find the notes for your board. For
serial console and SD card problems on Rev 6, see [installation
troubleshooting].

## REV1 Board

**Serial power.** The CTS and VCC pins are swapped on both serial connectors.
With backplane power and [JP1 and JP2] open, a standard serial adapter cable
works. To power the board through a serial connector, swap the CTS and VCC
wires in the cable first.

**Serial 1 reset.** The DTR trace runs close to the GND pad. If the solder mask
leaves the trace exposed there, a solder bridge can prevent AVRDUDE from
resetting the AVR and can damage the USB-to-serial adapter. I found this on two
of my three OSH Park boards. My Seeed Studio boards from the same files were
fine.

To repair an affected board, cut the Serial 1 DTR trace on either side of the
GND pad. Run a wire from the Serial 1 DTR pad to the DTR pad of C7.

## REV1/REV2 Board

- **SPI chip selects.** SPIA0 and SPIA1 are swapped on the 74HCT139N. Use
  historical firmware for these boards. It swaps `SD_SEL` and `AUX1_SEL` in
  `spi.h` when `BOARD_REV` is 1 or 2 in the Makefile.
- **SD card power.** A connected serial adapter can keep the SD card partly
  powered after you switch off the backplane. If the card fails to initialize
  on the next startup, briefly disconnect the adapter with the backplane off,
  or eject and reinsert the card to reset it.
- **Outbound I/O requests.** Features that require the AVR to drive IORQ need a
  hardware modification on Rev 1 and Rev 2.

## REV3/REV4 Board

If CP/M gets stuck during boot, the J4 setting is worth checking first. A
narrower range can let the Z80 move on to its next bus cycle before the AVR has
read the address of the I/O request. With J4 set to All, the Z80 waits for
z80ctrl on every I/O cycle.

- [J4 jumper settings]

## REV5 Board

### SD card power and the serial adapter

On Rev 5, the four transmit and receive pins at J5 connect directly to the
AVR's serial signals. A powered USB-to-serial adapter can feed current through
the AVR's input protection diodes even with the J6 power jumper open. This can
leave the SD card partly powered when the backplane is off, so the card may
fail to initialize the next time the board starts. To give a Rev 5 board a
complete power cycle, disconnect the serial adapter while the backplane is off.

Rev 6 adds four 1 kΩ series resistors, R3 through R6, between J5 and the serial
signals. The resistors limit the current from the adapter so the SD card can
reset when power is removed.

- [Rev 6 project log and the serial power fix]

### Serial jumpers and pushbuttons

On Rev 5, J6 pins 5–6 connect RX2 to the backplane, and pins 7–8 connect TX.
Rev 6 puts TX on pins 5–6 and RX2 on pins 7–8. If you copy the jumper positions
from one board to the other, you can connect the wrong serial signal. Use the
labels beside J6 on your board.

- [J6 pin assignments for both revisions]

The Reset and Halt switches also have different footprints. Rev 5 uses the
KSA0-series pattern, with holes spaced 7.62 × 5.08 mm. Rev 6 uses a 6 mm
tactile switch footprint with holes spaced 6.5 × 4.5 mm. Match replacement
switches to the holes on the board you have.

- [Reset and Halt switch footprint change]

### Schematics and board layouts

The Rev 6 announcement describes the changes since Rev 3 and Rev 4. The
September 2020 Rev 5 schematic already connects `/WAIT` and the I/O expander's
interrupt output to the AVR. Its PCB already has the J6 links for connecting
the serial signals to the backplane.

- [Archived Rev 5 KiCad schematic]
- [Archived Rev 5 KiCad board]
- [Rev 6 schematic PDF]
- [Rev 6 KiCad board]

[archived firmware for those boards]:
  ../guides/firmware-installation.md#build-and-upload-on-rev-3-and-rev-4
[installation troubleshooting]:
  ../guides/firmware-installation.md#installation-troubleshooting
[JP1 and JP2]: ../reference/classic-jumpers.md#jp1-and-jp2-on-rev-1-to-rev-4
[J4 jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[Rev 6 project log and the serial power fix]:
../blog/2020-10-03-z80ctrl-rev-6-and-cpuramrtc-board.md#inline-serial-resistors
[J6 pin assignments for both revisions]:
../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6
[Reset and Halt switch footprint change]:
https://github.com/jblang/z80ctrl/commit/a63ba71ef79e5b377e0e71f283d078b99fb8724f
[Archived Rev 5 KiCad schematic]:
https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.sch
[Archived Rev 5 KiCad board]:
https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.kicad_pcb
[Rev 6 schematic PDF]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Rev 6 KiCad board]: ../../hardware/rev6/z80ctrl.kicad_pcb
