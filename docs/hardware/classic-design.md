# Classic board design notes

Several other people had the idea to combine an AVR with a Z80 before me. I
took inspiration from their projects and designed my own circuit and firmware
to bring together the features I wanted in one board.

- [Ben Ryves’s Z80 and ATmega644P computer]
- [Steve Smith’s ZAViouR board]
- [James R. Strickland’s Junk Box Arduino]
- [Just4Fun’s four-chip Z80 breadboard computer]

## Z80 Bus Interface

The ATmega1284P doesn't have enough I/O to interface with all of the Z80's bus
lines, so I used an SPI I/O expander to provide two additional 8-bit I/O ports.
Reading or writing the expander takes an SPI transaction, so I connected the
data bus, the low byte of the address bus, RD, and WR directly to the AVR.
During a sequential DMA transfer, the high byte of the address changes only
when the transfer crosses a 256-byte boundary, so putting it on the expander
has little effect on transfer speed. INT and NMI are also on the expander,
which adds some latency to interrupt requests.

In Rev 1 and Rev 2, MREQ, BUSREQ, and BUSACK were on the I/O expander, and M1
and HALT were connected directly to the AVR. I found that having BUSREQ on the
expander caused very slow I/O performance once I started using it to hand back
bus control to the Z80. In Rev 3 I moved BUSREQ, BUSACK, and MREQ to the AVR,
and put M1 and HALT on the expander. Rev 4 kept those connections. The
bootloader uses PB0 on the AVR as an output to flash an LED, so I used that pin
for BUSREQ. Both the Z80 and the wait circuit receive BUSREQ as an input, which
makes it safe for the bootloader to drive the line.

In Rev 5 I moved IORQ and MREQ to the I/O expander. On the AVR, WAIT took
IORQ's place on PB1, and IOXINT, the expander's INTA output, took MREQ's place
on PB2. The AVR only needs to change IORQ or MREQ once at the start of a read
or write cycle, so moving them had little effect on transfer speed. This also
meant giving up the expander pins for RFSH and the SD card enable signal. The
monitor can recognize a refresh cycle by checking for MREQ while RD and WR are
both inactive. I dealt with the SD card reset problem separately in Rev 6.

## Clock Generation

The AVR uses a hardware timer to generate the Z80 clock. With a 20 MHz AVR
clock, the normal Z80 clock runs at 10 MHz. The monitor's `clkdiv` command can
slow it down for time-sensitive software. When debugging, the firmware
generates the clock pulses itself so it can check the bus between pulses.
Reading the bus and printing a trace take time, so the Z80 runs more slowly
during tracing.

In Rev 4 I added a jumper that let the AVR pin used for the clock drive the
memory wait circuit when the Z80 had an external clock. When z80ctrl supplies
the clock, that jumper connects the AVR pin to the Z80 clock as before.

## IORQ Handling

The AVR needs more time to service an I/O request than the Z80 would normally
allow. In the first boards I used IORQ to set a flip-flop that asserts WAIT,
holding the Z80 in the current bus cycle until the AVR can respond. Rev 1 and
Rev 2 used a separate AVR pin to reset the flip-flop. In my initial design I
also brought the clock under software control so I could time the handoff back
to the Z80 one cycle at a time. I discovered that this interfered with
peripherals that relied on a steady clock, such as a YM2149 sound card.

Just4Fun's AVR/Z80 project gave me the idea of using BUSREQ for the handoff.
That let me keep the clock running during an I/O read.

1. While driving the data bus, the AVR asserts BUSREQ and releases WAIT.
2. The Z80 samples BUSREQ at the end of the machine cycle and releases the bus
   to acknowledge the request.
3. The AVR switches its data port back to an input and releases BUSREQ. The Z80
   takes control of the bus again.

In Rev 3 I used BUSREQ to reset the flip-flop. The AVR already asserted it when
it was ready to release WAIT, so this freed the pin I'd used for reset.

I originally designed the AVR's I/O interface to respond to requests from the
Z80. Once I started designing sound and video cards, I wanted the AVR to be
able to take control of the bus and issue I/O requests to those cards directly.
In Rev 1 and Rev 2, J4 fed the same decoded I/O request to the AVR and the
flip-flop. In Rev 3 I connected the AVR's IORQ pin directly to the bus so it
could drive IORQ as bus master.

J4 still selected which requests would make the Z80 wait. That meant the AVR
could see an I/O request even when J4 let the Z80 run through it. By the time
the AVR read the address, the Z80 might have moved on to the next bus cycle.
The same wiring carried over to Rev 4, which is why J4 needs to select all I/O
addresses on both revisions.

In Rev 4 I replaced the flip-flop with four NOR gates and added a diode so
z80ctrl and other boards could share the WAIT line. I also added MWAIT to let
the hardware hold the Z80 in a wait state on a memory request. I intended to
use it to debug systems with an external clock, where the AVR couldn't step the
clock itself. J9 could connect the AVR's clock output pin to MWAIT for this
purpose. As I recall, I expected toggling MWAIT for each memory cycle to be too
slow, so I left the mode unimplemented. A pull-up keeps MWAIT inactive when J9
is in the CLK position.

In Rev 5 I used four NAND gates and moved MWAIT to the I/O expander. Driving
MWAIT high now enables memory waits. The Rev 4 circuit uses BUSREQ to release
an I/O wait. In Rev 5, BUSREQ goes straight to the final gate so it can release
a memory wait as well. I planned to leave MWAIT enabled during debugging and
let BUSREQ release each wait. I never got around to implementing that in the
firmware.

Through Rev 4, the AVR had no way to read WAIT. In Rev 5 I connected the bus
WAIT line to an AVR pin so the firmware could see when it was asserted or
released. A direct pin read is fast enough to repeat in the run loop. The AVR
could now watch for the circuit to hold the Z80 for a port selected by J4,
which let me choose a narrower range and leave the other ports to other
devices. The same AVR pin also sees wait states asserted by other boards, since
WAIT is shared. Rev 6 kept that circuit.

- [Rev 3 project log and IORQ wiring changes]
- [Rev 4 project log and external-clock debugging plans]
- [J4 jumper settings]

## Halting

I used a diode to isolate the Z80's HALT output from the Halt button. Either
can pull the monitor's HALT input low, and an internal pull-up keeps the input
high when both are idle. When halt detection is enabled, executing a HALT
instruction or pressing the button stops the Z80's clock and returns control to
the monitor.

The AVR read HALT directly on Rev 1 and Rev 2. When I moved HALT to the I/O
expander in Rev 3, the AVR had to poll that input over SPI. I added IOXINT in
Rev 5 so the AVR could check a local pin each time through the run loop. The
expander asserts IOXINT when it detects HALT or RESET, depending on the
monitor's halt settings. The firmware for Rev 5 and Rev 6 reads the expander
over SPI when IOXINT is asserted to find out which input triggered it.

## SPI Bus

I brought the SPI signals out to the user pins on the RCBus so the AVR could
act as a bridge between additional peripherals and the Z80. USER1 through USER6
carry SCK, MISO, MOSI, IOXCS, AUXCS1, and AUXCS2, in that order. One half of
the 74HCT139 decodes the I/O address range for J4. The other half lets the AVR
select the SD card, the I/O expanders, or either auxiliary device with two
output pins. The MCP23S17 on z80ctrl is wired for address 0. When hardware
addressing is enabled, up to seven more expanders can share IOXCS as long as
each has a different address.

I originally left AUXCS1 and AUXCS2 available for expansion. The I/O expander
board uses AUXCS1 for its RTC and AUXCS2 for the SPI device headers. Since
AUXCS2 is active at idle, the firmware [reserves populated selects] before SD
initialization. The later CPU/RAM/RTC companion board also uses AUXCS1 for its
RTC, so only one clock chip can be fitted when both boards are in the same
system.

On the early boards, a powered serial adapter could supply enough current
through the AVR's protection diodes to keep the SD card partly powered after
the backplane was turned off. In Rev 3 I wired the Pololu breakout's regulator
enable pin to the I/O expander so the firmware could cycle power to the card. I
also added a footprint for the Adafruit breakout, which has no regulator enable
pin. I dropped the SD enable signal in Rev 5. In Rev 6 I added series resistors
to all four serial lines to limit the backfeed current so the card could reset
when the backplane was turned off.

## Schematics and board notes

- [Rev 3 KiCad schematic]
- [Rev 4 schematic]
- [Rev 5 KiCad schematic]
- [Rev 6 schematic]
- [Known classic board issues]

[Ben Ryves’s Z80 and ATmega644P computer]: https://benryves.com/journal/3662496
[Steve Smith’s ZAViouR board]:
  https://hackaday.io/project/7354-zaviour-board-avrz80-hybrid
[James R. Strickland’s Junk Box Arduino]:
  https://link.springer.com/book/10.1007/978-1-4842-1425-1
[Just4Fun’s four-chip Z80 breadboard computer]:
https://hackaday.io/project/19000-a-4-4ics-z80-homemade-computer-on-breadboard
[Rev 3 project log and IORQ wiring changes]:
  ../blog/2018-05-30-another-board-revision.md#two-way-iorq
[Rev 4 project log and external-clock debugging plans]:
  ../blog/2018-12-05-rev4-complete.md
[J4 jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[reserves populated selects]: io-expander.md#reserve-populated-spi-headers
[Rev 3 KiCad schematic]:
https://github.com/jblang/z80ctrl/blob/e8d1801c84eab857f697c6b7877866e3a1432b85/hardware/z80ctrl.sch
[Rev 4 schematic]: ../../hardware/classic/z80ctrl_schematic_REV4.pdf
[Rev 5 KiCad schematic]:
https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.sch
[Rev 6 schematic]: ../../hardware/classic/z80ctrl_schematic_REV6.pdf
[Known classic board issues]: known-issues.md
