# CPU, RAM, and RTC board assembly

With this board and a z80ctrl you can fit a complete Z80 system in two
backplane slots. The board in the photo is Rev 2. It carries the Z80, 512 KiB
of banked RAM and a battery-backed real-time clock. z80ctrl supplies the CPU
clock, sets up the RAM bank register at startup and lets programs on the Z80
read the RTC.

![Assembled Rev 2 CPU, RAM, and RTC board]

## Order a PCB

The Rev 2 PCB is a two-layer, 1.6 mm design. Open the [KiCad project], then
open its board layout, `z80ram.kicad_pcb`, in the PCB Editor. Use the
[Gerber export procedure] to generate the board outline, copper, solder
mask, silkscreen and drill files. Check the resulting plots before sending
them to your PCB fabricator. Order the board with the layer count and
thickness shown in the design. The PCB can then be assembled from the parts
list below.

- [Rev 2 CPU, RAM, and RTC schematic]
- [KiCad files]
- [Hardware selection]

## Choosing the RTC

This board and the I/O expander share the AUXCS1 chip select, so only one RTC
chip can be fitted when you use both boards in the same system. I recommend
keeping the DS1302+ at U6 on this board. If both clocks are already fitted,
turn off the backplane, take the coin cell out of the I/O expander, and lift
the DS1306+ out of its socket at U4. The battery holder and the other
components can stay in place. If you choose to use the clock on the expander,
remove the coin cell and U6 from this board.

The standard Rev 6 firmware uses this board's DS1302+. If you keep the
expander's clock, [select its RTC driver] before building the firmware.

## Rev 2 bill of materials

The table lists the parts for one board, including the RTC. If you plan to use
the clock on the I/O expander, leave out the parts marked RTC here. Both bus
headers use 2.54 mm spacing.

The [bill of materials (CSV)] includes supplier part numbers.

| Reference | Quantity | Part |
| --- | ---: | --- |
| BT1 | 1 | Keystone 3001 through-hole holder for a 12 mm coin cell (RTC) |
| — | 1 | CR1216 3 V coin cell for BT1 (RTC) |
| C1–C6 | 6 | 100 nF (0.1 µF) ceramic capacitor, 2.5 mm lead spacing |
| J1 | 1 | 1 × 39 right-angle pin header for the main bus |
| J2 | 1 | 1 × 23 right-angle pin header for the extended bus |
| Q1 | 1 | 2N7000 MOSFET, TO-92 (RTC) |
| R1 | 1 | 10 kΩ axial resistor (RTC) |
| RN1 | 1 | 10 kΩ bussed resistor network, 5-pin SIP, such as Bourns 4605M-101-103LF |
| U1 | 1 | Z84C0010PEG 10 MHz Z80 CPU and wide 40-pin DIP socket |
| U2 | 1 | 74HCT574 octal register and 20-pin DIP socket |
| U3 | 1 | 74HCT257 quad multiplexer and 16-pin DIP socket |
| U4 | 1 | AS6C4008-55PCN 512 KiB SRAM and wide 32-pin DIP socket |
| U5 | 1 | 74HCT138 decoder and 16-pin DIP socket |
| U6 | 1 | DS1302+ RTC and 8-pin DIP socket (RTC) |
| Y1 | 1 | 32.768 kHz through-hole watch crystal, 2 × 6 mm cylindrical body (RTC) |

The wide sockets at U1 and U4 have 15.24 mm between pin rows. The other sockets
have 7.62 mm between rows.

## Assembly instructions

Look over the bare PCB for damaged pads, blocked holes, and bits of copper
between pads. Set a multimeter to resistance or continuity and touch its probes
together so you can see how it indicates a short. Then measure across the two
pads at `C1`. One is connected to 5 V and the other to ground. If you get the
same reading across the pads, find the cause before soldering. Keep the board
on the bench with power disconnected and the coin cell out while you work.

Start with the low parts so the board can rest flat. Heat the lead and pad
together with the iron, then feed a little solder into the joint. It should
flow onto both surfaces. Look for bridges between nearby pads and trim the
leads after the solder sets.

- [Bench tools and soldering preparation]

### 1. Fit the small components

Fit the **10 kΩ** resistor at `R1` if you are building the clock. Bend its
leads to fit the holes so the body sits close to the board. The resistor can go
either way around. The five-pin resistor network at `RN1` has a common lead
that must go into pin 1. Look for a dot or stripe at the pin 1 end of the
network and line it up with the square pad on the board. The assembled photo
shows the network just above the long bus headers.

Fit the six **100 nF** ceramic capacitors at `C1` through `C6`. Either lead can
go in either hole. For the RTC, fit the **32.768 kHz** crystal at `Y1` and the
**2N7000** at `Q1`. Lay the crystal in its outline as shown in the photo, and
match the flat side of the transistor to the flat side of its printed outline.
Start all three leads of Q1 in their holes before pressing it down.

### 2. Fit the sockets

Use the table in step 5 to match each socket to its position. Line up the notch
at the end of the socket with the notch on the PCB outline. Solder one pin at
each of two opposite corners and check that the socket lies flat before
soldering the remaining pins. Keep the chips aside until the board has passed
inspection.

### 3. Fit the battery holder

If you are fitting the RTC, put a small bump of solder on the large round
ground pad in the middle of `BT1` before fitting the holder. That bump makes
contact with the underside of the battery. Once the holder is soldered in
place, the pad is hard to reach. Fit the two tabs of the holder through the
outer holes, matching the opening in the holder to the outline so the cell can
slide in. Keep the cell out for now.

### 4. Fit the bus headers

The 39-pin header at `J1` and the 23-pin header at `J2` face the same way, with
their mating pins pointing beyond the bottom edge of the board as shown in the
photo. Solder one pin at each end of each header to hold it while you check
that the plastic bodies sit flat against the PCB and the two rows of pins are
parallel. If a row is crooked, reheat the end joints and straighten it on the
bench. Solder every pin on both headers before plugging the board into the
backplane.

### 5. Inspect the board and insert the chips

Examine the solder side under good light, especially between the socket pins
and along both bus headers. Remove any loose lead clippings and measure across
the two `C1` joints again. Your meter may beep briefly while the capacitors
charge. If it continues to indicate a short, look for a solder bridge or a
stray clipping before fitting the chips or applying power.

| Position | Socket | Chip |
| --- | --- | --- |
| U1 | 40-pin DIP, 15.24 mm between rows | Z84C0010PEG |
| U2 | 20-pin DIP | 74HCT574 |
| U3 | 16-pin DIP | 74HCT257 |
| U4 | 32-pin DIP, 15.24 mm between rows | AS6C4008-55PCN |
| U5 | 16-pin DIP | 74HCT138 |
| U6 | 8-pin DIP | DS1302+ |

Match the numbers on the chips to the table. U3 and U5 use sockets of the same
size, so check their markings before inserting them. Line up each chip's notch
or pin 1 mark with the matching end of its socket. If the legs splay out, ease
them inward until both rows start in the socket together. Press the chip into
place and look along both sides for legs that may have folded underneath. Leave
U6 out until you've checked that the backplane carries the RTC signals.

## Backplane connections

Before you fit the RTC, check the backplane with the power off. The RTC talks
to z80ctrl over the user pins, and a floating chip select can interfere with
other devices on the SPI bus. All six user signals should connect between the
slots for the two boards.

On a Backplane Pro, the usual sockets are four contacts short at the end of the
extended header. A four-pin socket strip fills the gap in each slot. On an
SC11x, fit the jumpers that carry the user signals between the slots.

If you are fitting the clock, insert U6 after checking those connections. Slide
the coin cell under the holder's clip with the marked positive face up. With
the backplane still off, line up the `Pin 1` marking on the card with pin 1 on
the backplane and check that both rows go into the matching sockets.

- [Backplane options]
- [SPI I/O expander board]
- [Firmware installation]

## Hardware notes

### Z80 CPU

This board is intended to use the Zilog Z84C0010PEG 10 MHz Z80 CPU. Other
pin-compatible Z80 chips may work, but z80ctrl can generate a clock signal up
to 10 MHz, so the CPU should be able to handle that speed. The CPU is connected
to the RAM and the RCBus. The resistor network pulls up NMI, WAIT, BUSRQ, and
INT to prevent false triggering. RESET needs a pull-up on the backplane.

### 512KB RAM

The Z80 sees two 32 KiB windows into sixteen banks of RAM. The write-only
register at `70h–7Fh` selects one bank for each window. All sixteen port
addresses are mirrors.

| Register bits | Z80 address window |
| --- | --- |
| 0–3 | Lower 32 KiB (`0000h–7FFFh`) |
| 4–7 | Upper 32 KiB (`8000h–FFFFh`) |

Writing `10h` selects bank 0 for the lower window and bank 1 for the upper
window, mapping the first 64 KiB of physical RAM. At power-on the bank numbers
are undefined until z80ctrl sets them. Software must keep track of the values
it writes.

### DS1302+ RTC

The DS1302+ RTC uses three of the signals that z80ctrl brings out on the RCBus
user pins. To talk to the clock, z80ctrl disables its SPI peripheral, selects
the clock with AUXCS1, and drives SCK itself. The clock uses a three-wire
protocol, so MISO carries data in both directions.

- [DS1302+ datasheet]
- [Monitor commands for the clock]
- [Guest assembly reference]

[Assembled Rev 2 CPU, RAM, and RTC board]: ../../hardware/z80ram/board.jpg
[Rev 2 CPU, RAM, and RTC schematic]:
  ../../hardware/z80ram/z80ram_schematic_REV2.pdf
[KiCad files]: ../../hardware/z80ram
[KiCad project]: ../../hardware/z80ram/z80ram.kicad_pro
[Gerber export procedure]: ../developer/hardware-design.md#export-fabrication-files
[bill of materials (CSV)]: ../../hardware/z80ram/z80ram_bom_REV2.csv
[Hardware selection]: getting-started.md
[select its RTC driver]:
  ../guides/firmware-installation.md#rtc-firmware-selection
[Bench tools and soldering preparation]: getting-started.md#before-you-solder
[Backplane options]: getting-started.md#backplane-options
[SPI I/O expander board]: io-expander.md
[Firmware installation]: ../guides/firmware-installation.md
[DS1302+ datasheet]: https://datasheets.maximintegrated.com/en/ds/DS1302.pdf
[Monitor commands for the clock]:
  ../reference/monitor-commands.md#io-and-terminal
[Guest assembly reference]: ../reference/guest-assembly.md
