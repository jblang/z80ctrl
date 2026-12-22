# z80ctrl firmware installation

When you turn on z80ctrl, the program that greets you on the serial console is
called the monitor. It runs on the ATmega1284P, the AVR chip on the z80ctrl
board. You'll use a USB-to-TTL serial adapter twice during installation, first
to send the monitor to the board and then to talk to it. Have a FAT32 SD card
handy for the first startup.

Where you begin depends on the AVR in your board.

- If it's factory-new, [install the bootloader] with an AVR in-system
  programmer (ISP) and a copy of this repository. You only need to do this
  once.
- If it already has the UART0 bootloader, upload the monitor for [Rev 6] or
  [Rev 3 and Rev 4].

## First-time bootloader programming

I haven't tried flashing the bootloader on a board yet. I've ordered a USBasp
programmer and will test this procedure once I have it.

Rev 3, Rev 4, and Rev 6 all run the AVR at 20 MHz and use the same bootloader.
The instructions here assume you have a USBasp programmer. The bootloader
command already tells AVRDUDE to find it over USB (`-P usb`). You'll pick a
serial port later, when you upload the monitor through the USB-to-TTL adapter.

1. Install [PlatformIO Core] if you haven't already. PlatformIO downloads the
   bootloader for you.

2. With the board powered off, plug the programmer's cable into J3, the six-pin
   ISP header. Pin 1 on the cable goes to pin 1 on the board. Decide which
   device will power the board before you connect the USBasp to your computer.
   If the backplane supplies power, disable target power on the USBasp and turn
   on the backplane. If the USBasp supplies power, leave the backplane supply
   off.

3. Open a terminal in the repository root or in its `firmware/` directory. This
   command erases the AVR's flash, sets its fuses, and writes the bootloader.

   ```sh
   pio run -e classic-bootloader -t bootloader
   ```

   On the first run, PlatformIO downloads MightyCore 2.1.3 and selects its
   Optiboot image for UART0 at 115200 baud. It uses AVRDUDE to program the chip
   and verify what it wrote. A new AVR starts out with a slow clock, so the
   programmer has to talk to it slowly too. If an older USBasp reports that it
   can't set the clock speed, use the programmer's slow-clock jumper and try
   again.

4. Once PlatformIO reports success, turn off the board and disconnect the
   programmer. The AVR can now receive the monitor through its serial port.
   Follow the section for your board revision below.

### Other ISP programmers

If you have another AVR ISP programmer, you can use the same bootloader command
with a few changes to the PlatformIO configuration.

1. In the `[env:classic-bootloader]` section of `firmware/avr.ini`, set
   `upload_protocol` to the name AVRDUDE uses for your programmer.

2. Replace the USBasp `upload_flags` with the port and speed options your
   programmer needs. For a programmer that uses a serial port, set `-P PORT` in
   those flags, with `PORT` set to the programmer's device name.

   Leave all `board_bootloader.*` options unchanged when switching programmers.
   These settings are specific to the board.

3. Connect your programmer and run the bootloader command above.

- [z80ctrl PlatformIO configuration]
- [PlatformIO bootloader programming]

## Build and upload on Rev 6

The Rev 6 firmware in this repository is set up for the CPU, RAM, and RTC
companion board. If you have an I/O expander, [choose its RTC driver] if
you use its clock and [reserve SPI chip selects] for any peripherals you
plan to connect. Make these changes before you build.

If you're using the [Rev 6 package], you'll find the compiled monitor in
`firmware/firmware.hex` and its matching SD card files in `sd_card/`. Extract
the ZIP on your computer. If you’re updating an existing card, back up
your disk images first and keep your copy of `/SIMH/HD.DSK`. The package
contains an empty hard disk.

Copy the contents of `sd_card/` to the root of a new FAT32 card. Even if
you already have a working card, copy `FONT.BIN`
(2,048 bytes) if you use the TMS9918A text or tile modes, and `SIMHBOOT.BIN`
(256 bytes) if you boot AltairZ80 images.

Here's how to build and upload the monitor from source. If you want to change
which commands and drivers it includes, [select the firmware features] before
you build.

1. Install [PlatformIO Core] if you haven't already.

2. Open a terminal in the repository root and build the monitor.

   ```sh
   pio run -e rev6
   ```

   The first build takes a little longer because PlatformIO installs the AVR
   toolchain. When it finishes, you'll find the compiled monitor in
   `firmware/.pio/build/rev6/firmware.hex`. You can also run the command from
   the `firmware/` directory. Both commands produce the same file.

3. With the board off, connect your USB-to-TTL adapter to the primary serial
   header (UART0). Connect ground to ground. The adapter sends on TX and the
   board listens on RX, so connect the adapter's TX to the board's RX and its
   RX to the board's TX. If the adapter has a DTR pin, connect that as well.
   PlatformIO uses it to reset the AVR just before sending the firmware. Leave
   J6 open if the backplane powers the board.

   - [Rev 6 schematic with the serial pinout]
   - [Classic Rev 6 assembly]

4. Power up the board and plug the adapter into your computer. Close any
   terminal program that has the serial port open so PlatformIO can use it. The
   first command below lists the serial devices on your computer. In the second
   command, replace `PORT` with the device name for your adapter.

   ```sh
   pio device list
   pio run -e rev6 -t upload --upload-port PORT
   ```

   PlatformIO sends the monitor using the Arduino upload protocol at 115200
   baud. When it reports success, [open the serial console].

### Select firmware features

The tables below show the stock Rev 6 settings.
To change the selection, find `build_flags` under
`[common]` in [firmware/avr.ini]. Remove the leading semicolon from the `-D`
line for each override you want, then build and upload as usual. A value of `1`
enables a feature and `0` disables it.

#### Default-on features (`=0` to disable)

| Override | Effect on the build |
| --- | --- |
| `FEAT_BDOS_FAT=0` | Removes standalone COM launch. Set `FEAT_CPNET_FAT=1` to keep RomWBW CP/NET file access. |
| `FEAT_CPNET_FAT=0` | Disables the CP/NET server. Standalone programs can still use directories assigned with `share`. |
| `FEAT_CPNET_FAT_CPM3=0` | Removes exact-length operations, truncation, and full-directory searches on exports. Record-sized transfers, ordinary searches, and network time still work. |
| `FEAT_SIMH=0` | Frees FEh and removes SIMH tape commands, file searches, clocks, timers, CPU speed control and interrupts. The packaged RomWBW ROM and `clock.prg` require FEh. |
| `FEAT_SIMH_HDSK=0` | Frees port FDh and removes hard disk access, the `romwbw` command and numbered image discovery. The packaged RomWBW ROM requires FDh. |
| `FEAT_SIMH_HDSK_ALTAIR=0` | Omits 8 MiB AltairZ80 hard disks while keeping RomWBW hard disk support. |
| `FEAT_SIMH_FLOPPY=0` | Removes the Altair 88-DISK controller and `boot`. The four ACIA pairs remain available. |
| `FEAT_FASTSEEK=0` | Saves RAM and flash by omitting FatFs cluster maps. Seeking in floppy and hard disk images can take longer. |
| `FEAT_BDOS_FAT_WILDCARD_MUTATIONS=0` | Restricts rename and attribute updates to exact filenames. Wildcard listing and deletion still work. |
| `FEAT_BDOS_FAT_SUBMIT_SCAN=0` | Skips the submit-file scan after standalone drive reset. A successful reset returns zero. |
| `FEAT_BDOS_FAT_CLOCK_SET=0` | Disables clock setting through ZSDOS function 99. Clock reads and the monitor’s `date` command still work. |
| `FEAT_BDOS_FAT_FILE_STAMP_WRITE=0` | Disables ZSDOS function 103. COPY and LBREXT lose modification-time preservation. ZXD can still read directory timestamps. |
| `FEAT_BDOS_FAT_INITIAL_USER=0` | Removes `cpmuser`. Standalone programs start as user zero and can change users through BDOS. |
| `FEAT_PATH=0` | Removes the monitor `path` command and search directories for programs, scripts and standalone CP/M support files. Local and explicit paths still work. |
| `FEAT_DISASM=0` | Removes `disasm`. Opcode watches print the fetched address and byte. Breakpoints and stepping still work. |
| `FEAT_ZMODEM=0` | Removes `sz`, `rz`, and automatic ZMODEM reception. |
| `FEAT_XMODEM_1K=0` | Sends 128-byte packets instead of 1 KiB packets in `sx`. |
| `FEAT_INTEL_HEX=0` | Removes Intel HEX input at the prompt, `loadhex` and `savehex`. Binary load and save remain available. |
| `FEAT_HELP_DESCRIPTIONS=0` | Shows command names and arguments in `help`. Hidden aliases stay hidden. |
| `FEAT_BANKING=0` | Removes memory bank autodetection, banked transfers and `base`. The build assumes unbanked 64 KiB RAM. |
| `FEAT_TMS9918=0` | Removes AVR video detection, initialization, port observers and TMS monitor commands. |
| `FEAT_SN76489=0` | Removes startup muting and `survey` reporting for the SN76489 sound chip (`SN76489_PORT`, default `0xFF`). |
| `FEAT_MSX_KEY=0` | Removes the emulated MSX keyboard matrix (`MSX_KEY_BASE`, default `0xA9`). |
| `FEAT_RTC=0` | Removes `date` and physical RTC access. ZSDOS clock calls fail. SIMH and CP/NET clock reads return all zeros. |

#### Optional features (`=1` to enable)

| Override | Effect on the build |
| --- | --- |
| `FEAT_XYMODEM=1` | Adds `rx` for XMODEM or YMODEM reception and `sx` for XMODEM transmission. |
| `FEAT_RTC_DS1306=1` | Selects the DS1306+ RTC driver on the I/O expander instead of DS1302+. |
| `FEAT_SST_FLASH=1` | Adds `erase` and `flash` for SST39SF0x0 flash. Requires `FEAT_BANKING=1` at build time and an autodetected 512K ROM/RAM card at runtime. |
| `FEAT_DEBUG_SLOW_CPU=1` | Lengthens software-clock debugger pulse and settling delays (`200 ns` high / `250 ns` settle) for slower NMOS Z80 CPUs. Stock builds target 10 MHz CMOS Z80s (`60 ns` high / `150 ns` settle). |
| `FEAT_DEBUG_BDOS=1` | Adds `bdosdbg on` and `bdosdbg off` to trace standalone and exported-drive requests. Tracing starts off. Requires standalone BDOS or CP/NET. |
| `FEAT_BENCHMARK=1` | Adds the `bench` command and hot-path diagnostic counters. |

#### Port bases and J4 I/O wait overrides

Multi-port blocks use `*_BASE` macros and single ports use `*_PORT`. Leave
these commented unless your hardware differs from the default layout.

| Override | Default | Purpose |
| --- | --- | --- |
| `CTRL_BASE` | `0x05` | Three-port `z80ctrl` selector, data, and DMA block. |
| `DISK_BASE` | `0x08` | Three-port Altair 88-DISK controller block (`FEAT_SIMH_FLOPPY=1`). |
| `ACIA_BASE` | `0x10` | Four emulated 6850 ACIA port pairs (eight consecutive ports). |
| `MSX_KEY_BASE` | `0xA9` | Two-port MSX keyboard matrix (`FEAT_MSX_KEY=1`). |
| `SN76489_PORT` | `0xFF` | Write-only SN76489 sound port (`FEAT_SN76489=1`). |
| `MEM_BANK_BASE` | `0x78` | Banked memory probe base (`FEAT_BANKING=1`; `78h` or `78h–7Ch`). |
| `IOWAIT_RANGE` | `IOWAIT_ALL` | Compile-time J4 wait setting. Rev 5/6 autodetects J4 only when set to `IOWAIT_ALL`; narrower values disable detection and fix the range at build time. |

See [J4 jumper settings] for valid `IOWAIT_RANGE` constants and
[Peripheral survey] for how `survey` reports active and disabled ports.

CP/NET defaults to the standalone BDOS setting. Set either feature explicitly
to build it on its own. Both provide `share` and `unshare`. CP/M 3 extensions
require CP/NET. [Flag definitions]

The monitor search path works with or without standalone BDOS.
Replace `FEAT_BDOS_FAT_PATH` with `FEAT_PATH` in existing build overrides.

The FEh pseudo-device, FDh hard disk controller and 88-DISK floppy
controller have separate switches. `FEAT_SIMH_HDSK_ALTAIR` defaults to
`FEAT_SIMH_HDSK` and requires it. Disable both `FEAT_SIMH_HDSK` and
`FEAT_SIMH_FLOPPY` to remove `mount` and `unmount`. The four serial
pairs and native FAT commands remain available.

`FEAT_FASTSEEK` defaults to on when either disk controller is enabled.
Remove `FEAT_ROMWBW` from older build overrides. To omit the maps and
keep hard disk support, use `FEAT_FASTSEEK=0`. The `romwbw` command
remains available whenever HDSK is enabled.

For a one-off build in a POSIX shell, pass the flags on the command line. This
example keeps RomWBW disk images and native FAT while dropping floppy support,
standalone BDOS, and CP/NET.

```sh
PLATFORMIO_BUILD_FLAGS="-DFEAT_SIMH_FLOPPY=0 -DFEAT_BDOS_FAT=0" pio run -e rev6
```

To upload that selection, add `-t upload --upload-port PORT` to the same
command. A plain `pio run -e rev6` builds with the settings saved in the
configuration file.

### RTC firmware selection

The monitor's `date` command needs to know which real-time clock (RTC) to read.
The standard build uses the DS1302+ on the CPU, RAM, and RTC companion board.
If that's the clock you're using, the driver is already selected.

If you use the DS1306+ on the I/O expander, follow these steps.

1. Open `firmware/avr.ini` and find `build_flags` under `[common]`.

2. Uncomment `-DFEAT_RTC_DS1306=1` to switch from the default DS1302+ driver.

3. Build and upload the monitor. Once you have a prompt, type `date` to read
   the clock.

- [PlatformIO build flags]
- [CPU, RAM, and RTC companion board assembly]
- [I/O expander board assembly]

### Reserve SPI chip selects

Leave SPI peripherals disconnected while you configure the I/O expander.
In [firmware/avr.ini], find `build_flags` under `[env:rev6]`. For SPI1 on U2
at address 1, remove the leading semicolon from this line.

```ini
-DIOX_SPI_MASKS=0x10,0,0,0,0,0,0
```

The seven entries correspond to expander addresses 1 through 7. Set the
entry for U2 to `0x10` for SPI1, `0x20` for SPI2, `0x40` for SPI3 or `0x80`
for SPI4. Combine the bits for multiple headers. Leave the entries for U3
and all even addresses at zero. An even address with a nonzero mask still
reserves the pins but cannot use SPI.

[Build and upload the monitor][Rev 6], then [check the idle chip selects]
before attaching any peripherals.

## Build and upload on Rev 3 and Rev 4

The bus wiring changed between these boards and Rev 6. The Makefile in the
archived source lets you select the wiring for your board.

1. Download and unpack the archive, then open a terminal in its `firmware/`
   directory. The Makefile uses GNU Make, AVR GCC, AVR Binutils (including
   `avr-objcopy`), and AVRDUDE.

   - [Archived source download]
   - [Archived firmware source]

2. On these boards the header for the AVR's UART0 is labeled **SERIAL1**. With
   the board off, connect the adapter's ground to ground, its TX to the board's
   RX, and its RX to the board's TX. If your adapter has DTR, connect it so the
   uploader can reset the AVR. Leave JP1 open if you're powering the board from
   the backplane.

   - [Classic Rev 3 and Rev 4 assembly]

3. Turn on the board and connect the adapter to your computer. The command
   below builds the Rev 3 monitor and sends it to the board. For Rev 4, change
   `BOARD_REV=3` to `BOARD_REV=4`. Replace the second `PORT` in `PORT=PORT`
   with your adapter's serial device. If you fitted an Adafruit SD breakout,
   add `SD_CARD_ADAFRUIT=1` to the command.

   ```sh
   make BOARD_REV=3 PORT=PORT install
   ```

## Open the serial console

1. After the upload, turn off the board, insert a FAT32 SD card, and turn the
   board back on.

2. Open your serial terminal on the same port you used for the upload and set
   it to 115200 baud. If you're using PlatformIO on Rev 6, you can open its
   terminal with this command.

   ```sh
   pio device monitor -e rev6 --port PORT --baud 115200
   ```

3. If the board started before you opened the terminal, press Reset to see the
   startup banner again. In minicom, with the adapter's DTR wired to board
   reset, press **Ctrl+A**, release both keys, then press **H**. Minicom's
   Hangup command toggles DTR and resets z80ctrl. When the monitor prints
   `z80ctrl:/>`, it's ready to accept commands. Try `dir` to see the files on
   your card.

   - [First program from the monitor]

## Installation troubleshooting

**If the upload fails**, check that the board has power and the uploader has
the right serial port. If it times out waiting for the bootloader, check the
DTR connection and the wiring to UART0. The board and adapter need a common
ground, and each TX pin should go to the other device's RX. A factory-new chip
needs the bootloader installed before it will answer.

**If the upload succeeds but the terminal is blank**, open the port you used
for the upload at 115200 baud and press Reset. If you see the banner but never
get a prompt, try starting with a card that has no `AUTOEXEC.Z8C`. A program in
that file can take control at startup. If the board still stops at the banner,
check the CPU, its clock, and the connections to the extended bus.

**If the monitor reports an SD mount error**, or the prompt is missing its
directory, try a FAT32 card you know works. If you get the same result, check
that the breakout is soldered into the correct row and look over its solder
joints.

[install the bootloader]: #first-time-bootloader-programming
[Rev 6]: #build-and-upload-on-rev-6
[Rev 3 and Rev 4]: #build-and-upload-on-rev-3-and-rev-4
[PlatformIO Core]:
  https://docs.platformio.org/en/latest/core/installation/index.html
[z80ctrl PlatformIO configuration]: ../../firmware/avr.ini
[PlatformIO bootloader programming]:
https://docs.platformio.org/en/latest/platforms/atmelavr.html#bootloader-programming
[choose its RTC driver]: #rtc-firmware-selection
[reserve SPI chip selects]: #reserve-spi-chip-selects
[check the idle chip selects]:
  ../hardware/io-expander.md#reserve-populated-spi-headers
[Rev 6 package]: ../../README.md#latest-development-build
[select the firmware features]: #select-firmware-features
[J4 jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[Peripheral survey]: ../reference/monitor-commands.md#peripheral-survey
[Rev 6 schematic with the serial pinout]:
  ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Classic Rev 6 assembly]: ../hardware/classic-assembly-rev6.md
[open the serial console]: #open-the-serial-console
[firmware/avr.ini]: ../../firmware/avr.ini
[Flag definitions]: ../../firmware/lib/emulation/emulation_config.h
[PlatformIO build flags]: ../../firmware/avr.ini
[CPU, RAM, and RTC companion board assembly]: ../hardware/cpu-ram-rtc.md
[I/O expander board assembly]: ../hardware/io-expander.md
[Archived source download]:
https://github.com/jblang/z80ctrl/archive/98723dd7ecfed2f261fc6942183d959b0afec3b5.zip
[Archived firmware source]:
https://github.com/jblang/z80ctrl/tree/98723dd7ecfed2f261fc6942183d959b0afec3b5/firmware
[Classic Rev 3 and Rev 4 assembly]: ../hardware/classic-assembly-rev34.md
[First program from the monitor]: monitor.md#run-your-first-program
