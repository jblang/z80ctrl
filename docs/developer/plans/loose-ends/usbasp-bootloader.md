# USBasp bootloader programming

**Open · 2026-12-17.** On a factory-new ATmega1284P, verify
`[env:classic-bootloader]` with a USBasp programmer, upload the monitor over
UART0 and record the firmware revision, AVRDUDE output and result.

The [installation review] checked the `[env:classic-bootloader]` fuses and
upload command in [avr.ini] with a dry run. Follow the
[first-time installation procedure], then upload the stock Rev 6 monitor
over UART0 and check the startup banner.

## Wiring J3 to a non-6-pin USBasp

The z80ctrl ISP header `J3` is a standard 6-pin (2×3) AVR ISP footprint with
pin 1 marked by the square pad (identical across Rev 3, Rev 4 and Rev 6).
Never force a wider ribbon cable onto `J3`. Instead, use a passive
10-to-6-pin AVR ISP adapter or six individual jumper wires (male-to-female
into the ribbon cable socket, or female-to-female directly on the programmer
header).

| Signal | z80ctrl `J3` (2×3) | Standard USBasp (2×5, 10-pin) |
| --- | --- | --- |
| `MISO` | 1 (square pad) | 9 |
| `VCC` | 2 | 2 |
| `SCK` | 3 | 7 |
| `MOSI` | 4 | 1 |
| `RESET` (`/AVRRST`) | 5 | 5 |
| `GND` | 6 | 8 or 10 |

Pins 4 and 6 on Thomas Fischl's USBasp schematic carry optional `TXD`/`RXD`,
not `GND`, so use pin 8 or 10 for ground. If your programmer uses a
non-standard 8-pin header instead of the 10-pin layout, match the six signals
above by the silkscreen labels printed on the programmer PCB rather than pin
numbers. See the [USBasp schematic and pinout] and
[Microchip AN2519 AVR ISP headers] for reference.

[installation review]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#hardware-and-installation
[avr.ini]: ../../../../firmware/avr.ini
[first-time installation procedure]: ../../../guides/firmware-installation.md#first-time-bootloader-programming
[USBasp schematic and pinout]: https://www.fischl.de/usbasp/
[Microchip AN2519 AVR ISP headers]: https://ww1.microchip.com/downloads/en/Appnotes/AN2519-AVR-Microcontroller-Hardware-Design-Considerations-00002519B.pdf
