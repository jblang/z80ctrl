# Completed plans

These plans record why z80ctrl works the way it does. Each one has the
decisions, lessons and evidence from work that is finished, including
experiments that were dropped. Most link to a longer original.

Commands, file names and sizes are from the time of the work. See the
[developer guide] for current procedures and [open plans] for what remains.

## Firmware

| Plan | Result |
| --- | --- |
| [Firmware code review](firmware/firmware-code-review.md) | Fixed nine groups of defects and added host regression tests. |
| [Firmware refactoring](firmware/firmware-refactoring.md) | Generated the monitor's command tables from one list at no cost in flash. |
| [RomWBW reset bank on Rev 6](firmware/romwbw-boot-hang.md) | Fixed silent launches by selecting the RAM bank before the first opcode fetch. |
| [Firmware feature flags](firmware/firmware-feature-flags.md) | Let builders leave out monitor tools, disk controllers and CP/M services. |
| [Z80 disassembler review](firmware/disassembler-review.md) | Corrected indexed decoding and the debugger's instruction boundaries. |
| [Disassembler size and performance](firmware/disassembler-size.md) | Cut the corrected decoder by 1,722 bytes of flash. |
| [Disassembler and file service stack](firmware/disassembler-and-file-service-measurements.md) | Measured peak stack use. More than 10,900 bytes of SRAM stay free. |
| [ZMODEM receiver stack use](firmware/zmodem-stack-use.md) | Measured a peak of 2,907 bytes, with the stack never reaching the heap. |
| [Debugger optimization](firmware/debugger-optimization.md) | Ran code between breakpoints about four times faster. |
| [IORQ and bus transfers](firmware/iorq-optimization.md) | Sped up port dispatch and short memory transfers. Added memory card and J4 detection. |
| [Disk I/O optimization](firmware/disk-io-optimization.md) | Halved the time of two RomWBW copies on slice 3. |
| [Code size optimization](firmware/code-size-optimization.md) | Saved 1,856 bytes of flash and 38 of static SRAM. |
| [AVR compiler and linker flags](firmware/avr-compiler-flags.md) | Kept the existing flags after a full comparison. |
| [Firmware optimization](firmware/firmware-optimization.md) | Overview of the five plans above. CP/M copy times fell by 15 to 57%. |
| [SIMH pseudo-device](firmware/simh-pseudo-device.md) | Ran AltairZ80 CP/M 2.2 and CP/M 3 disks with their original file utilities. |
| [Control interface](firmware/control-interface.md) | Replaced the three-port mailbox with CTRL/DATA (05h/06h), Revision 2 native services, SIMH cleanup, and the 12-slot A–H/I–L disk model. |
| [Monitor enhancements](firmware/monitor-enhancements.md) | Added FatFs file/volume commands, `Z:` SD volume mapping, `Z:<path>>` prompt, `help [command]`, `.Z8C`/`.SUB`/`.BAT` scripts, and five feature flags; Rev 4 board smoke/monitor tests passed (`102,074 B` `rev6` / `101,380 B` `rev4`). |
| [DMA trials](firmware/control-interface.md#completed-dma-trials) | Kept the stock mailbox. The control interface plan has the lessons. |

## Guest software and storage

| Plan | Result |
| --- | --- |
| [RomWBW drivers, DMA and CP/NET](guest-software-and-storage/romwbw-cpnet.md) | Booted RomWBW from the SD card and shared FAT directories with CP/M. |
| [CP/M FAT directory enhancements](guest-software-and-storage/zsdos-cpnet-fat.md) | Moved standalone CP/M programs to ZSDOS, with a search path and file dates. |
| [RomWBW FAT drives](guest-software-and-storage/romwbw-fat-drives.md) | Used one BDOS service for ZSDOS and CP/NET, with stock drive mapping. |
| [FatFs upgrade](guest-software-and-storage/fatfs-upgrade.md) | Moved to R0.16 patch 2. Regular copy times stayed within 0.4%. |
| [Guest files and disk discovery](guest-software-and-storage/guest-files-and-disk-discovery.md) | Checked an editor's save, CP/NET status and a renamed read-only disk on Rev 6. |
| [Disable RomWBW RTCIO writes](guest-software-and-storage/romwbw-rtcio-disable.md) | Upstream RomWBW `f42b20f` added `RTCIOENABLE`; both z80ctrl configs dropped the `RTCIO .SET $FC` workaround (`860bd9e`, `53c66fc`). |

## Builds, tests and documentation

| Plan | Result |
| --- | --- |
| [Host test harness](builds-tests-and-documentation/test-harness.md) | Automated monitor, guest and RomWBW tests on the build machine. |
| [Interactive host console and debugger](builds-tests-and-documentation/interactive-host-console-and-debugger.md) | Booted both CP/M versions in a terminal and matched the board's debugger stops. |
| [macOS host checks](builds-tests-and-documentation/macos-host-checks.md) | Fixed pseudoterminal handling so the host tests pass on macOS. |
| [Guest service board tests](builds-tests-and-documentation/guest-service-board-tests.md) | Copied files both ways on both RomWBW slices through the shared BDOS service. |
| [Automated Rev 6 validation](builds-tests-and-documentation/automated-rev6-validation.md) | Replaced the manual board checklist with a smoke test that took about a minute. |
| [PlatformIO migration](builds-tests-and-documentation/platformio-build.md) | Brought firmware, guest programs and host tests into one build system. |
| [Documentation overhaul](builds-tests-and-documentation/documentation-overhaul.md) | Turned the wiki into guides and references organized by task. |
| [Task plan workflow](builds-tests-and-documentation/task-plan-workflow.md) | Set the first rules for starting, updating and archiving a plan. |
| [Blog publishing workflow](builds-tests-and-documentation/blog-publishing.md) | Documented how a draft becomes a published article. |
| [Firmware Doxygen reference](builds-tests-and-documentation/doxygen.md) | Generated the firmware reference with no documentation warnings. |
| [Mermaid diagrams and prose review](builds-tests-and-documentation/mermaid-diagrams.md) | Audited 14 docs, replaced legacy flowcharts with 13 matched Mermaid diagrams, and updated prose and tables to match current firmware and schematics. |

[developer guide]: ../../README.md
[open plans]: ../README.md
