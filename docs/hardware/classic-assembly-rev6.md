# Classic Rev 6 assembly

The Rev 6 board in the photo has a Pololu SD breakout. You can also fit the
Adafruit breakout, which uses the other row of holes at J7. Check that your PCB
says Rev 6 before using the parts list below. The [Rev 6 schematic] shows which
way the parts go. The CPU and RAM plug into the backplane alongside z80ctrl.

![Assembled classic Rev 6 board]

- [Hardware selection]

To have a board made, use the Rev 6 Gerber files or check the revision of the
KiCad design before exporting your own. Once you have the PCB, use the parts
list below to order the components.

- [Rev 6 Gerber files]
- [OSH Park project]
- [KiCad design files]

## Rev 6 bill of materials

The quantities here are for one board. Check the part numbers on the chips and
choose one SD breakout. All pin headers use 2.54 mm spacing.

The [Rev 6 bill of materials (CSV)][z80ctrl_bom_rev6] includes supplier part
numbers for Mouser or DigiKey.

| Reference | Quantity | Part |
| --- | ---: | --- |
| C1, C4–C7 | 5 | 100 nF (0.1 µF) ceramic capacitor |
| C2, C3 | 2 | 18 pF ceramic capacitor |
| D1, D3 | 2 | 1N4148 diode |
| D2 | 1 | 3 mm LED |
| J1 | 1 | 1 × 39 right-angle pin header for the main bus |
| J2 | 1 | 1 × 23 right-angle pin header for the extended bus |
| J3 | 1 | 2 × 3 straight pin header for ISP |
| J4, J6 | 2 | 2 × 6 straight pin header for jumper blocks |
| J5 | 1 | 2 × 6 right-angle pin header for serial |
| J7 | 1 | Pololu 2587 or Adafruit 254 microSD breakout with its mounting header |
| R1 | 1 | 10 kΩ axial resistor |
| R2–R6 | 5 | 1 kΩ axial resistor |
| SW1, SW2 | 2 | Through-hole 6 mm tactile pushbutton |
| U1 | 1 | 74HCT139 dual decoder and 16-pin DIP socket |
| U2 | 1 | ATmega1284P-PU microcontroller and 40-pin DIP socket |
| U3 | 1 | 74HCT00 quad NAND gate and 14-pin DIP socket |
| U4 | 1 | MCP23S17-E/SP SPI I/O expander and 28-pin DIP socket |
| Y1 | 1 | 20 MHz through-hole crystal, HC-49 low-profile package |
| — | 1 | 2.54 mm jumper block for J4 |

## Assemble the board

Check the bare board for damaged pads, blocked holes, or copper joining pads
that should be separate. Then check the two pads at `C1` with a multimeter in
resistance or continuity mode. One pad is power and the other is ground. First
touch the probes together so you know how your meter indicates a short. If you
get the same reading across the pads, find the cause before going further. Keep
the board disconnected from the backplane and any other power source during
this check.

Fit the lowest parts first so the board can rest flat while you solder. Touch
the iron to the component lead and pad together, then feed a little solder into
the joint. The solder should flow around the lead and onto the pad. Check for
solder bridges to neighbouring pads before trimming the leads. Keep the chips
out of their sockets until you've finished the soldering and checked the board
again.

### 1. Fit the resistors and diodes

Fit the **10 kΩ** resistor at `R1` and the five **1 kΩ** resistors at `R2`
through `R6`. It's worth measuring the two values before you mix them on the
bench. The resistors work either way around. Bend each pair of leads to match
the holes so the body lies close to the board.

Fit a `1N4148` diode at `D1` and another at `D3`. The dark band on the body
marks the cathode. Match it to the bar or `K` marking on the board at each
diode position.

Be sure to populate all four resistors, `R3` through `R6`, before fitting the
SD breakout. The breakout covers that area of the board and makes reaching the
resistors difficult once it's in place.

### 2. Fit the capacitors, crystal, and buttons

Fit the two **18 pF** capacitors at `C2` and `C3`, beside the `20 MHz` crystal
at `Y1`. Fit the five **100 nF** capacitors (`0.1 µF` in the BOM) at `C1`,
`C4`, `C5`, `C6`, and `C7`. The ceramic capacitors and the two-lead crystal can
go either way around. Keep their leads short enough that the parts sit neatly
against the board.

Fit the two pushbuttons. `SW1` is Reset and `SW2` is Halt. Check that each
switch sits flat before soldering all its pins. Fit the LED at `D2`, with its
short leg in the square pad. The flat on the rim of the LED usually marks the
same side, which helps if the legs have already been trimmed.

### 3. Fit the sockets

Use the socket and chip table in step 6 to find the correct socket for each
position. Line up the notch at the end of each socket with the notch on the PCB
outline. That gives you the same orientation mark when you insert the chip
later. Solder a pin in each of two opposite corners first and make sure the
socket lies flat before doing the rest.

### 4. Fit the headers

The photo shows which headers face out from the edge of the board. Fit each
header in its holes and solder one pin at each end to hold it in place. On the
bench, check that the plastic bodies of J1 and J2 sit flat against the PCB and
that both rows of pins point straight out past the edge. If a header is
crooked, reheat the end joints and straighten it. Solder all the pins on both
headers before plugging the board into the backplane.

| Position | What goes there |
| --- | --- |
| J1 and J2 | The 39-pin main bus and the 23-pin extension. Use the right-angle headers shown along the bottom of the photo, with the mating pins projecting beyond the edge of the card. |
| J3 | The straight two-row, six-pin ISP header for an AVR programmer. |
| J4 and J6 | Straight two-row, twelve-pin headers for the /WAIT selection and the backplane links. These take the removable jumper blocks. |
| J5 | The right-angle serial header. The board marks the primary and secondary serial connections `S1` and `S2`. |

### 5. Fit the SD breakout at J7

Both rows at J7 will take a header, but they put power and ground on different
pins. Find the row marked for your breakout, Pololu or Adafruit, and check its
power and ground pins against the schematic. Leave the other row empty.

Take one last look at the joints on R3 through R6 while you can still get at
them. Tack one end of the breakout header, check that the board clears the
resistors and that you can get the card in and out, then solder the remaining
pins.

### 6. Inspect the board and insert the chips

Look over the solder side under good light. Pay particular attention to the
socket pins and bus headers, where a bridge can be easy to miss. Remove loose
lead clippings and repeat the short check across the two `C1` joints before
inserting the chips. The meter may beep briefly while the capacitors charge. If
it keeps indicating a short, look for a bridge or a stray clipping before
applying power.

Match the part number on each chip to its socket in the table below.

| Position | Socket | Chip |
| --- | --- | --- |
| U1 | 16-pin DIP | 74HCT139 |
| U2 | 40-pin DIP | ATmega1284P-PU |
| U3 | 14-pin DIP | 74HCT00 |
| U4 | 28-pin DIP | MCP23S17 |

Line up the chip's notch or pin 1 mark with the PCB outline and start both rows
of pins together. If a row splays outward, ease it inward before pressing the
chip into the socket. When the chip is seated, look along both sides to check
that no legs folded underneath it.

## Set the jumpers

For the first setup, put a single jumper on **J4 pins 11–12**. This is the pair
nearest the SD breakout, as shown in the photo. It enables wait states for
**all I/O addresses**.

Leave **J6** open when the backplane supplies power and the USB serial adapter
is plugged directly into the card. Leave **J3**, the ISP programming header,
clear of jumper blocks.

With the backplane off, check its pin 1 marking against the `Pin 1` mark on the
card before inserting it. Watch both rows of pins so they go into the correct
sockets without shifting by one position.

Once the board is assembled, you can install the monitor. If you fitted a
factory-new AVR, it needs a bootloader programmed before the first serial
upload.

- [Classic z80ctrl jumper reference]
- [Rev 6 firmware installation]

[Rev 6 schematic]: ../../hardware/classic/z80ctrl_schematic_REV6.pdf
[Assembled classic Rev 6 board]: ../../board.jpg
[Hardware selection]: getting-started.md
[Rev 6 Gerber files]:
  https://cdn.hackaday.io/files/1583386774332992/z80ctrl_rev6_gerber.zip
[OSH Park project]: https://oshpark.com/shared_projects/c4PDDUt2
[KiCad design files]: ../../hardware/classic
[z80ctrl_bom_rev6]: ../../hardware/classic/z80ctrl_bom_REV6.csv
[Classic z80ctrl jumper reference]: ../reference/classic-jumpers.md
[Rev 6 firmware installation]: ../guides/firmware-installation.md
