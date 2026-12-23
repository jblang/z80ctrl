# USBasp bootloader programming

**Open · 2026-12-17.** Program the bootloader on a factory-new ATmega1284P with
a USBasp, then upload the monitor over UART0. Only a dry run has been done.

1. Check the [J3 wiring table] against the board and programmer before
   connecting power, if the programmer has a 10-pin connector.
2. Follow the [first-time installation procedure], which uses the
   `classic-bootloader` environment in [avr.ini].
3. Upload the stock Rev 6 monitor over UART0 and check the startup banner.
4. Record the firmware revision, AVRDUDE output and result.

The [installation review] checked the fuses and upload command.

[avr.ini]: ../../../../firmware/avr.ini
[first-time installation procedure]: ../../../guides/firmware-installation.md#first-time-bootloader-programming
[installation review]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#hardware-and-installation
[J3 wiring table]: ../../../guides/firmware-installation.md#wire-a-10-pin-usbasp-to-j3
