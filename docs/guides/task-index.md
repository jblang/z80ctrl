# Find documentation by task

## Get started

- [See what you can do with z80ctrl].
- [Run your first program at the monitor].

## Assemble a board

### Board selection and design

- [Choose a backplane and boards for a first build].
- [Reuse RC2014 CPU and RAM boards].
- [Trace the classic board circuit].
- [Build the original breadboard prototype].

### Assembly and jumper settings

- [Assemble a classic Rev 6 z80ctrl].
- [Assemble a classic Rev 3 or 4 z80ctrl].
- [Assemble the CPU/RAM/RTC companion board].
- [Assemble the SPI I/O expander].
- [Set the jumpers for your board].
- [Check for known hardware issues].

## Install or upgrade the firmware and SD card

### SD card setup and upgrades

- [Download the Rev 6 package].
- [Copy the runtime, guests, font and AltairZ80 bootstrap to the card].
- [Update an older standalone CP/M runtime].
- [Upgrade RomWBW while keeping the old disk image].

### Firmware options and programming

- [Choose firmware features, including optional X/YMODEM transfers].
- [Select the driver for your RTC].
- [Program the bootloader on a blank AVR].
- [Upload the monitor for Rev 6].
- [Upload the monitor for Rev 3 or 4].

### Serial console and installation troubleshooting

- [Open the serial console].
- [Troubleshoot a firmware upload].
- [Troubleshoot the serial console].
- [Troubleshoot SD card access].

## Use the monitor

### Commands and scripts

- [Look up a monitor command].
- [Write a monitor script].
- [Run a monitor script at startup].

### Files and serial transfers

- [Copy a file].
- [Rename a file].
- [Delete a file].
- [Display a file with `type` or `cat`][files-directories-and-scripts].
- [Stop a listing with Ctrl+C].
- [Send files from Minicom with ZMODEM].
- [Receive files in Minicom with ZMODEM].

### Memory and program loading

- [Load a binary into memory].
- [Inspect the contents of memory].
- [Load banked memory by pasting Intel HEX records].
- [Load a ColecoVision cartridge].

### Debugging

- [Single-step a program].
- [Set a breakpoint].
- [Set a watch].
- [Change the halt key].

### Ports, clocks and peripherals

- [Move a device to another I/O port].
- [Attach an emulated ACIA to a UART or file].
- [Adjust the Z80 clock].
- [Read the RTC from the monitor].
- [Inspect TMS9918A video RAM].
- [Program an SST flash chip].

## Run CP/M software and share files

### Standalone programs on the SD card

- [Run a COM file directly from the SD card].
- [Play a BASIC game in MBASIC].
- [Give a FAT directory a standalone drive letter].
- [Set the utility search path].
- [Preserve file dates with ZSDOS utilities].

### Floppy disk images

- [Boot an AltairZ80 image].
- [Mount a disk image by drive letter].
- [Unmount a disk image].

### RomWBW boot and disk slices

- [Choose the RomWBW ROM for your memory board].
- [Set up numbered disk images].
- [Boot a CP/M slice].

### CP/NET file sharing

- [Export an SD directory through CP/NET].
- [Map a CP/NET drive in CP/M 2.2 or CP/M 3].
- [Make a CP/NET export read-only].
- [Check the length of a file copied through CP/NET].
- [Access shared files from a CP/M user area].
- [Diagnose a missing shared file].

## Program the Z80

### Guest programs and assembly routines

- [Write a native PRG].
- [Assemble the guest programs].
- [Stage an SD card from source].
- [Read a FAT file from assembly].
- [Look up library calls and register conventions].

### Timers and the real-time clock

- [Measure elapsed time].
- [Read the RTC from assembly].
- [Read the RTC from MBASIC].
- [Read the RTC from Turbo Pascal].

### GPIO and SPI on the I/O expander

- [Try GPIO loopback].
- [Reserve SPI chip selects].
- [Read an MCP3008 using SPI DMA].
- [Update an older IOX program].

### DMA requests and the mailbox

- [Probe the DMA interface].
- [Submit a DMA request].
- [Relocate the mailbox].

## Build and test a change

### Firmware and AVR drivers

- [Find the firmware handler and its tests].
- [Look up the AVR driver interfaces].
- [Build Rev 6].
- [Run the host checks].

### Z80 disassembler

- [Find the disassembler interface and opcode map].
- [Compare the monitor output with the assembler listing].
- [Check indexed CB stepping on Rev 6].

### Guest builds and release checks

- [Compare guest binaries with SjASMPlus].
- [Build the RomWBW ROM, disk and CP/NET clients].
- [Test the files in a release ZIP].
- [Verify a guest release].

### Integration tests on the host and Rev 6

- [Test the monitor and guests without a board].
- [Replay a RomWBW boot].
- [Check a change on hardware].
- [Run the guest suites on Rev 6].

## Work on the documentation

- [Check documentation links].
- [Build the documentation site].
- [Preview the site locally].
- [Generate the firmware API reference].
- [Audit documentation for conditional builds].
- [Check the project style guide].
- [Read the instructions for coding agents].

## Follow the project

- [Read the project blog].
- [Find open work].
- [Review the next-generation board design and its WAIT logic].
- [Review the SIMH file-transfer proposal].
- [Review the interactive host console proposal].
- [Look up completed work and measurements].

[See what you can do with z80ctrl]: ../overview.md
[Run your first program at the monitor]: monitor.md#run-your-first-program
[Choose a backplane and boards for a first build]:
  ../hardware/getting-started.md
[Reuse RC2014 CPU and RAM boards]:
  ../hardware/getting-started.md#reusing-rc2014-hardware
[Trace the classic board circuit]: ../hardware/classic-design.md
[Build the original breadboard prototype]: ../hardware/breadboard.md
[Assemble a classic Rev 6 z80ctrl]: ../hardware/classic-assembly-rev6.md
[Assemble a classic Rev 3 or 4 z80ctrl]: ../hardware/classic-assembly-rev34.md
[Assemble the CPU/RAM/RTC companion board]: ../hardware/cpu-ram-rtc.md
[Assemble the SPI I/O expander]: ../hardware/io-expander.md
[Set the jumpers for your board]: ../reference/classic-jumpers.md
[Check for known hardware issues]: ../hardware/known-issues.md
[Download the Rev 6 package]: ../../README.md#latest-development-build
[Copy the runtime, guests, font and AltairZ80 bootstrap to the card]:
  ../../guest/README.md#get-the-guest-binaries
[Update an older standalone CP/M runtime]:
  cpm-on-fat.md#upgrade-an-older-sd-card
[Upgrade RomWBW while keeping the old disk image]:
  romwbw.md#prepare-the-sd-card
[Choose firmware features, including optional X/YMODEM transfers]:
  firmware-installation.md#select-firmware-features
[Select the driver for your RTC]:
  firmware-installation.md#rtc-firmware-selection
[Program the bootloader on a blank AVR]:
  firmware-installation.md#first-time-bootloader-programming
[Upload the monitor for Rev 6]:
  firmware-installation.md#build-and-upload-on-rev-6
[Upload the monitor for Rev 3 or 4]:
  firmware-installation.md#build-and-upload-on-rev-3-and-rev-4
[Open the serial console]: firmware-installation.md#open-the-serial-console
[Troubleshoot a firmware upload]:
  firmware-installation.md#installation-troubleshooting
[Troubleshoot the serial console]:
  firmware-installation.md#installation-troubleshooting
[Troubleshoot SD card access]:
  firmware-installation.md#installation-troubleshooting
[Look up a monitor command]: ../reference/monitor-commands.md
[Write a monitor script]: monitor.md#write-scripts
[Run a monitor script at startup]: monitor.md#write-scripts
[Copy a file]: monitor.md#file-management
[Rename a file]: monitor.md#file-management
[Delete a file]: monitor.md#file-management
[files-directories-and-scripts]:
  ../reference/monitor-commands.md#files-directories-and-scripts
[Stop a listing with Ctrl+C]:
  ../reference/monitor-commands.md#command-lines-and-paths
[Send files from Minicom with ZMODEM]: monitor.md#send-from-minicom-with-zmodem
[Receive files in Minicom with ZMODEM]: monitor.md#send-to-minicom-with-zmodem
[Load a binary into memory]: monitor.md#memory-and-program-loading
[Inspect the contents of memory]: monitor.md#memory-and-program-loading
[Load banked memory by pasting Intel HEX records]:
  ../reference/monitor-commands.md#intel-hex-records
[Load a ColecoVision cartridge]:
  ../reference/monitor-commands.md#execution-and-debugging
[Single-step a program]: monitor.md#debugging
[Set a breakpoint]: monitor.md#debugging
[Set a watch]: monitor.md#debugging
[Change the halt key]: monitor.md#debugging
[Move a device to another I/O port]:
  ../reference/monitor-commands.md#port-assignments
[Attach an emulated ACIA to a UART or file]:
  ../reference/monitor-commands.md#serial-attachments
[Adjust the Z80 clock]: monitor.md#hardware-management
[Read the RTC from the monitor]: monitor.md#hardware-management
[Inspect TMS9918A video RAM]:
  ../reference/monitor-commands.md#optional-video-and-flash
[Program an SST flash chip]:
  ../reference/monitor-commands.md#optional-video-and-flash
[Run a COM file directly from the SD card]:
  cpm-on-fat.md#run-a-standalone-com-program
[Play a BASIC game in MBASIC]: cpm-on-fat.md#basic-games-from-the-sd-card
[Give a FAT directory a standalone drive letter]:
  cpm-on-fat.md#drive-letters-and-fat-directories
[Set the utility search path]: cpm-on-fat.md#find-shared-utilities
[Preserve file dates with ZSDOS utilities]: cpm-on-fat.md#file-dates
[Boot an AltairZ80 image]: altairz80-disk-images.md#boot-an-altairz80-image
[Mount a disk image by drive letter]:
  ../reference/monitor-commands.md#disk-images-and-directory-exports
[Unmount a disk image]:
  ../reference/monitor-commands.md#disk-images-and-directory-exports
[Choose the RomWBW ROM for your memory board]:
  romwbw.md#choose-the-rom-for-your-hardware
[Set up numbered disk images]: romwbw.md#prepare-the-sd-card
[Boot a CP/M slice]: romwbw.md#start-the-rom-and-choose-a-disk-slice
[Export an SD directory through CP/NET]: cpnet.md#export-a-directory
[Map a CP/NET drive in CP/M 2.2 or CP/M 3]: cpnet.md#install-and-map-the-drive
[Make a CP/NET export read-only]: cpnet.md#manage-exports
[Check the length of a file copied through CP/NET]:
  cpnet.md#use-files-and-user-areas
[Access shared files from a CP/M user area]: cpnet.md#use-files-and-user-areas
[Diagnose a missing shared file]: cpnet.md#troubleshooting
[Write a native PRG]: native-programming.md#write-a-first-program
[Assemble the guest programs]: ../../guest/README.md#build-the-guest-software
[Stage an SD card from source]: ../../guest/README.md#stage-an-sd-card
[Read a FAT file from assembly]:
  native-programming.md#reading-a-file-from-the-sd-card
[Look up library calls and register conventions]:
  ../reference/guest-assembly.md
[Measure elapsed time]: native-programming.md#measuring-elapsed-time
[Read the RTC from assembly]: native-programming.md#reading-the-real-time-clock
[Read the RTC from MBASIC]: cpm-on-fat.md#mbasic
[Read the RTC from Turbo Pascal]: cpm-on-fat.md#turbo-pascal
[Try GPIO loopback]: native-programming.md#accessing-the-io-expander
[Reserve SPI chip selects]:
  ../hardware/io-expander.md#reserve-populated-spi-headers
[Read an MCP3008 using SPI DMA]: ../reference/guest-assembly.md#iox-spi
[Update an older IOX program]:
  ../reference/dma-and-byte-io.md#upgrading-iox-programs
[Probe the DMA interface]:
  ../reference/dma-and-byte-io.md#make-a-dma-transaction
[Submit a DMA request]: ../reference/dma-and-byte-io.md#make-a-dma-transaction
[Relocate the mailbox]: ../reference/dma-and-byte-io.md#move-the-mailbox-0x1a
[Find the firmware handler and its tests]:
  ../developer/firmware-architecture.md#handlers-and-matching-tests
[Look up the AVR driver interfaces]: ../../firmware/lib/avr/README.md
[Build Rev 6]: ../developer/firmware-build.md#build-rev-6
[Run the host checks]: ../developer/firmware-build.md#run-the-host-tests
[Find the disassembler interface and opcode map]:
  ../developer/firmware-architecture.md#z80-disassembler
[Compare the monitor output with the assembler listing]:
  ../developer/host-integration.md#check-the-assembler-listing
[Check indexed CB stepping on Rev 6]:
  ../developer/hardware-validation.md#check-indexed-cb-stepping-on-rev-6
[Compare guest binaries with SjASMPlus]:
  ../../guest/README.md#check-compatibility-with-sjasmplus
[Build the RomWBW ROM, disk and CP/NET clients]:
  romwbw.md#build-the-rom-and-disk-image
[Test the files in a release ZIP]:
  ../developer/host-integration.md#test-a-package-before-copying-it-to-a-card
[Verify a guest release]:
  ../developer/ci-and-releases.md#verify-a-guest-release
[Test the monitor and guests without a board]: ../developer/host-integration.md
[Replay a RomWBW boot]: ../developer/host-integration.md#replay-a-boot
[Check a change on hardware]: ../developer/hardware-validation.md
[Run the guest suites on Rev 6]: ../developer/guest-tests.md
[Check documentation links]:
  ../developer/build-docs.md#check-documentation-changes
[Build the documentation site]: ../developer/build-docs.md
[Preview the site locally]: ../developer/build-docs.md
[Generate the firmware API reference]:
  ../developer/build-docs.md#generate-the-firmware-reference
[Audit documentation for conditional builds]:
  ../developer/build-docs.md#audit-conditional-code
[Check the project style guide]: ../developer/style-guide.md
[Read the instructions for coding agents]: ../../AGENTS.md
[Read the project blog]: ../blog/README.md
[Find open work]: ../developer/plans/README.md
[Review the next-generation board design and its WAIT logic]:
  ../developer/plans/nextgen-design.md
[Review the SIMH file-transfer proposal]:
  ../developer/plans/simh-pseudo-device.md
[Review the interactive host console proposal]:
  ../developer/plans/guest-service-integration-testing.md
[Look up completed work and measurements]:
  ../developer/plans/complete/README.md
