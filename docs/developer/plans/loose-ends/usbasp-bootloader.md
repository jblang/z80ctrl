# USBasp bootloader programming

**Open · 2026-12-17.** On a factory-new ATmega1284P, verify
`[env:classic-bootloader]` with a USBasp programmer, upload the monitor over
UART0 and record the firmware revision, AVRDUDE output and result.

The [installation review] checked the `[env:classic-bootloader]` fuses and
upload command in [avr.ini] with a dry run. Follow the
[first-time installation procedure], then upload the stock Rev 6 monitor
over UART0 and check the startup banner.

If the programmer has a 10-pin connector, check the
[J3 wiring table] against the board and programmer before connecting power.

[installation review]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#hardware-and-installation
[avr.ini]: ../../../../firmware/avr.ini
[first-time installation procedure]: ../../../guides/firmware-installation.md#first-time-bootloader-programming
[J3 wiring table]: ../../../guides/firmware-installation.md#wire-a-10-pin-usbasp-to-j3
