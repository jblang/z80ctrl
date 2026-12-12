# z80ctrl firmware installation

When you turn on z80ctrl, the program that greets you on the serial
console is called the monitor. It runs on the ATmega1284P, the AVR chip
on the z80ctrl board. You'll use a USB-to-TTL serial adapter twice
during installation, first to send the monitor to the board and then
to talk to it. Have a FAT32 SD card handy for the first startup.

Where you begin depends on the AVR in your board.

- If it's factory-new, [install the bootloader](#first-time-bootloader-programming)
  with an AVR in-system programmer (ISP) and a copy of this repository.
  You only need to do this once.
- If it already has the UART0 bootloader, upload the monitor for
  [Rev 6](#build-and-upload-on-rev-6) or
  [Rev 3 and Rev 4](#build-and-upload-on-rev-3-and-rev-4).

## First-time bootloader programming

I haven't tried flashing the bootloader on a board yet. I've ordered a
USBasp programmer and will test this procedure once I have it.

Rev 3, Rev 4, and Rev 6 all run the AVR at 20 MHz and use the same
bootloader. The instructions here assume you have a USBasp programmer.
The bootloader command already tells AVRDUDE to find it over USB
(`-P usb`). You'll pick a serial port later, when you upload the monitor
through the USB-to-TTL adapter.

1. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
   if you haven't already. PlatformIO downloads the bootloader for you.

2. With the board powered off, plug the programmer's cable into J3, the
   six-pin ISP header. Pin 1 on the cable goes to pin 1 on the board.
   Decide which device will power the board before you connect the USBasp
   to your computer. If the backplane supplies power, disable target power
   on the USBasp and turn on the backplane. If the USBasp supplies power,
   leave the backplane supply off.

3. Open a terminal in the repository root or in its `firmware/` directory.
   This command erases the AVR's flash, sets its fuses, and writes the
   bootloader.

   ```sh
   pio run -e classic-bootloader -t bootloader
   ```

   On the first run, PlatformIO downloads MightyCore 2.1.3 and selects
   its Optiboot image for UART0 at 115200 baud. It uses AVRDUDE to
   program the chip and verify what it wrote. A new AVR starts out with a
   slow clock, so the programmer has to talk to it slowly too. If an
   older USBasp reports that it can't set the clock speed, use the
   programmer's slow-clock jumper and try again.

4. Once PlatformIO reports success, turn off the board and disconnect the
   programmer. The AVR can now receive the monitor through its serial port.
   Follow the section for your board revision below.

### Other ISP programmers

If you have another AVR ISP programmer, you can use the same bootloader
command with a few changes to the PlatformIO configuration.

1. In the `[env:classic-bootloader]` section of `firmware/platformio.ini`,
   set `upload_protocol` to the name AVRDUDE uses for your programmer.

2. Replace the USBasp `upload_flags` with the port and speed options your
   programmer needs. For a programmer that uses a serial port, set
   `-P PORT` in those flags, with `PORT` set to the programmer's device
   name.

   Leave all `board_bootloader.*` options unchanged when switching
   programmers. These settings are specific to the board.

3. Connect your programmer and run the bootloader command above.

- [z80ctrl PlatformIO configuration](../../firmware/platformio.ini)
- [PlatformIO bootloader programming](https://docs.platformio.org/en/latest/platforms/atmelavr.html#bootloader-programming)

## Build and upload on Rev 6

The Rev 6 firmware in this repository is set up for the CPU, RAM, and
RTC companion board. If you're using the clock on the I/O expander,
[choose its driver](#rtc-firmware-selection) before you build. Otherwise
you can use the supplied settings.

The [Rev 6 package](../../README.md#latest-development-build) includes
`firmware/firmware.hex` with the supplied settings and the matching SD-card
files. Extract the ZIP on your computer and copy the contents of `sd_card/`
to the root of your FAT32 card. When upgrading an existing card, copy
`FONT.BIN` (2,048 bytes) for TMS9918A text and tile modes and
`SIMHBOOT.BIN` (256 bytes) for SIMH disk boot. To build a smaller image, select the guest and monitor
features you need before running PlatformIO. [Feature switches](developer.md#select-firmware-features)

1. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
   if you haven't already.

2. Open a terminal in the repository root and build the monitor.

   ```sh
   pio run -e rev6
   ```

   The first build takes a little longer because PlatformIO installs the AVR
   toolchain. When it finishes, you'll find the compiled monitor in
   `firmware/.pio/build/rev6/firmware.hex`. You can also run the command
   from the `firmware/` directory. Both commands produce the same file.

3. With the board off, connect your USB-to-TTL adapter to the primary
   serial header (UART0). Connect ground to ground. The adapter sends on
   TX and the board listens on RX, so connect the adapter's TX to the
   board's RX and its RX to the board's TX. If the adapter has a DTR pin,
   connect that as well. PlatformIO uses it to reset the AVR just before
   sending the firmware. Leave J6 open if the backplane powers the board.

   - [Rev 6 schematic with the serial pinout](../../hardware/classic/z80ctrl_schematic_REV6.pdf)
   - [Classic Rev 6 assembly](../hardware/classic-assembly-rev6.md)

4. Power up the board and plug the adapter into your computer. Close any
   terminal program that has the serial port open so PlatformIO can use it.
   The first command below lists the serial devices on your computer. In
   the second command, replace `PORT` with the device name for your adapter.

   ```sh
   pio device list
   pio run -e rev6 -t upload --upload-port PORT
   ```

   PlatformIO sends the monitor using the Arduino upload protocol at 115200
   baud. When it reports success, [open the serial console](#open-the-serial-console).

### RTC firmware selection

The monitor's `date` command needs to know which real-time clock (RTC)
to read. The standard build uses the DS1302+ on the CPU, RAM, and RTC
companion board. If that's the clock you're using, the driver is already
selected.

If you use the DS1306+ on the I/O expander, follow these steps.

1. Open `firmware/platformio.ini` and find `build_flags` under `[common]`.

2. Change `-DDS1302_RTC=1` to `-DDS1306_RTC=1`. Leave `-DUSE_RTC=1`
   in place for either clock.

3. Build and upload the monitor. Once you have a prompt, type `date`
   to read the clock.

- [PlatformIO build flags](../../firmware/platformio.ini)
- [CPU, RAM, and RTC companion board assembly](../hardware/cpu-ram-rtc.md)
- [I/O expander board assembly](../hardware/io-expander.md)

## Build and upload on Rev 3 and Rev 4

The bus wiring changed between these boards and Rev 6. The Makefile
in the archived source lets you select the wiring for your board.

1. Download and unpack the archive, then open a terminal in its
   `firmware/` directory. The Makefile uses GNU Make, AVR GCC, AVR Binutils
   (including `avr-objcopy`), and AVRDUDE.

   - [Archived source download](https://github.com/jblang/z80ctrl/archive/98723dd7ecfed2f261fc6942183d959b0afec3b5.zip)
   - [Archived firmware source](https://github.com/jblang/z80ctrl/tree/98723dd7ecfed2f261fc6942183d959b0afec3b5/firmware)

2. On these boards the header for the AVR's UART0 is labeled **SERIAL1**.
   With the board off, connect the adapter's ground to ground, its TX to
   the board's RX, and its RX to the board's TX. If your adapter has DTR,
   connect it so the uploader can reset the AVR. Leave JP1 open if you're
   powering the board from the backplane.

   - [Classic Rev 3 and Rev 4 assembly](../hardware/classic-assembly-rev34.md)

3. Turn on the board and connect the adapter to your computer. The command
   below builds the Rev 3 monitor and sends it to the board. For Rev 4,
   change `BOARD_REV=3` to `BOARD_REV=4`. Replace the second `PORT` in
   `PORT=PORT` with your adapter's serial device. If you fitted an Adafruit
   SD breakout, add `SD_CARD_ADAFRUIT=1` to the command.

   ```sh
   make BOARD_REV=3 PORT=PORT install
   ```

## Open the serial console

1. After the upload, turn off the board, insert a FAT32 SD card, and turn
   the board back on.

2. Open your serial terminal on the same port you used for the upload
   and set it to 115200 baud. If you're using PlatformIO on Rev 6, you can
   open its terminal with this command.

   ```sh
   pio device monitor -e rev6 --port PORT --baud 115200
   ```

3. If the board started before you opened the terminal, press Reset to see
   the startup banner again. In minicom, with the adapter's DTR wired to
   board reset, press **Ctrl+A**, release both keys, then press **H**.
   Minicom's Hangup command toggles DTR and resets z80ctrl. When the
   monitor prints `z80ctrl:/>`, it's
   ready to accept commands. Try `dir` to see the files on your card.

   - [First program from the monitor](monitor.md#run-your-first-program)

## Installation troubleshooting

**If the upload fails**, check that the board has power and the uploader
has the right serial port. If it times out waiting for the bootloader,
check the DTR connection and the wiring to UART0. The board and adapter
need a common ground, and each TX pin should go to the other device's RX.
A factory-new chip needs the bootloader installed before it will answer.

**If the upload succeeds but the terminal is blank**, open the port you
used for the upload at 115200 baud and press Reset. If you see the banner
but never get a prompt, try starting with a card that has no
`AUTOEXEC.Z8C`. A program in that file can take control at startup.
If the board still stops at the banner, check the CPU, its clock, and
the connections to the extended bus.

**If the monitor reports an SD mount error**, or the prompt is missing
its directory, try a FAT32 card you know works. If you get the same
result, check that the breakout is soldered into the correct row and
look over its solder joints.
