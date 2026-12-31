# Classic board design notes

Several other people had the idea to combine an AVR with a Z80 before me. I
took inspiration from their projects and designed my own circuit and firmware
to bring together the features I wanted in one board.

- [Ben Ryves’s Z80 and ATmega644P computer]
- [Steve Smith’s ZAViouR board]
- [James R. Strickland’s Junk Box Arduino]
- [Just4Fun’s four-chip Z80 breadboard computer]

## Z80 Bus Interface

The ATmega1284P lacks enough pins for every Z80 line, so it pairs direct AVR
ports with an MCP23S17 SPI I/O expander and a 74HCT139 decoder. On Rev 6,
latency-sensitive lines connect directly to the AVR while A8–A15 and slower
control signals sit on the expander. During sequential DMA transfers, the high
address byte changes only at 256-byte boundaries, so SPI overhead is small;
`/INT` and `/NMI` share the expander and carry some extra latency.

| IC / Port | Signals | Role |
| --- | --- | --- |
| ATmega1284P `PA0–PA7` (`U2`) | `A0–A7` | Low address byte (direct) |
| ATmega1284P `PC0–PC7` (`U2`) | `D0–D7` | Data bus (direct) |
| ATmega1284P `PB0–PB2` (`U2`) | `/BUSREQ`, `/WAIT`, `IOXINT` | Bus handoff, wait sense, and expander IRQ |
| ATmega1284P `PD4–PD7` (`U2`) | `/RD`, `/WR`, `CLK`, `/BUSACK` | Read/write strobes, Z80 clock, and bus acknowledge |
| MCP23S17 `GPB0–GPB7` (`U4`) | `A8–A15` | High address byte (addr 0 via `/IOXCS`) |
| MCP23S17 `GPA0–GPA7` (`U4`) | `/M1`, `/RESET`, `/INT`, `/IORQ`, `/NMI`, `/HALT`, `/MREQ`, `MWAIT` | Slower control lines, memory-wait enable, and `INTA` → `IOXINT` |
| 74HCT139 `U1B` | `A6–A7` + `/IORQ` → `J4` (`00h–3Fh` … `C0h–FFh`, plus none/all) | Decodes active I/O wait quadrant |
| 74HCT00 (`U3`) + `D3` (`1N4148`) | `J4`, `/MREQ` + `MWAIT`, `/BUSREQ` → `/WAIT` | Combines I/O and memory waits; `/BUSREQ` releases both; `D3` isolates shared `/WAIT` |

The remaining AVR pins carry the [SPI bus] (`PB3–PB7`) and [serial ports]
(`PD0–PD3`).

Earlier revisions reached this layout over three steps:

- **Rev 1 and Rev 2.** `/MREQ`, `/BUSREQ` and `/BUSACK` sat on the expander,
  with `/M1` and `/HALT` on the AVR. Expander overhead on `/BUSREQ` slowed
  I/O handoffs significantly.
- **Rev 3 and Rev 4.** `/BUSREQ`, `/BUSACK` and `/MREQ` moved to the AVR,
  and `/M1` and `/HALT` moved to the expander. `/BUSREQ` shares `PB0`, which
  the bootloader drives to blink an LED; both the Z80 and the wait circuit
  treat it as an input.
- **Rev 5 and Rev 6.** `/IORQ` and `/MREQ` moved to the expander, freeing
  `PB1` for `/WAIT` and `PB2` for `IOXINT` (the expander's `INTA` output).
  This swapped `GPA` and `GPB` (`GPB` for `A8–A15`, `GPA` for control) and
  displaced `/RFSH`, `SDEN`, and `/SDCD` (card detect). The monitor detects
  refresh cycles when `/MREQ` is low with `/RD` and `/WR` inactive, and Rev 6
  handles SD backfeed separately.

## Clock Generation

The AVR uses a hardware timer to generate the Z80 clock. With a 20 MHz AVR
clock, the normal Z80 clock runs at 10 MHz. The monitor's `clkdiv` command can
slow it down for time-sensitive software. When debugging, the firmware
generates the clock pulses itself so it can check the bus between pulses.
Reading the bus and printing a trace take time, so the Z80 runs more slowly
during tracing.

In Rev 4 I added jumper `J9` to let the AVR clock pin drive the memory wait
circuit when the Z80 had an external clock. When z80ctrl supplies the clock,
`J9` connects the AVR pin to the Z80 clock as before. Rev 5 and Rev 6
removed `J9` once `MWAIT` moved to expander pin `GPA7`.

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

| Revision | Wait circuit | Wait release | `MWAIT` | AVR senses | Usable `J4` range |
| --- | --- | --- | --- | --- | --- |
| Rev 1–2 | `74HCT74` flip-flop | Separate AVR reset pin | None | `J4`-decoded `/IORQ` | Any quadrant |
| Rev 3 | `74HCT74` flip-flop | `/BUSREQ` resets flip-flop | None | Raw bus `/IORQ` (enables AVR master I/O) | All (`00h–FFh`) only |
| Rev 4 | `74HCT02` (4 NOR gates) + `D3` diode | `/BUSREQ` releases I/O wait only | Active-low on `PD6` via `J9` (unimplemented) | Raw bus `/IORQ` | All (`00h–FFh`) only |
| Rev 5–6 | `74HCT00` (4 NAND gates) + `D3` diode | `/BUSREQ` on final gate releases both | Active-high on `GPA7` (unimplemented) | Direct `/WAIT` on `PB1` | Any quadrant |

Connecting `/IORQ` directly to the bus in Rev 3 let the AVR act as bus master
for sound and video cards, while using `/BUSREQ` to reset the flip-flop freed
the old reset pin. However, because `J4` still chose which cycles paused the
Z80, the AVR on Rev 3 and Rev 4 could observe unwaited I/O requests and
contend with the Z80—forcing `J4` to `00h–FFh`.

Rev 4 added the `D3` diode so other boards could share `/WAIT`, and introduced
`MWAIT` (with `J9` and a pull-up) for external-clock debugging. Rev 5 moved
`MWAIT` to `GPA7`, routed `/BUSREQ` to the final NAND gate so it could release
both wait types, and wired `/WAIT` directly to `PB1` so the run loop could
sense wait states (including those from other boards) and restore narrower
`J4` ranges. Both `MWAIT` modes remain unimplemented in firmware.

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

SPI signals route to RCBus `USER1–USER6` so the AVR can bridge external
peripherals, while `74HCT139` half `U1A` decodes four chip selects from
`PB3–PB4` (`SPIA0–1`):

| Signal | Source / `U1A` (`SPIA1:0`) | RCBus pin | Used by |
| --- | --- | --- | --- |
| `SCK`, `MISO`, `MOSI` | AVR `PB7`, `PB6`, `PB5` | `USER1–3` | Shared SPI bus |
| `/IOXCS` | `00` | `USER4` | Onboard MCP23S17 (addr 0) plus up to 7 external expanders (addr 1–7) |
| `/SDCS` | `01` | *(onboard)* | SD card breakout (`J7`) |
| `/AUXCS1` | `10` | `USER5` | RTC on I/O expander (`DS1306+`) **or** CPU/RAM/RTC board (`DS1302+`); fit only one |
| `/AUXCS2` | `11` | `USER6` | Active at idle; gates `SPI1–4` on I/O expander ([reserve populated selects][reserves populated selects] before SD init) |

On the early boards, a powered serial adapter could supply enough current
through the AVR's protection diodes to keep the SD card partly powered after
the backplane was turned off. In Rev 3 I wired the Pololu breakout's regulator
enable pin to the I/O expander so the firmware could cycle power to the card. I
also added a footprint for the Adafruit breakout, which has no regulator enable
pin. I dropped the SD enable signal in Rev 5. In Rev 6 I added `1 kΩ` series
resistors (`R3–R6`) to all four serial lines to limit the backfeed current so
the card could reset when the backplane was turned off.

## Serial Ports

AVR `PD0–PD3` carry `RX`/`TX` (UART0) and `RX2`/`TX2` (UART1). On Rev 6 they
reach the onboard serial header (`J5`) through `1 kΩ` series resistors
(`R3–R6`) to limit backfeed current, and [J6] can optionally bridge them to the
RCBus backplane serial lines on Rev 5 and Rev 6 (`J6` also carries the
bench-power `VCC` link and the `AVRRST` → `D15` reset link).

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
[J6]: ../reference/classic-jumpers.md#j6-power-serial-and-reset-links-on-rev-5-and-rev-6
[SPI bus]: #spi-bus
[serial ports]: #serial-ports
[reserves populated selects]: io-expander.md#reserve-populated-spi-headers
[Rev 3 KiCad schematic]:
https://github.com/jblang/z80ctrl/blob/e8d1801c84eab857f697c6b7877866e3a1432b85/hardware/z80ctrl.sch
[Rev 4 schematic]: ../../hardware/rev4/z80ctrl_schematic_REV4.pdf
[Rev 5 KiCad schematic]:
https://github.com/jblang/z80ctrl/blob/e99314025e2c7656c6d2d48baf104601556d0d9d/hardware/z80ctrl.sch
[Rev 6 schematic]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Known classic board issues]: known-issues.md
