# z80ctrl documentation

## Assemble a board

- [Assemble the classic z80ctrl](hardware/classic-assembly.md)
- [Assemble the CPU, RAM, and RTC companion board](hardware/cpu-ram-rtc.md)
- [Assemble and test the SPI I/O expander](hardware/io-expander.md)
- [Reproduce the original breadboard prototype](hardware/breadboard.md)
- [Review the next-generation board design](../hardware/nextgen/README.md)
- [Read the front-panel proposal](hardware/front-panel-proposal.md)

For circuit behavior and workarounds, see the [classic design notes](hardware/classic-design.md)
and [known issues](hardware/known-issues.md).

## Use the board

- [Upload firmware and run your first program](guides/monitor.md#first-boot-on-rev-6)
- [Transfer files and debug a program](guides/monitor.md)
- [Look up a monitor command](reference/monitor-commands.md)
- [Run CP/M programs directly from the SD card](guides/cpm-on-fat.md)
- [Boot an Altair or SIMH disk image](guides/cpm-and-storage.md#boot-an-altair-or-simh-disk)
- [Boot RomWBW and choose a CP/M disk slice](guides/romwbw.md)
- [Read an SD card file from CP/M with CP/NET](guides/cpnet.md)
- [Native z80ctrl programming](guides/native-programming.md)
- [Look up the guest assembly library](../guest/REFERENCE.md)
- [Look up DMA commands and byte-I/O ports](reference/dma-and-byte-io.md)

## Work on the firmware

- [Build, upload, and test the firmware](development/build-and-test.md)
- [Trace monitor commands and Z80 requests through the firmware](development/firmware-architecture.md)
- [Firmware test report](development/firmware-test-report.md)
- [Run the guest test suites](../guest/TESTS.md)
- [Follow repository instructions for coding agents](../AGENTS.md)
- [Track the documentation migration](plans/documentation-overhaul.md)
