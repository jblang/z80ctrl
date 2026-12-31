# Classic z80ctrl jumper reference

Check the revision printed on the board before fitting a jumper. Some headers
changed purpose between revisions, even when their reference designators stayed
the same. Switch off the backplane and disconnect any serial adapter that
supplies power before moving a jumper.

## J4 I/O wait address

J4 selects which I/O addresses cause z80ctrl to hold the Z80 in a wait state.
Find the square pad that marks pin 1, then count pairs from that end. Pins 1–2
are the first pair, and pins 11–12 are the pair at the opposite end. Fit one
jumper across the two rows at the selected pair.

| J4 pins | Addresses that cause a wait state | `IOWAIT_RANGE` constant | Revisions |
| --- | --- | --- | --- |
| 1–2 | None | `IOWAIT_NONE` | Rev 1, 2, 5, and 6 |
| 3–4 | `00h–3Fh` | `IOWAIT_00_3F` | Rev 1, 2, 5, and 6 |
| 5–6 | `40h–7Fh` | `IOWAIT_40_7F` | Rev 1, 2, 5, and 6 |
| 7–8 | `80h–BFh` | `IOWAIT_80_BF` | Rev 1, 2, 5, and 6 |
| 9–10 | `C0h–FFh` | `IOWAIT_C0_FF` | Rev 1, 2, 5, and 6 |
| 11–12 | All I/O addresses | `IOWAIT_ALL` | All revisions |

Use **All I/O addresses** for initial setup. On Rev 3 and Rev 4, keep the
jumper there during normal use. Those boards cannot read `/WAIT` and use
`IOWAIT_RANGE` directly. The AVR can see an I/O request even when the Z80 runs
without a wait state; by the time it reads the address bus, the Z80 may have
started the next cycle and contention can occur.

`IOWAIT_RANGE` defaults to `IOWAIT_ALL`. On Rev 5 and Rev 6, the firmware
autodetects J4 at startup (with `CLK` stopped) only when compiled with
`IOWAIT_ALL`, and disables any software peripheral whose ports fall outside the
waited quadrant. It falls back to `IOWAIT_ALL` if `/WAIT` is already low,
`/BUSACK` releases, or an external device drives a non-standard mask. Setting
any narrower `IOWAIT_RANGE` constant at build time disables detection and fixes
the range at compile time.

On Rev 6, a narrower range lets other boards handle their ports without waiting
for z80ctrl. With the default port layout, `00h–3Fh` covers the console,
control block (`05h–06h`, including native RTC, timer, CP/NET and raw block
disk services), and Altair disk ports while disabling `FDh`, `FEh`, and
`msxkey` at `A9h–AAh`. If you override a software port base at build time,
check that it stays inside the waited quadrant.

- [Default I/O port assignments]
- [Boot RomWBW on Rev 6]

## JP1 and JP2 on Rev 1 to Rev 4

| Jumper | Revisions | What the jumper connects |
| --- | --- | --- |
| JP1 | Rev 1 through Rev 4 | SERIAL1 VCC to the board's power rail. |
| JP2 | Rev 1 and Rev 2 | SERIAL2 VCC to the board's power rail. |
| JP2 | Rev 4 only | AVR reset to D15 on the extended bus, so an expansion board wired to D15 can reset with the AVR. |

The serial power jumpers are for standalone bench use. Remove them before
plugging the card into a backplane. On Rev 1, the CTS and VCC pins on both
serial headers are swapped. Leave JP1 and JP2 open and use backplane power with
a standard serial cable.

The back of Rev 3 and Rev 4 boards may still list JP2 as SERIAL2 VCC. Rev 3 has
no JP2 header. On Rev 4, leave JP2 open unless your expansion board needs the
reset signal on D15. Check whether any other board uses that line before
fitting the jumper.

- [Known Rev 1 hardware issues]

## J9 clock and wait selection on Rev 4

J9 connects an AVR pin to either the Z80 clock or the memory wait circuit. For
a system that takes its clock from z80ctrl, put the jumper on pins 1–2, the
square pad and the middle pin. Pins 2–3 are the WAIT position, intended for
setups with an external clock. The Rev 4 firmware expects the CLK position.

## J6 power, serial, and reset links on Rev 5 and Rev 6

Each jumper on J6 connects one signal. Follow the labels beside the header when
fitting a jumper. The TX and RX2 positions changed between Rev 5 and Rev 6.

| J6 label | Rev 5 pins | Rev 6 pins | What the jumper connects |
| --- | --- | --- | --- |
| VCC | 1–2 | 1–2 | Serial adapter power to the board for standalone bench use. |
| RX | 3–4 | 3–4 | Primary serial receive signal to the backplane RX line. |
| TX | 7–8 | 5–6 | Primary serial transmit signal to the backplane TX line. |
| RX2 | 5–6 | 7–8 | Secondary serial receive signal to the backplane RX2 line. |
| TX2 | 9–10 | 9–10 | Secondary serial transmit signal to the backplane TX2 line. |
| RST | 11–12 | 11–12 | AVR reset to D15 on the extended bus, so an expansion board wired to D15 can reset with the AVR. |

- **Power.** Remove the VCC jumper before plugging the card into a backplane.
  For initial setup with backplane power and a serial adapter plugged directly
  into the card, leave all of J6 open.
- **Serial.** For a Wi-Fi or video terminal board, fit the links for the port
  it uses. Leave them open if another UART drives those lines.
- **Reset.** Check which other boards use D15 before fitting the RST link.

## Rev 2 SPI I/O expander jumpers

The MCP23S17 on the main z80ctrl board uses address 0. Give each additional
expander chip a distinct address from 1 through 7. For [SPI headers], give U2
an odd address (1, 3, 5 or 7) by fitting JP1 on pins 1–2. GPIO works at any
external address.

Fit a jumper on each of the three address headers for a chip. With the board
facing you and the bus headers at the bottom, fit the jumper on the upper two
pins (2–3) to set a bit to 0 or the lower two pins (1–2) to set it to 1.

| Address bit | Contribution when set to 1 | U2 header | U3 header |
| --- | ---: | --- | --- |
| A0 | 1 | JP1 | JP4 |
| A1 | 2 | JP2 | JP5 |
| A2 | 4 | JP3 | JP6 |

Add the contributions from the bits set to 1 to get the address of the chip.
The A0 and A1 labels beside U3 are swapped on the Rev 2 silkscreen. The table
follows the traces on the board. Use the JP numbers to find the headers.

| J11 pins | What the jumper connects |
| --- | --- |
| 1–2 (right) | The expanders' reset pins to D15 on the backplane. Use this position when z80ctrl sends its AVR reset signal over D15. |
| 2–3 (left) | The expanders' reset pins to VCC. Use this position for initial setup. |

To send AVR reset over D15 from the main board, fit JP2 on Rev 4 or the RST
link on J6 on Rev 5 and Rev 6. Before using D15 this way, check which other
boards use that pin.

- [I/O expander initial jumper settings]

## Schematics and initial setup

- [Rev 4 schematic]
- [Rev 6 schematic]
- [Initial setup for Rev 3 and Rev 4]
- [Initial setup for Rev 6]

[Default I/O port assignments]: io-ports.md#default-ports
[Boot RomWBW on Rev 6]: ../guides/romwbw.md
[Known Rev 1 hardware issues]: ../hardware/known-issues.md#rev1-board
[SPI headers]: ../hardware/io-expander.md#reserve-populated-spi-headers
[I/O expander initial jumper settings]:
  ../hardware/io-expander.md#initial-jumper-settings
[Rev 4 schematic]: ../../hardware/rev4/z80ctrl_schematic_REV4.pdf
[Rev 6 schematic]: ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Initial setup for Rev 3 and Rev 4]:
  ../hardware/classic-assembly-rev34.md#set-the-jumpers
[Initial setup for Rev 6]: ../hardware/classic-assembly-rev6.md#set-the-jumpers
