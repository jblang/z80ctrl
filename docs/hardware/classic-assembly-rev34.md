# Classic Rev 3 and Rev 4 assembly

Rev 3 and Rev 4 go together much the same way. Before ordering parts, check the
revision printed on your PCB. Both boards take a 14-pin chip at U3, but Rev 3
needs a 74HCT74 and Rev 4 needs a 74HCT02. The photo shows a Rev 4 with a
Pololu SD breakout. A few parts moved between revisions, so go by the labels on
your own board when fitting them.

You'll also need a Z80 CPU and RAM on an extended RCBus backplane. If you
already have an RC2014, see [Hardware selection] to work out which cards you
can reuse.

![Assembled classic Rev 4 board]

- [Rev 3 schematic (KiCad)][rev-3-schematic-kicad]
- [Rev 4 schematic (KiCad)][rev-4-schematic-kicad]
- [Rev 4 schematic (PDF)][rev-4-schematic-pdf]

## Bill of materials

The quantities are for one board. Choose one SD breakout and the U3 chip for
your revision. The shared parts fit either revision. All pin headers use 2.54
mm spacing.

The [Rev 4 bill of materials (CSV)][z80ctrl_bom_rev4] includes supplier part
numbers for Mouser or DigiKey. If you're building Rev 3, use the CSV for shared
parts. The table below shows which U3 to order and which parts are specific to
Rev 4.

| Reference | Quantity | Part |
| --- | ---: | --- |
| C1, C4–C7 | 5 | 100 nF (0.1 µF) ceramic capacitor |
| C2, C3 | 2 | 18 pF ceramic capacitor |
| D1, D3 | 2 | 1N4148 diode |
| D2 | 1 | 3 mm LED |
| J1 | 1 | 1 × 39 right-angle pin header for the main bus |
| J2 | 1 | 1 × 23 right-angle pin header for the extended bus |
| J3 | 1 | 2 × 3 straight pin header for ISP |
| J4 | 1 | 2 × 6 straight pin header for the wait-address jumper |
| J5, J6 | 2 | 1 × 6 right-angle serial pin header |
| J7 or J8 | 1 | Pololu 2587 (J7) or Adafruit 254 (J8) microSD breakout with its mounting header |
| J9 (Rev 4) | 1 | 1 × 3 straight pin header for the clock jumper |
| JP1 | 1 | 1 × 2 straight pin header for the serial power link |
| JP2 (Rev 4) | 1 | 1 × 2 straight pin header for the expansion reset link |
| R1 | 1 | 10 kΩ axial resistor |
| R2 | 1 | 1 kΩ axial resistor |
| R3 (Rev 4) | 1 | 10 kΩ axial resistor |
| SW1, SW2 | 2 | Through-hole tactile pushbutton, KSA0M412LFT or equivalent |
| U1 | 1 | 74HCT139 dual decoder and 16-pin DIP socket |
| U2 | 1 | ATmega1284P-PU microcontroller and 40-pin DIP socket |
| U3 (Rev 3) | 1 | 74HCT74 dual D-type flip-flop and 14-pin DIP socket |
| U3 (Rev 4) | 1 | 74HCT02 quad NOR gate and 14-pin DIP socket |
| U4 | 1 | MCP23S17-E/SP SPI I/O expander and 28-pin DIP socket |
| Y1 | 1 | 20 MHz through-hole crystal, HC-49 low-profile package |
| J4 | 1 | 2.54 mm jumper block |
| J9 (Rev 4) | 1 | 2.54 mm jumper block |

## Assemble the board

Look over the bare board for damaged pads, blocked holes, or copper joining
pads that should be separate. Put your multimeter in continuity or resistance
mode and touch its probes together so you know how it shows a short. Then
measure across the two `C1` pads. One is power and the other is ground on both
revisions. If the meter shows a short, find the cause before soldering. Keep
the board on the bench with all power disconnected during assembly.

Start with the low parts so the board can lie flat as you work. Warm the lead
and pad together with the iron, then feed a little solder into the joint. It
should flow around the lead and onto the pad. Check for solder that bridges
neighbouring pads before trimming the leads. If you're setting up a bench for
the first time, gather the [tools and supplies] before soldering.

### 1. Fit the resistors and diodes

Fit a **10 kΩ** resistor at `R1` and a **1 kΩ** resistor at `R2`. On Rev 4, fit
a second **10 kΩ** resistor at `R3`, near the Halt button. Measure the
resistors before fitting them if their colour bands look similar. Either lead
can go in either hole. Bend the leads so that the body of the resistor sits
close to the board.

Fit a `1N4148` diode at `D1` and another at `D3`. The dark band on the diode
marks its cathode and goes at the square pad. Find `D3` by its printed label,
since its location changed between revisions.

### 2. Fit the capacitors, crystal, and buttons

Fit the two **18 pF** capacitors at `C2` and `C3`, with the `20 MHz` crystal at
`Y1` between them. Fit the five **100 nF** capacitors (`0.1 µF` in the BOM) at
`C1`, `C4`, `C5`, `C6`, and `C7`. The ceramic capacitors and the two-lead
crystal can go either way around. Seat them close to the board so their leads
are short.

Fit Reset at `SW1` and Halt at `SW2`. The buttons should sit flush with the
board so they stay square when you press them. Fit the `D2` LED with its
cathode in the square pad. On a new LED that's the short leg. You can usually
identify it by the flat on the rim if the legs were already clipped.

### 3. Fit the sockets

Use the table in step 6 to find the correct socket for each position. Match the
notch at one end of the socket to the notch on the PCB outline so you can tell
which way the chip goes later. Solder two pins at opposite corners, then check
that the socket sits flat before soldering the remaining pins. Set the chips
aside until the board has passed inspection.

### 4. Fit the headers

The mating pins on J1 and J2 point past the bottom edge of the card, as shown
in the photo. Solder one pin at each end of each header to hold it in place.
Check on the bench that the plastic bodies sit flat against the PCB and the two
rows of pins are parallel. If a header is crooked, reheat the end joints and
straighten it. Finish soldering both rows before plugging the board into the
backplane.

| Position | What goes there |
| --- | --- |
| J1 and J2 | The 39-pin main bus and the 23-pin extension. |
| J3 | Straight two-row, six-pin ISP header for an AVR programmer. |
| J4 | Straight two-row, twelve-pin header for the wait-address jumper. |
| J5 and J6 | Two right-angle, six-pin serial headers marked SERIAL1 and SERIAL2. |
| JP1 | Straight two-pin header for serial adapter power. |
| JP2 | Straight two-pin header for the expansion reset link. Rev 4 only. |
| J9 | Straight three-pin header marked CLK/WAIT. Rev 4 only. |

### 5. Fit the SD breakout

Use the nine-pin row at **J7** for the Pololu 2587 or the eight-pin row at
**J8** for the Adafruit 254. The photo shows the Pololu breakout with the
Adafruit row empty just below it. The two breakouts have different pinouts.
Before soldering, check that the breakout's power and ground pins line up with
the corresponding pads on the schematic.

Solder one end pin of the breakout header first. Check that the breakout is
seated squarely and that you can reach the card slot from the edge of the
board. Then solder the remaining pins.

### 6. Inspect the board and insert the chips

Check the solder side for bridges and stray bits of wire, especially between
socket pins and along the long bus headers. Repeat the short check across the
two `C1` joints before inserting the chips. The meter may beep briefly while
the capacitors charge. If it keeps indicating a short, look for a solder bridge
or a loose clipping before applying power.

With the board still disconnected, match the part number on each chip to its
socket. Both revisions use the same socket for U3, so read the marking on the
chip before pressing it in.

| Position | Socket | Rev 3 chip | Rev 4 chip |
| --- | --- | --- | --- |
| U1 | 16-pin DIP | 74HCT139 | 74HCT139 |
| U2 | 40-pin DIP | ATmega1284P-PU | ATmega1284P-PU |
| U3 | 14-pin DIP | **74HCT74** | **74HCT02** |
| U4 | 28-pin DIP | MCP23S17 | MCP23S17 |

Align each chip's notch or pin 1 mark with the PCB outline. If the legs splay
outward, ease them inward so both rows line up with the socket. Start both rows
together, press the chip into place, and look along each side for any legs that
folded underneath.

## Set the jumpers

On either board, fit a jumper to **J4 pins 11–12**. This is the rightmost pair
with the board facing you as shown in the photo. It enables wait states for
**all I/O addresses**. Leave **JP1** open so the card takes its power from the
backplane. Keep **J3**, the ISP programming header, clear of jumper blocks.

On Rev 4, also fit a jumper across **J9 pins 1–2**, the square pad and the
middle pin, so z80ctrl supplies the clock. Leave **JP2** open.

Before plugging the board in, turn off the backplane. Line up the `Pin 1` mark
on the card with the backplane's pin 1 and make sure both rows go into the
right sockets.

Once the board is assembled, you can install the monitor. If you fitted a
factory-new AVR, it needs a bootloader programmed before the first serial
upload.

- [Classic z80ctrl jumper reference]
- [Firmware installation]

[Hardware selection]: getting-started.md
[Assembled classic Rev 4 board]:
https://raw.githubusercontent.com/jblang/z80ctrl/a26dc75e766ed82623af0d7a40666c0655a4c1d3/board.jpg
[rev-3-schematic-kicad]: ../../hardware/rev3/z80ctrl.sch
[rev-4-schematic-kicad]: ../../hardware/rev4/z80ctrl.sch
[rev-4-schematic-pdf]: ../../hardware/rev4/z80ctrl_schematic_REV4.pdf
[z80ctrl_bom_rev4]: ../../hardware/rev4/z80ctrl_bom_REV4.csv
[tools and supplies]: getting-started.md#before-you-solder
[Classic z80ctrl jumper reference]: ../reference/classic-jumpers.md
[Firmware installation]: ../guides/firmware-installation.md
