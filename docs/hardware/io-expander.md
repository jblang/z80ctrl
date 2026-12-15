# SPI I/O expander board assembly

If you want to connect switches, LEDs or another SPI device to z80ctrl, the I/O
expander plugs into the same extended RCBus backplane. It picks up SPI from the
user pins and gives you four eight-bit GPIO ports and headers for up to four
SPI devices. There's also room for a battery-backed clock. The board in the
photo and the assembly instructions below are for Rev 2.

![Assembled Rev 2 SPI I/O expander with two GPIO headers fitted]

If you need a PCB made, you can send the Gerber files to JLCPCB or order the
board from the shared OSH Park project.

- [Rev 2 I/O expander schematic]
- [I/O expander KiCad files]
- [Rev 2 Gerber files]
- [JLCPCB]
- [OSH Park shared project]
- [Hardware selection]

## Choosing the RTC

The I/O expander and the CPU/RAM/RTC board share the AUXCS1 chip select, so
only one RTC chip can be fitted when you use both boards in the same system. If
you have both boards, I recommend using the DS1302+ at U6 on the CPU board. If
both clocks are already fitted, turn off the backplane, take the coin cell out
of the expander, and lift the DS1306+ out of its socket at U4. The battery
holder and the other components can stay in place. If you choose to use the
clock on the expander, remove the coin cell and U6 from the CPU board.

The standard Rev 6 firmware uses the CPU board's DS1302+. If you keep the
expander's DS1306+, [select its RTC driver] before building the firmware.

## Rev 2 bill of materials

The quantities are for one board with both I/O expanders and all the
connectors. All pin headers use 2.54 mm spacing. If you plan never to use the
clock on this board, leave out the parts marked RTC here.

| Reference | Quantity | Part |
| --- | ---: | --- |
| BT1 | 1 | Keystone 3001 through-hole holder for a 12 mm coin cell (RTC) |
| — | 1 | CR1216 3 V coin cell for BT1 (RTC) |
| C1–C5 | 5 | 100 nF (0.1 µF) ceramic capacitor, 2.5 mm lead spacing |
| J1 | 1 | 1 × 39 right-angle pin header for the main bus |
| J2 | 1 | 1 × 23 right-angle pin header for the extended bus |
| J3–J6 | 4 | 1 × 7 right-angle pin header for the SPI ports |
| J7–J10 | 4 | 2 × 6 right-angle pin header for the GPIO ports |
| JP1–JP6, J11 | 7 | 1 × 3 straight pin header for the jumpers |
| — | 7 | 2.54 mm jumper block for each fitted address and reset header |
| U1 | 1 | 74HCT32 quad OR gate and 14-pin DIP socket |
| U2, U3 | 2 | MCP23S17-E/SP SPI I/O expander and 28-pin DIP socket |
| U4 | 1 | DS1306+ RTC and 16-pin DIP socket (RTC) |
| U5 | 1 | 74HCT04 hex inverter and 14-pin DIP socket |
| Y1 | 1 | 32.768 kHz through-hole watch crystal, 2 × 6 mm cylindrical body (RTC) |

Fit the peripheral headers you expect to use. The photo shows GPIO A and B
fitted, with GPIO C and D and the SPI footprints left open.

- For one expander, fit U2 and its three address headers. Leave U3 and JP4–JP6
  empty. U2 provides GPIO A and B and the SPI chip select signals.
- If you omit the SPI ports, you can leave out U1. Fit U5 if you use the RTC or
  need active-high SPI chip selects.
- Each bypass capacitor sits beside the chip it serves. You can fit all five
  even if you leave a chip out.

## Assembly instructions

Check the bare PCB for damaged pads, blocked holes, and stray copper. Touch the
probes of your multimeter together in continuity or resistance mode so you know
how it reports a short. Measure across the two pads at `C1`, which connect to 5
V and ground. If the meter gives the same reading across those pads, find the
cause before soldering. Keep the card disconnected from the backplane and leave
the battery out while you work.

The lowest parts go in first so the board can rest flat. Heat the lead and pad
together with the iron, then feed a little solder into the joint. Look for
solder flowing around the lead and onto the pad. Check for bridges before
trimming the leads.

- [Bench tools and soldering preparation]

### 1. Fit the capacitors and crystal

Fit the five **100 nF** ceramic capacitors at `C1` through `C5`. The capacitors
can go either way around. Keep their bodies close to the board. If you are
fitting the clock, lay the **32.768 kHz** crystal in the outline at `Y1`,
between the battery holder and the address headers for U2, as shown in the
photo. Its two leads can go in either hole.

### 2. Fit the sockets

Use the table in step 5 to match the socket sizes to the chip positions. Line
up the notch in each socket with the notch on the printed board outline. Solder
one pin at each of two opposite corners and check that the socket lies flat
before doing the remaining pins. Leave the chips out until you have finished
the soldering and checked the board again.

### 3. Fit the battery holder

If you are fitting the clock, add a small bump of solder to the large round
ground pad at the centre of `BT1`. This pad contacts the bottom of the coin
cell, and the holder covers it once it is in place. Put the holder's two tabs
through the outside holes, matching the holder to the outline, and solder the
tabs from the back. Leave the battery out until the board has passed
inspection.

### 4. Fit the headers

The straight three-pin headers go at the address positions and at `J11`. The
right-angle headers face out past the edge of the board. Solder one pin at each
end of each header to hold it in place. On the bench, check that the plastic
bodies sit flat and that the bus pins point straight out in two parallel rows.
If you have to straighten a header, reheat the end joints while it is on the
bench. Once the headers are straight, solder all the pins before plugging the
card into the backplane.

You don't need to install headers for GPIO or SPI ports that you don't intend
to use.

| Position | What goes there |
| --- | --- |
| J1 and J2 | The 39-pin main bus header and 23-pin extension. The mating pins project past the bottom edge. |
| J3–J6 | Four seven-pin SPI headers along the top edge. |
| J7 and J10 | Double-row headers for GPIO B and GPIO A, respectively, along the right edge. |
| J8 and J9 | Double-row headers for GPIO C and GPIO D along the left edge. |
| JP1–JP3 and JP4–JP6 | Two sets of straight three-pin address headers, one set for each fitted MCP23S17. |
| J11 | Straight three-pin reset header near the lower right corner. |

### 5. Inspect the board and insert the chips

Hold the board under a good light and look for bridges between socket pins and
along the bus headers. Remove loose wire clippings and measure across the two
`C1` joints again. A capacitor can make the meter beep briefly as it charges.
If the meter keeps showing a short, find the bridge or misplaced part before
installing the chips.

| Position | Socket | Chip |
| --- | --- | --- |
| U1 | 14-pin DIP | 74HCT32 |
| U2 and U3 | 28-pin DIP | MCP23S17-E/SP |
| U4 | 16-pin DIP | DS1306+ |
| U5 | 14-pin DIP | 74HCT04 |

Read the part number on each chip before fitting it. U1 and U5 both have 14
pins, so they are easy to mix up. Line up the chip's notch or pin 1 mark with
the notch in the socket. If a row of legs splays out, ease it inward until both
rows can enter the socket together. When the chip is seated, check that no legs
have folded underneath. If you fitted the RTC, slide the coin cell under its
clip with the marked positive side up.

## Initial jumper settings

For the first expander board, set U2 to address **1** and, if fitted, U3 to
address **2**. Hold the board as shown in the photo, with the bus headers
towards you. The upper pair on an address header is pins 2–3. The lower pair is
pins 1–2. Use the **JP numbers** in the table because the A0 and A1 labels next
to U3 are swapped on Rev 2.

| Chip | Address | Lower pair (pins 1–2) | Upper pair (pins 2–3) |
| --- | ---: | --- | --- |
| U2 | 1 | JP1 | JP2 and JP3 |
| U3 | 2 | JP5 | JP4 and JP6 |

Put the **J11** jumper on the left-hand pair, **pins 2–3**. This ties the
expanders' reset inputs to VCC for the initial setup.

- [Address and reset jumper reference]

## Backplane connections

With the backplane off, check that the slots for z80ctrl and the expander share
the six user signals, including the connections on the extended row. The
backplane may need extra socket contacts or jumpers to carry those signals. The
square pad at the end of J1 marks pin 1. Line it up with pin 1 of the slot
before inserting both rows. Keep external devices disconnected from the GPIO
and SPI headers for the first check.

- [Backplane options and user-pin connections]
- [Monitor commands for I/O expander registers]
- [I/O expander access from a Z80 program]

## GPIO connectors

Each GPIO connector has an eight-bit port and a pair of power and ground pins
at each end. The row farther from the PCB is shown at the top.

```
VCC 0 2 4 6 VCC
GND 1 3 5 7 GND
```

Leave the headers disconnected for the first check. With the usual jumpers,
`ioxwr 20 01` selects U2. Read the direction of port A with `ioxrd 21`. Each
set bit means that pin is an output. To read the pins themselves, use
`ioxrd 23` for port A and `ioxrd 24` for port B. If you fitted U3, select it
with `ioxwr 20 02` and use the same two reads for ports C and D.

If you lose track of which chip you selected, `ioxrd 20` gives you its address.
That value is the one the firmware remembers, so you'll get it back even if the
socket is empty. To see a pin actually change, try the [A0–A1
loopback][a0-a1-loopback].

## SPI connectors

The OR gates at U1 combine four signals from GPIO B on U2 with AUXCS2 to
provide four chip selects. The board brings SCK, MISO, and MOSI to each SPI
connector along with both polarities of its chip select. The square pad marks
pin 1, the active-high CS signal. The neighbouring pin, /CS, is the active-low
signal.

```
CS /CS MOSI MISO SCK GND VCC
```

The AVR selects a peripheral by setting one of GPB4–GPB7 low on the I/O
expander and then selecting AUXCS2. That asserts the corresponding SPI
connector's chip select. When the AVR returns to IOXCS, the OR gates release
all four chip selects so the AVR can talk to the expander again and raise the
GPIO line it had pulled low.

### Reserve populated SPI headers

The classic decoder selects AUXCS2 when idle, including during SD
initialization. Declare attached peripherals in the Rev 6 build **before
connecting them**. The default build leaves all pins available for GPIO. In
[firmware/avr.ini], enable `-DIOX_SPI_MASKS=0x10,0,0,0,0,0,0` for SPI1 on U2 at
address 1. The seven masks correspond to addresses 1 through 7. In each mask
use `10h`, `20h`, `40h` and `80h` for SPI1 through SPI4, combining bits for
multiple devices. Strap U2 to an odd address (1, 3, 5 or 7) and set the mask at
that address. Use a zero **mask** for U3 and all even addresses. An even
address with a nonzero mask still reserves the pins but cannot use SPI.

Build and upload the firmware. It preloads reserved pins high as soon as the
expanders respond to individual addresses, then makes them outputs. The pins
stay reserved across guest sessions.

With J11 tied to VCC, an AVR reset during a transfer can leave the expander
driving a select low. Each return to AUXCS2 during startup can then pulse that
header until the firmware raises its latch. A pull-up cannot override an output
driven low. If the backplane carries AVR reset on D15, use [J11 pins
1–2][j11-pins-1-2] so the expanders reset with the AVR.

With the peripheral disconnected, verify inactive chip select through power-up,
reset, SD and RTC traffic with a logic analyzer. Include a reset during a
transfer. If a select floats while the pin is an input, provide an external
pull-up on that GPB line. Repeat the check before attaching the device.

### Check one SPI transaction

For an MCP3008 on SPI1 at U2 address 1, use the [`z8c_spi_xfer`
example][z8c_spi_xfer-example]. Send `01 80 00` at the slow clock in one [DMA
request]. Check the status before reading the reply from the same buffer.
Discard the first byte. The low two bits of the second and all eight bits of
the third form the channel 0 sample.

Check for one active select spanning 24 clock cycles per sample, including with
the guest timer running. Expect readings near 0 at ground and 1023 at the
reference voltage. See [MCP3008 Figure 6-1].

## RTC

The DS1306+ has its own chip select, AUXCS1, so the AVR can talk to it
directly. U5 inverts that signal for the RTC. A CR1216 coin cell keeps the
clock running when the backplane is off.

- [DS1306 datasheet]
- [MCP23S17 datasheet]
- [MCP23S17 register definitions]

[Assembled Rev 2 SPI I/O expander with two GPIO headers fitted]:
  ../../hardware/iox/board.jpg
[Rev 2 I/O expander schematic]: ../../hardware/iox/z80ctrl-iox.pdf
[I/O expander KiCad files]: ../../hardware/iox
[Rev 2 Gerber files]:
  https://cdn.hackaday.io/files/1583386774332992/z80ctrl-iox_rev2_gerbers.zip
[JLCPCB]: https://jlcpcb.com/
[OSH Park shared project]: https://oshpark.com/shared_projects/txaliuVZ
[Hardware selection]: getting-started.md
[select its RTC driver]:
  ../guides/firmware-installation.md#rtc-firmware-selection
[Bench tools and soldering preparation]: getting-started.md#before-you-solder
[Address and reset jumper reference]:
  ../reference/classic-jumpers.md#rev-2-spi-io-expander-jumpers
[Backplane options and user-pin connections]:
  getting-started.md#backplane-options
[Monitor commands for I/O expander registers]:
  ../reference/monitor-commands.md#io-and-terminal
[I/O expander access from a Z80 program]:
  ../guides/native-programming.md#accessing-the-io-expander
[a0-a1-loopback]: ../guides/native-programming.md#accessing-the-io-expander
[firmware/avr.ini]: ../../firmware/avr.ini
[j11-pins-1-2]: ../reference/classic-jumpers.md#rev-2-spi-io-expander-jumpers
[z8c_spi_xfer-example]: ../reference/guest-assembly.md#iox-spi
[DMA request]: ../reference/dma-and-byte-io.md#iox-spi-transfer-0x26
[MCP3008 Figure 6-1]:
https://ww1.microchip.com/downloads/aemDocuments/documents/MSLD/ProductDocuments/DataSheets/MCP3004-MCP3008-Data-Sheet-DS20001295.pdf#page=21
[DS1306 datasheet]:
https://www.analog.com/media/en/technical-documentation/data-sheets/ds1306.pdf
[MCP23S17 datasheet]:
  https://ww1.microchip.com/downloads/en/DeviceDoc/20001952C.pdf
[MCP23S17 register definitions]: ../../firmware/lib/iox/mcp23s17.h
