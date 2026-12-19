# Completed plans

Each document preserves the original plan and its outcome, including
implementation decisions and test results. Commands, interfaces and checklists reflect the work
at the time. A completed plan can include experiments that were dropped
or hardware checks that were deferred. See [open plans](../README.md)
for remaining work and the [developer guide](../../README.md) for current procedures.

## Firmware

| Plan | Outcome |
| --- | --- |
| [Firmware code review](firmware/firmware-code-review.md) | Findings, fixes and Rev 6 verification |
| [Firmware refactoring](firmware/firmware-refactoring.md) | Shared monitor command definitions and helpers |
| [RomWBW reset bank on Rev 6](firmware/romwbw-boot-hang.md) | Selecting the bank before the first opcode fetch fixed the silent launch. All 28 launches reached the menu. |
| [Firmware feature flags](firmware/firmware-feature-flags.md) | Added monitor, disk and CP/M switches. Recorded linked Rev 6 sizes and verified both CP/M 3 modes in emulation. |
| [IORQ and bus transfers](firmware/iorq-optimization.md) | Cut `/WAIT` polling to 11 AVR cycles, streamlined dispatch and short writes, bypassed external PROGMEM tables, and gated timer IRQs (`59975d0`, `8631492`, `FEAT_TIMER_IRQ=0`): −166 B flash, −4 B SRAM, −7.1% Altair `PIP`, −5.8% `simh`, 5–6-cycle external port dispatch. |
| [Disk I/O optimization](firmware/disk-io-optimization.md) | Restored `10 MHz` SPI and streamlined MCP23S17 (`7c3f622`), tightened page loops (`4f7bf1d`), added repeated-mount/standalone/`--apps` benchmarks (`efad9d5`), cached warm record slots (`0e51361`) and extended fast-seek CLMT to floppy images (`e469503`): +588 B flash, +24 B SRAM vs `8631492`, −15.5% `check_simh`, −24.7% Altair `PIP`, −11% to −12% record reads, −0.483 s `--apps`. |
| [Z80 disassembler review](firmware/disassembler-review.md) | Correct indexed decoding and debugger instruction boundaries |
| [Disassembler size and performance](firmware/disassembler-size.md) | Saved 1,722 bytes of Rev 6 flash relative to the corrected decoder |
| [Disassembler and file service stack](firmware/disassembler-and-file-service-measurements.md) | Stock-adjusted Rev 6 peak stack stayed at 755 B for disassembly and 1,348 B (1,372 B from `romwbw`) for mapped `PIP` through close. |
| [ZMODEM receiver stack use](firmware/zmodem-stack-use.md) | Stock-adjusted Rev 6 peak stack stayed at 2,903 B on a 65,539-byte dual-window upload (2,907 B canceled) with over 9,370 B of free SRAM gap. |

## Guest software and storage

| Plan | Outcome |
| --- | --- |
| [FatFs upgrade](guest-software-and-storage/fatfs-upgrade.md) | R0.16 patch 2 retained fast seek and retry handling. Both PIP copy pairs stayed within 0.4% of the previous times on regular firmware. |
| [RomWBW drivers, DMA and CP/NET](guest-software-and-storage/romwbw-cpnet.md) | Implementation and Rev 6 acceptance runs |
| [CP/M FAT directory enhancements](guest-software-and-storage/zsdos-cpnet-fat.md) | ZSDOS integration, file dates and application tests |
| [RomWBW FAT drives](guest-software-and-storage/romwbw-fat-drives.md) | Shared BDOS requests and stock CP/NET drive mapping |
| [Guest files and disk discovery](guest-software-and-storage/guest-files-and-disk-discovery.md) | Verified `ED.COM` persistence, CP/M 2.2 `CPNETSTS` and read-only `HD7`-to-`HD5` slot discovery on Rev 6 with DTR resets and ZMODEM readback. |

## Builds, tests and documentation

| Plan | Outcome |
| --- | --- |
| [Host test harness](builds-tests-and-documentation/test-harness.md) | Automated monitor, guest and RomWBW integration tests |
| [Interactive host console and debugger](builds-tests-and-documentation/interactive-host-console-and-debugger.md) | Booted both CP/M versions in one Linux session. Verified first-fetch breakpoints, stepping and I/O traces on the host and stock Rev 6. |
| [macOS host checks](builds-tests-and-documentation/macos-host-checks.md) | Fixed macOS PTY handling (`f56fee1`, `ae2bccc`, `0e1f745`) and passed local `check`, `integration`, packaged `integration-all`, and a live interactive console check on macOS. |
| [Guest service board tests](builds-tests-and-documentation/guest-service-board-tests.md) | Both RomWBW slices passed 130-record copies and warm boots on the replacement disk. Hardware Validation replaced the routine checklist. |
| [Automated Rev 6 validation](builds-tests-and-documentation/automated-rev6-validation.md) | Ten smoke tests passed in 64–68 seconds each, including timed CP/NET copies, ZMODEM readback and cleanup. Card backups were verified separately. |
| [PlatformIO migration](builds-tests-and-documentation/platformio-build.md) | One build system for firmware, guest programs and host tests |
| [Documentation overhaul](builds-tests-and-documentation/documentation-overhaul.md) | Wiki import, task guides and reference material |
| [Task plan workflow](builds-tests-and-documentation/task-plan-workflow.md) | Added guidelines for starting, updating and archiving a plan and applied them to this example. |
| [Blog publishing workflow](builds-tests-and-documentation/blog-publishing.md) | Documented draft visibility, publication and automatic deployment. |
| [Firmware Doxygen reference](builds-tests-and-documentation/doxygen.md) | Generated API documentation and configuration audits |
