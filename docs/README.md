# z80ctrl documentation

## Assemble a board

- [Getting started](hardware/getting-started.md)
- [CPU, RAM, and RTC companion board assembly](hardware/cpu-ram-rtc.md)
- [SPI I/O expander board assembly](hardware/io-expander.md)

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

- [Build, upload, and test the firmware](development/build-and-test.md)
- [Trace monitor commands and Z80 requests through the firmware](development/firmware-architecture.md)
- [Firmware test report](development/firmware-test-report.md)
- [Run the guest test suites](../guest/TESTS.md)
- [Follow repository instructions for coding agents](../AGENTS.md)

## Explore plans

- [Front-panel proposal](plans/front-panel-proposal.md)
- [MWAIT debugging firmware plan](plans/mwait-debugging.md)
- [Firmware refactoring plan](plans/firmware-refactoring.md)
- [Host integration test plan](plans/test-harness.md)
- [Documentation migration plan](plans/documentation-overhaul.md)
