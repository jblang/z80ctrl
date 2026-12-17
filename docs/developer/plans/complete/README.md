# Completed plans

Each document preserves the original plan and its outcome, including
implementation decisions and test results. Commands, interfaces and checklists reflect the work
at the time. A completed plan can include experiments that were dropped
or hardware checks that were deferred. See [open plans](../README.md)
for remaining work and the [developer guide](../../README.md) for current procedures.

## Firmware

| Plan | Outcome |
| --- | --- |
| [Firmware code review](firmware-code-review.md) | Findings, fixes and Rev 6 verification |
| [Firmware refactoring](firmware-refactoring.md) | Shared monitor command definitions and helpers |
| [RomWBW reset bank on Rev 6](romwbw-boot-hang.md) | Selecting the bank before the first opcode fetch fixed the silent launch. All 28 launches reached the menu. |
| [Firmware feature flags](firmware-feature-flags.md) | Added monitor, disk and CP/M switches. Recorded linked Rev 6 sizes and verified both CP/M 3 modes in emulation. |
| [Z80 disassembler review](disassembler-review.md) | Correct indexed decoding and debugger instruction boundaries |
| [Disassembler size and performance](disassembler-size.md) | Saved 1,722 bytes of Rev 6 flash relative to the corrected decoder |

## Guest software and storage

| Plan | Outcome |
| --- | --- |
| [FatFs upgrade](fatfs-upgrade.md) | R0.16 patch 2 retained fast seek and retry handling. Both PIP copy pairs stayed within 0.4% of the previous times on regular firmware. |
| [RomWBW drivers, DMA and CP/NET](romwbw-cpnet.md) | Implementation and Rev 6 acceptance runs |
| [CP/M FAT directory enhancements](zsdos-cpnet-fat.md) | ZSDOS integration, file dates and application tests |
| [RomWBW FAT drives](romwbw-fat-drives.md) | Shared BDOS requests and stock CP/NET drive mapping |

## Builds, tests and documentation

| Plan | Outcome |
| --- | --- |
| [Host test harness](test-harness.md) | Automated monitor, guest and RomWBW integration tests |
| [Interactive host console and debugger](interactive-host-console-and-debugger.md) | Booted both CP/M versions in one Linux session. Verified first-fetch breakpoints, stepping and I/O traces on the host and stock Rev 6. |
| [Automated Rev 6 validation](automated-rev6-validation.md) | Ten smoke tests passed in 64–68 seconds each, including timed CP/NET copies, ZMODEM readback and cleanup. Card backups were verified separately. |
| [PlatformIO migration](platformio-build.md) | One build system for firmware, guest programs and host tests |
| [Documentation overhaul](documentation-overhaul.md) | Wiki import, task guides and reference material |
| [Task plan workflow](task-plan-workflow.md) | Added guidelines for starting, updating and archiving a plan and applied them to this example. |
| [Blog publishing workflow](blog-publishing.md) | Documented draft visibility, publication and automatic deployment. |
| [Firmware Doxygen reference](doxygen.md) | Generated API documentation and configuration audits |
