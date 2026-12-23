# z80ctrl firmware installation

When you turn on z80ctrl, the program that greets you on the serial console is
called the monitor. It runs on the ATmega1284P, the AVR chip on the z80ctrl
board. You'll use a USB-to-TTL serial adapter twice during installation, first
to send the monitor to the board and then to talk to it. Have a [prepared SD
card] handy for the first startup.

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
    ISP header. Pin 1 on the cable goes to pin 1 on the board. If your cable
    has a 10-pin connector, [wire it to J3] with an adapter. Decide which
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

### Wire a 10-pin USBasp to J3

J3 is a standard six-pin AVR ISP header. The square pad marks pin 1. **Never
force a wider cable onto it.** Use a 10-to-6-pin AVR ISP adapter or six
jumper wires.

| Signal | J3 pin | 10-pin USBasp |
| --- | --- | --- |
| MISO | 1 (square pad) | 9 |
| VCC | 2 | 2 |
| SCK | 3 | 7 |
| MOSI | 4 | 1 |
| RESET | 5 | 5 |
| GND | 6 | 8 or 10 |

Pins 4 and 6 on the USBasp can carry serial signals, so take ground from pin
8 or 10. If your programmer has a different header, match the signals to the
labels printed on it.

- [USBasp schematic and pinout]
- [Microchip AN2519 AVR ISP headers]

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

<a id="build-and-upload-on-rev-6"></a>

## Upload the monitor on Rev 6

The [Rev 6 package] has firmware set up for the CPU, RAM, and RTC companion
board. Extract the ZIP and [prepare the matching SD card][prepared SD card]
before you start. If the card already has files you want to keep, [upgrade
the card] instead.

To use different features or the I/O expander's clock or SPI headers, [build
custom firmware].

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

Install [AVRDUDE] with its configuration file using your operating system's
package manager or the project's releases, and put its executable on your
PATH.

[Connect your serial adapter], open a terminal in the extracted ZIP
directory and replace `PORT` with its serial device name.

```sh
avrdude -p atmega1284p -c arduino -P PORT -b 115200 -D -U flash:w:firmware/firmware.hex:i
```

AVRDUDE writes the HEX file through the bootloader and verifies the result.
When it reports success, [open the serial console]
with the matching prepared card inserted.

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
[Rev 6]: #upload-the-monitor-on-rev-6
[Rev 3 and Rev 4]: #build-and-upload-on-rev-3-and-rev-4
[source checkout setup]: ../developer/README.md#set-up-a-fresh-checkout
[AVRDUDE]: https://github.com/avrdudes/avrdude/releases
[build custom firmware]: custom-firmware.md
[upgrade the card]: sd-card.md#upgrade-an-existing-card
[wire it to J3]: #wire-a-10-pin-usbasp-to-j3
[USBasp schematic and pinout]: https://www.fischl.de/usbasp/
[Microchip AN2519 AVR ISP headers]:
https://ww1.microchip.com/downloads/en/Appnotes/AN2519-AVR-Microcontroller-Hardware-Design-Considerations-00002519B.pdf
[Connect your serial adapter]: #connect-the-serial-adapter
[prepared SD card]: sd-card.md
[z80ctrl PlatformIO configuration]: ../../firmware/avr.ini
[PlatformIO bootloader programming]:
https://docs.platformio.org/en/latest/platforms/atmelavr.html#bootloader-programming
[Rev 6 package]: ../../README.md#latest-development-build
[Rev 6 schematic with the serial pinout]:
  ../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[Classic Rev 6 assembly]: ../hardware/classic-assembly-rev6.md
[open the serial console]: #open-the-serial-console
[Archived source download]:
https://github.com/jblang/z80ctrl/archive/98723dd7ecfed2f261fc6942183d959b0afec3b5.zip
[Archived firmware source]:
https://github.com/jblang/z80ctrl/tree/98723dd7ecfed2f261fc6942183d959b0afec3b5/firmware
[Classic Rev 3 and Rev 4 assembly]: ../hardware/classic-assembly-rev34.md
[First program from the monitor]: monitor.md#run-your-first-program
