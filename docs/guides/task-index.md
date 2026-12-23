# Find documentation by task

## Get started

- [See what you can do with z80ctrl].
- [Run your first program at the monitor].
- [Run z80ctrl on your computer].
- [Look up an unfamiliar term].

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
- [Prepare a new SD card].
- [See what's on the card].
- [Upgrade a card and keep your files].
- [Upgrade a RomWBW disk and keep your CP/M files].
- [Update older monitor scripts].

### Firmware options and programming

- [Choose firmware features, including optional X/YMODEM transfers].
- [Select the driver for your RTC].
- [Build custom firmware].
- [Program the bootloader on a blank AVR].
- [Wire a 10-pin USBasp to J3].
- [Upload the monitor for Rev 6].
- [Upload the monitor for Rev 3 or 4].

### Serial console and installation troubleshooting

- [Open the serial console].
- [Troubleshoot uploads, the serial console or SD card access].

## Use the monitor

### Commands and scripts

- [Look up a monitor command].
- [Find programs and scripts].
- [Write a monitor script].
- [Run a monitor script at startup].

### Files and serial transfers

- [Copy, rename or delete a file].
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

- [Inspect configured and detected I/O peripherals].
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

- [Prepare an SD card to boot RomWBW].
- [Set up numbered disk images].
- [Boot a CP/M slice].
- [Choose an operating system].
- [Look up a boot menu program].

### CP/NET file sharing

- [Export an SD directory through CP/NET].
- [Map a CP/NET drive in CP/M 2.2 or CP/M 3].
- [Copy a file between CP/M and the SD card].
- [Manage writable and read-only exports].

## Program the Z80

### Native programs and assembly routines

- [Write a native PRG].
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
- [Update an older IOX program].

### Native control commands

- [Probe the control interface].
- [Submit a control request].
- [Look up an I/O port].

## Follow the project

- [Read the project blog].
- [Find the code behind a feature].
- [Build and test a change].
- [Measure firmware size and speed].
- [Report a problem or submit a change].
- [Work on the documentation].
- [Find open work].
- [Look up completed work and measurements].

[See what you can do with z80ctrl]: ../overview.md
[Run your first program at the monitor]: monitor.md#run-your-first-program
[Run z80ctrl on your computer]: ../developer/host-monitor.md#start-the-monitor
[Look up an unfamiliar term]: ../reference/glossary.md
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
[Prepare a new SD card]: sd-card.md#prepare-a-new-card
[See what's on the card]: sd-card.md#whats-on-the-card
[Upgrade a card and keep your files]: sd-card.md#upgrade-an-existing-card
[Update older monitor scripts]: sd-card.md#update-older-scripts
[Upgrade a RomWBW disk and keep your CP/M files]:
  sd-card.md#upgrade-a-romwbw-disk
[Choose firmware features, including optional X/YMODEM transfers]:
  custom-firmware.md#select-firmware-features
[Select the driver for your RTC]:
  custom-firmware.md#select-the-rtc-driver
[Build custom firmware]: custom-firmware.md
[Wire a 10-pin USBasp to J3]:
  firmware-installation.md#wire-a-10-pin-usbasp-to-j3
[Program the bootloader on a blank AVR]:
  firmware-installation.md#first-time-bootloader-programming
[Upload the monitor for Rev 6]:
  firmware-installation.md#upload-the-monitor-on-rev-6
[Upload the monitor for Rev 3 or 4]:
  firmware-installation.md#build-and-upload-on-rev-3-and-rev-4
[Open the serial console]: firmware-installation.md#open-the-serial-console
[Troubleshoot uploads, the serial console or SD card access]:
  firmware-installation.md#installation-troubleshooting
[Look up a monitor command]: ../reference/monitor-commands.md
[Find programs and scripts]: monitor.md#find-programs-and-scripts
[Write a monitor script]: monitor.md#write-scripts
[Run a monitor script at startup]: monitor.md#write-scripts
[Copy, rename or delete a file]: monitor.md#file-management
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
[Change the halt key]: monitor.md#stop-signals-and-the-halt-key
[Inspect configured and detected I/O peripherals]:
  ../reference/monitor-commands.md#peripheral-survey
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
[Prepare an SD card to boot RomWBW]: romwbw.md
[Set up numbered disk images]: ../reference/monitor-commands.md#romwbw-disk-images
[Boot a CP/M slice]: romwbw.md#start-the-rom-and-choose-a-disk-slice
[Choose an operating system]: romwbw.md#operating-systems-on-the-prepared-disk
[Look up a boot menu program]: romwbw.md#boot-menu-programs
[Export an SD directory through CP/NET]: cpnet.md#export-a-directory
[Map a CP/NET drive in CP/M 2.2 or CP/M 3]: cpnet.md#start-cpnet-and-map-the-drive
[Copy a file between CP/M and the SD card]: cpnet.md#copy-a-file-in-either-direction
[Manage writable and read-only exports]: cpnet.md#manage-exports
[Write a native PRG]: native-programming.md#write-a-first-program
[Read a FAT file from assembly]:
  native-programming.md#reading-a-file-from-the-sd-card
[Look up library calls and register conventions]:
  ../reference/guest-assembly.md
[Measure elapsed time]: native-programming.md#measuring-elapsed-time
[Read the RTC from assembly]: native-programming.md#reading-the-real-time-clock
[Read the RTC from MBASIC]: basic-and-pascal.md#read-the-clock-in-mbasic
[Read the RTC from Turbo Pascal]: basic-and-pascal.md#read-the-clock-in-turbo-pascal
[Try GPIO loopback]: native-programming.md#accessing-the-io-expander
[Reserve SPI chip selects]: custom-firmware.md#reserve-spi-chip-selects
[Update an older IOX program]:
  ../reference/control-interface.md#io-expander-programs
[Probe the control interface]:
  ../reference/control-interface.md#control-transactions
[Look up an I/O port]: ../reference/io-ports.md
[Submit a control request]: ../reference/control-interface.md#control-transactions
[Read the project blog]: ../blog/README.md
[Find the code behind a feature]: ../developer/README.md#firmware-and-guest-software
[Build and test a change]: ../developer/README.md#build-and-test
[Measure firmware size and speed]: ../developer/measuring-performance.md
[Report a problem or submit a change]: ../../CONTRIBUTING.md
[Work on the documentation]: ../developer/README.md#documentation
[Find open work]: ../developer/plans/README.md
[Look up completed work and measurements]:
  ../developer/plans/complete/README.md
