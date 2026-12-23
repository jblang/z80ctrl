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

1. Follow the [source checkout setup] through the PlatformIO installation
    steps. PlatformIO downloads the bootloader when you run the programming
    command.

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
companion board. Use the firmware and guest programs from the same build.

- For the stock configuration, download the [Rev 6 package] and
  [upload its HEX file].
- To change the configuration, [build from source] and stage matching guest
  files. If you have an I/O expander, [choose its RTC driver] if you use its
  clock and [reserve SPI chip selects] for any peripherals you plan to connect.

### Prepare the SD card

Start with an empty FAT32 card. If you need to format it, back up its
contents, select the correct removable drive in your computer's formatting
tool, and choose FAT32. exFAT support is disabled in the firmware. Some
formatting tools only offer FAT32 on cards of 32 GB or less.

For the [Rev 6 package], extract the ZIP and copy the contents of `sd_card/`
to the root of the card. If you're building from source, use the staged
files from that checkout. The card should contain `examples/`, `tests/`,
`SIMH/`, and `zsdos.bin` at its root.

When upgrading an existing card, back up the entire card first. Keep your
copy of `/SIMH/HD.DSK` and any disk images you've been using. The package
contains an empty hard disk. For RomWBW, follow the [existing disk upgrade]
procedure while the old firmware and clients are still installed to keep
your CP/M files while replacing the requesters. Update the other guest
files to match the new firmware. Copy `FONT.BIN` (2,048 bytes) if you use
the TMS9918A text or tile modes, and `SIMHBOOT.BIN` (256 bytes) if you boot
AltairZ80 images.

### Connect the serial adapter

1. With the board off, connect your USB-to-TTL adapter to the primary serial
    header (UART0). Connect ground to ground, the adapter's TX to the board's
    RX and its RX to the board's TX. If the adapter has a DTR pin, connect
    that as well. The uploader uses it to reset the AVR just before sending
    the firmware. Leave J6 open if the backplane powers the board.

    - [Rev 6 schematic with the serial pinout]
    - [Classic Rev 6 assembly]

2. Power up the board and plug the adapter into your computer. Find its
    serial port name (for example, `/dev/ttyUSB0` on Linux,
    `/dev/cu.usbserial-...` on macOS, or `COM3` in Windows Device Manager).
    If you have PlatformIO installed, `pio device list` lists the serial
    devices. Close any terminal program that has that port open.

### Upload the downloaded HEX

With the UART0 bootloader installed, you can upload the monitor from the
[Rev 6 package] using [AVRDUDE] without a source checkout. Install AVRDUDE
with its configuration file using your operating system's package manager
or the project's releases, and put its executable on your PATH.

Extract the ZIP and [prepare the matching SD card][Prepare the SD card]
before updating the firmware.

[Connect your serial adapter], open a terminal in the extracted ZIP
directory and replace `PORT` with its serial device name.

```sh
avrdude -p atmega1284p -c arduino -P PORT -b 115200 -D -U flash:w:firmware/firmware.hex:i
```

This uses the same Arduino upload protocol and baud rate as the PlatformIO
Rev 6 build. It writes the downloaded HEX through the bootloader and
verifies the result. When it reports success, [open the serial console]
with the matching prepared card inserted.

### Build and upload from source

1. Follow the [source checkout setup] through the PlatformIO installation
    steps. If you want to change which commands and drivers the monitor
    includes, [select the firmware features] before you build.

2. Open a terminal in the repository root and build the monitor.

    ```sh
    pio run -e rev6
    ```

    The first build downloads the AVR toolchain. When it finishes, you'll
    find the compiled monitor in `firmware/.pio/build/rev6/firmware.hex`.

3. Build the matching guests into a fresh staging directory. Choose a new
    path in place of `scratch/card` if that directory already exists. On
    Linux or macOS, use the following command.

    ```sh
    Z80CTRL_SD_CARD_DIR=scratch/card pio run -e host -t sd-card
    ```

    On Windows, use PowerShell.

    ```powershell
    $env:Z80CTRL_SD_CARD_DIR = 'scratch/card'
    pio run -e host-win -t sd-card
    Remove-Item Env:Z80CTRL_SD_CARD_DIR
    ```

    If you plan to boot RomWBW, install the [RomWBW build tools] and add
    `-t romwbw` to the same staging command. Copy the contents of
    `scratch/card/` to the card as described in [Prepare the SD card].

4. [Connect your serial adapter], then upload from the repository root.
    Replace `PORT` with the device name for your adapter.

    ```sh
    pio run -e rev6 -t upload --upload-port PORT
    ```

    PlatformIO builds and sends the monitor using the Arduino upload protocol
    at 115200 baud. When it reports success, [open the serial console].

### Select firmware features

The tables below show the stock Rev 6 settings.
To change the selection, find `build_flags` under
`[common]` in [firmware/avr.ini]. Remove the leading semicolon from the `-D`
line for each override you want, then build and upload as usual. A value of `1`
enables a feature and `0` disables it.

#### Default-on features (`=0` to disable)

| Override | Effect on the build |
| --- | --- |
| `FEAT_BDOS_FAT=0` | Removes standalone ZSDOS-on-FAT, including COM launch. CP/NET stays enabled. |
| `FEAT_CPNET_FAT=0` | Removes the CP/NET server for CP/M 2.2 and CP/M 3. Standalone programs can still use directories assigned with `share`. |
| `FEAT_NATIVE_FAT=0` | Disables native guest file and directory calls. The monitor can still launch PRG files and access the SD card. |
| `FEAT_SIMH_PSEUDO=0` | Frees FEh and removes SIMH tape commands, file searches, clocks, timers, CPU speed control and interrupts. The `clock.prg` example requires FEh. |
| `FEAT_SIMH_HDSK=0` | Frees port FDh and removes RomWBW and AltairZ80 hard disk access, the `romwbw` command and numbered image discovery. The packaged RomWBW ROM requires FDh. |
| `FEAT_SIMH_FLOPPY=0` | Removes the Altair 88-DISK controller and `boot`. The four ACIA pairs remain available. |
| `FEAT_FASTSEEK=0` | Saves RAM and flash by omitting FatFs cluster maps. Seeking in floppy and hard disk images can take longer. |
| `FEAT_SEARCH_PATH=0` | Removes the monitor `path` command and search directories for programs, scripts and standalone CP/M support files. Local and explicit paths still work. |
| `FEAT_DISASM=0` | Removes `disasm`. Opcode watches print the fetched address and byte. Breakpoints and stepping still work. |
| `FEAT_ZMODEM=0` | Removes `sz`, `rz`, and automatic ZMODEM reception. |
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
| `CTRL_BASE` | `0x05` | Two-port `z80ctrl` CTRL and DATA block. |
| `DISK_BASE` | `0x08` | Three-port Altair 88-DISK controller block (`FEAT_SIMH_FLOPPY=1`). |
| `ACIA_BASE` | `0x10` | Four emulated 6850 ACIA port pairs (eight consecutive ports). |
| `MSX_KEY_BASE` | `0xA9` | Two-port MSX keyboard matrix (`FEAT_MSX_KEY=1`). |
| `SN76489_PORT` | `0xFF` | Write-only SN76489 sound port (`FEAT_SN76489=1`). |
| `MEM_BANK_BASE` | `0x78` | Banked memory probe base (`FEAT_BANKING=1`; `78h` or `78h–7Ch`). |
| `IOWAIT_RANGE` | `IOWAIT_ALL` | Compile-time J4 wait setting. Rev 5/6 autodetects J4 only when set to `IOWAIT_ALL`; narrower values disable detection and fix the range at build time. |

See [J4 jumper settings] for valid `IOWAIT_RANGE` constants and
[Peripheral survey] for how `survey` reports active and disabled ports.

Standalone ZSDOS and CP/NET default to on independently. Either one
provides `share`, `unshare` and wildcard file operations. ZSDOS includes
submit-file checks and timestamp updates. Setting the clock with ZSDOS
function 99 also requires `FEAT_RTC`. CP/NET includes CP/M 3 operations
such as exact file lengths and full directory searches. [Flag definitions]

The FEh pseudo-device, FDh hard disk controller and 88-DISK floppy
controller have separate switches. Disable both `FEAT_SIMH_HDSK` and
`FEAT_SIMH_FLOPPY` to remove `mount` and `unmount`. The four serial
pairs remain available. `FEAT_FASTSEEK` defaults to on when either disk
controller is enabled.

#### Updating build overrides

- Replace `FEAT_SIMH` with `FEAT_SIMH_PSEUDO` and `FEAT_PATH` or
  `FEAT_BDOS_FAT_PATH` with `FEAT_SEARCH_PATH`.
- If you used `FEAT_BDOS_FAT=0` to disable both CP/M services, also set
  `FEAT_CPNET_FAT=0`. Remove overrides for individual BDOS and CP/NET
  operations.
- Remove `FEAT_ROMWBW` and `FEAT_SIMH_HDSK_ALTAIR`. HDSK includes both
  disk geometries and the `romwbw` command. Use `FEAT_FASTSEEK=0` to
  omit the cluster maps.
- Replace `FEAT_XMODEM_1K=0` with `XMODEM_TX_SIZE=128` for 128-byte
  `sx` packets. The default is 1024 bytes. Reception accepts both sizes.

For a one-off build in a POSIX shell, pass the flags on the command line. This
example keeps RomWBW disk images and native FAT while dropping floppy support,
standalone BDOS, and CP/NET.

```sh
PLATFORMIO_BUILD_FLAGS="-DFEAT_SIMH_FLOPPY=0 -DFEAT_BDOS_FAT=0 -DFEAT_CPNET_FAT=0" pio run -e rev6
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

2. Open your serial terminal on the same port you used for the upload. Set
    it to 115200 baud, 8 data bits, no parity, one stop bit, no flow control,
    and send CR on Enter. If you have PlatformIO installed, you can open its
    terminal with this command from any directory.

    ```sh
    pio device monitor --port PORT --baud 115200 --eol CR --raw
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

**If opening the serial device reports permission denied**, check your
account's access to the port. On Linux, `ls -l /dev/ttyUSB0` (substitute
your port) shows which group owns the device. Many distributions use
`dialout` or `uucp`. If your account lacks access, have your system
administrator add it to the appropriate group, then log out and back in.
If you cannot see the device at all, check whether the operating system
recognizes the USB adapter and whether its serial driver is installed.

**If the upload succeeds but the terminal is blank**, open the port you used
for the upload at 115200 baud and press Reset. If you see the banner but never
get a prompt, try starting with a card that has no `AUTOEXEC.Z8C`. A program in
that file can take control at startup. If the board still stops at the banner,
check the CPU, its clock, and the connections to the extended bus.

**If the monitor reports an SD mount error**, or the prompt is missing its
directory, check the card's filesystem on your computer and try a FAT32 card
you know works. If you get the same result, check
that the breakout is soldered into the correct row and look over its solder
joints.

[install the bootloader]: #first-time-bootloader-programming
[Rev 6]: #build-and-upload-on-rev-6
[Rev 3 and Rev 4]: #build-and-upload-on-rev-3-and-rev-4
[source checkout setup]: ../developer/README.md#set-up-a-fresh-checkout
[AVRDUDE]: https://github.com/avrdudes/avrdude/releases
[upload its HEX file]: #upload-the-downloaded-hex
[build from source]: #build-and-upload-from-source
[Connect your serial adapter]: #connect-the-serial-adapter
[Prepare the SD card]: #prepare-the-sd-card
[RomWBW build tools]: ../developer/romwbw-port.md#build-the-rom-and-disk-image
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

[existing disk upgrade]: romwbw.md#update-an-existing-disk
