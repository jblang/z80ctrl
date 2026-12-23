# Front panel

**Open · 2026-12-23.** This is a layout proposal. No circuit has been built or
tested.

**Next.** Decide whether R/D is a button or a maintained switch and where the
four serial LEDs go. Then count the I/O expander pins.

## Original plan

Build a front panel like the Altair 8800's for a z80ctrl system on the RCBus.
Use low-cost parts, including Tayda switches and buttons, and fit it on a small
[Tayda project box].

Buffered bus signals drive the LEDs directly. z80ctrl reads the switches and
buttons through its I/O expander card. The [z80blinken schematic] and [PCB
render][z80blinken PCB render] show a separate board that displays the bus on
LEDs.

## Steps

1. Settle the R/D control. The layout shows a button, but it was described as a
   run/debug switch. Find room for the serial LEDs or leave them off the first
   prototype.
2. Assign expander pins to the eight data switches and twelve other controls.
   Direct wiring needs at least two 16-bit expanders. Allow for [reserved SPI
   selects] and keep the onboard expander private.
3. Prototype debouncing and STEP with the [monitor debugger]. One press must
   step once, even when held.
4. Check the buffered bus display separately before laying out a board.

## Layout

`L` is an LED, `S` a toggle switch and `B` a button.

```text
--------------------------------------------
 S    S    S    S    S    S    S    S
 7    6    5    4    3    2    1    0
 L    L    L    L    L    L    L    L    B
A15  A14  A13  A12  A11  A10  A9   A8   DAH
 L    L    L    L    L    L    L    L    B
A7   A6   A5   A4   A3   A2   A1   A0   DAL
 L    L    L    L    L    L    L    L    B
D7   D6   D5   D4   D3   D2   D1   D0   DD
 L    L    L    L    L    L    L         B
BR   BA   WAIT HALT RST  INT  NMI       INC
 L    L    L    L    L    L              B
MEM  IO   M1   RFSH RD   WR             DEC
 B    L    B         B    B    B    B    B
CLK- CLK  CLK+      R/D  RST  BRK CONT STEP
-------------------------------------------
```

### LEDs

| Label | Signal |
| --- | --- |
| A0–A15, D0–D7 | Address and data buses |
| CLK | Clock |
| BR, BA | Bus request and acknowledge |
| WAIT, HALT, RST, INT, NMI | Wait, halt, reset and the two interrupts |
| MEM, IO | Memory and I/O requests |
| M1, RFSH | Opcode fetch or interrupt acknowledge, and refresh |
| RD, WR | Read and write |
| TX1, RX1, TX2, RX2 | Serial activity. These aren't in the layout yet. |

### Controls

| Label | Action |
| --- | --- |
| 0–7 | Value to put on the address or data bus |
| DAH, DAL | Set the high or low address byte |
| DD | Write the data to memory |
| INC, DEC | Move to the next or previous address |
| CLK−, CLK+ | Slow down or speed up the clock |
| R/D | Choose run or debug |
| RST | Reset and jump to the current address |
| BRK | Set a breakpoint at the current address |
| CONT | Continue to a breakpoint |
| STEP | Step one instruction |

[monitor debugger]: ../../../guides/monitor.md#debugging
[reserved SPI selects]: ../../../hardware/io-expander.md#reserve-populated-spi-headers
[Tayda project box]: https://www.taydaelectronics.com/project-plastic-box-04.html
[z80blinken PCB render]: ../../../../hardware/z80blinken/z80blinken-front.png
[z80blinken schematic]: ../../../../hardware/z80blinken/z80blinken.pdf
