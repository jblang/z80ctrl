# z80ctrl documentation

For a first build, start with [Hardware selection](hardware/getting-started.md)
to choose your hardware and find the assembly instructions for your board
revision. If you already have a working system, see
[what you can do with z80ctrl](overview.md).

## Assemble a board

- [Classic Rev 6 assembly](hardware/classic-assembly-rev6.md)
- [Classic Rev 3 and Rev 4 assembly](hardware/classic-assembly-rev34.md)
- [CPU, RAM, and RTC companion board assembly](hardware/cpu-ram-rtc.md)
- [SPI I/O expander board assembly](hardware/io-expander.md)

## Install the firmware

- [Firmware installation](guides/firmware-installation.md)

## Use the board

- [First program from the monitor](guides/monitor.md#run-your-first-program)
- [Monitor user guide](guides/monitor.md)
- [Monitor command reference](reference/monitor-commands.md)
- [Run CP/M programs directly from the SD card](guides/cpm-on-fat.md)
- [SIMH and Altair disk images](guides/altairz80-disk-images.md)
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

- [Test the monitor and guest software without a board](guides/host-integration.md)
- [Developer guide](guides/developer.md)
- [Z80 disassembler developer guide](guides/disassembler.md)
- [Disassembler size and performance on Rev 6](reference/disassembler-size.md)
- [AVR driver interfaces](../firmware/lib/avr/README.md)
- [Repository instructions for coding agents](../AGENTS.md)
