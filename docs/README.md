# z80ctrl documentation

This directory contains the guides and reference material for z80ctrl.
The links are grouped by task, from assembling the hardware and
installing firmware to running Z80 programs and writing your own. If
you’re putting together your first system, the Getting started guide
will help you choose the hardware and find the assembly instructions
for your board revision.

- [What you can do with z80ctrl](overview.md)

## Assemble a board

- [Getting started](hardware/getting-started.md)
- [CPU, RAM, and RTC companion board assembly](hardware/cpu-ram-rtc.md)
- [SPI I/O expander board assembly](hardware/io-expander.md)

## Install the firmware

- [Firmware installation](guides/firmware-installation.md)

## Use the board

- [First program from the monitor](guides/monitor.md#run-your-first-program)
- [Monitor user guide](guides/monitor.md)
- [Monitor command reference](reference/monitor-commands.md)
- [Run CP/M programs directly from the SD card](guides/cpm-on-fat.md)
- [SIMH and Altair disk images](guides/simh-disk-images.md)
- [RomWBW boot and CP/M disk selection](guides/romwbw.md)
- [SD card file access through CP/NET](guides/cpnet.md)
- [Native z80ctrl programming](guides/native-programming.md)
- [Guest assembly library reference](reference/guest-assembly.md)
- [DMA and byte-I/O reference](reference/dma-and-byte-io.md)

## Look up hardware details

- [Original breadboard prototype](hardware/breadboard.md)
- [Next-generation board design](hardware/nextgen-design.md)
- [Classic board design notes](hardware/classic-design.md)
- [Classic z80ctrl jumper reference](reference/classic-jumpers.md)
- [Known issues for classic revisions](hardware/known-issues.md)

## Work on the firmware

- [Developer guide](guides/developer.md)
- [AVR driver interfaces](../firmware/lib/avr/README.md)
- [Repository instructions for coding agents](../AGENTS.md)
