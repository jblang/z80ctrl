# Assemble the classic z80ctrl

Match the PCB revision on its silkscreen to the parts list, photograph, and
schematic below. Have an extended RC2014 backplane, a Z80 CPU, and RAM ready.

## Choose the instructions for your revision

| PCB revision | Firmware and support |
| --- | --- |
| Rev 6 | The PlatformIO `rev6` environment targets the ATmega1284P at 20 MHz. See the [board results](../../firmware/ROMWBW_CPNET.md#verification-record) for tested setups. |
| Rev 3 or Rev 4 | Bus definitions remain in the firmware. Use the historical jumper settings below. The current PlatformIO configuration has no build target for these boards. |
| Rev 1, Rev 2, or Rev 5 | Historical boards. See the [revision notes](known-issues.md) for their documented limitations. |

## Compatible hardware

The z80ctrl board is designed as a plug-in module for the [RC2014](http://rc2014.co.uk/) retrocomputer kit.

z80ctrl requires a backplane with an extended RC2014 bus:

- [RC2014 Backplane Pro](https://www.tindie.com/products/Semachthemonkey/backplane-pro-for-rc2014-z80-homebrew-computer/) (12 slots)
- [SC112 6 Slot Backplane](https://www.tindie.com/products/tindiescx/sc112-modular-backplane-kit-for-rc2014/)
- [SC116 3 Slot Backplane](https://www.tindie.com/products/tindiescx/sc116-3-slot-backplane-kit-for-rc2014/)
- [SC113 6 Slot Backplane Extension](https://www.tindie.com/products/tindiescx/sc113-modular-backplane-kit-for-rc2014/)
- 40 pin backplanes will **not** work because they lack the required signals.

The only other requirements are a Z80 CPU and RAM. It's compatible with the following RAM and CPU boards:

- The companion [Z80 CPU/RAM/RTC board](https://www.tindie.com/products/mfkamprath/z80ram-cpu-ram-rtc-board-kit-for-rc2014/) board is recommended for use with the z80ctrl.
- [Z80 CPU v2.1 board](https://www.tindie.com/products/Semachthemonkey/z80-cpu-v21-for-enhanced-bus-rc2014/) will also work when combined with one of the following:
  - [64K RAM board](https://www.tindie.com/products/Semachthemonkey/64k-ram-module-for-rc2014-z80-homebrew-computer/). The jumpers should be configured
for a RAM start address of 0000H.
  - [512K RomWBW board](https://www.tindie.com/products/semachthemonkey/512k-rom-512k-ram-romwbw-module-for-rc2014/). the ROM can be used with the matching RomWBW build and banking hardware.
    SST flash programming needs the optional `SST_FLASH` build flag.

Note: the clock, serial, rom, and CF boards normally used in an RC2014 are not compatible with z80ctrl.

## Obtain parts

- Complete Kits are available on Tindie for both [z80ctrl](https://www.tindie.com/products/mfkamprath/z80ctrl-card-kit-for-rc2014/) and the [CPU/RAM/RTC board](https://www.tindie.com/products/mfkamprath/z80ram-cpu-ram-rtc-board-kit-for-rc2014/). These include the PCB and all necessary components.
- [Gerbers](https://cdn.hackaday.io/files/1583386774332992/z80ctrl_rev6_gerber.zip) are available on Hackaday. I highly recommend [JLCPCB](https://jlcpcb.com/) for PCB fabrication. You can also order PCBs directly on [OSH Park](https://oshpark.com/shared_projects/c4PDDUt2) if you prefer.
- A bill of materials is available for either [REV4](../../hardware/classic/z80ctrl_bom_REV4.csv) or [REV6](../../hardware/classic/z80ctrl_bom_REV6.csv)  Note that the part numbers for passive components are furnished as a convenience and other parts with similar values will usually work. The CSV can be uploaded to [Digi-Key](https://www.digikey.com/) or [Mouser](https://www.mouser.com/) to add the items directly to your cart.
- The Pololu [SD Breakout](https://www.pololu.com/product/2587) is preferred, but z80ctrl also supports the [Adafruit SD Breakout](https://www.adafruit.com/product/254). Digi-Key carries both but Mouser only carries the Adafruit board.
- [Tayda Electronics](https://www.taydaelectronics.com/) is a cheap source for commodity components (resistors, capacitors, header pins, etc.), but they do not carry the chips used by the z80ctrl.  Tayda part numbers are also listed in the BOM where applicable.


## Assembly tips

- Refer to the pictures, bill of materials, and schematics for your revision to match parts to their labels on the PCB.
- Insert and solder the components in order from shortest to tallest: diodes, resistors, capacitors, crystal, buttons, sockets, SD breakout, angled pin headers, LED, and finally straight pin headers.
- **Important**: on REV6 boards make sure you install the resistors beneath the SD breakout before you solder it in place.  You will not be able to reach them after the SD breakout has been soldered in place. This does not apply to REV4.
- If using the Adafruit SD breakout, be sure to put it into the right row of holes on the board. It will fit into the space for the Pololu breakout but the pinout won't match.
- For LED D2, the cathode (short leg) should go into the square pad.
- Check the [hardware issues](known-issues.md) page for a list of known problems and their fixes.
- If you run into trouble, search for z80ctrl on the [RC2014 Google Group](https://groups.google.com/forum/#!forum/rc2014-z80), and if you don't find a solution to your problem, feel free to ask.

### Rev 4
![REV4 Image](https://raw.githubusercontent.com/jblang/z80ctrl/a26dc75e766ed82623af0d7a40666c0655a4c1d3/board.jpg)
- [Bill of materials](../../hardware/classic/z80ctrl_bom_REV4.csv)
- [Schematic](../../hardware/classic/z80ctrl_schematic_REV4.pdf)

### Rev 6

![REV6 Image](../../board.jpg)
- [Bill of materials](../../hardware/classic/z80ctrl_bom_REV6.csv)
- [Schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf)


## Configure jumpers

### Rev 4 jumpers

- J9 (CLK/WAIT) jumper should be shorted in the CLK (left) position. The WAIT (right) position is intended to allow the z80ctrl to work with an external clock source but software support for this has not been written yet.
- J4 (IO WAIT ADDR) jumper should be shorted in the far right position (all addresses).  Other settings will not work correctly in REV3 or REV4 (see [known issues](known-issues.md)).  If you get stuck in an endless loop when you boot CP/M, double-check this jumper.
- JP1 (VCC) can be shorted to provide power from your USB-to-serial adapter for initial programming and testing of the board. It should not be used to power the entire RC2014. The jumper should be removed before the z80ctrl card is inserted in the backplane.
- JP2 can be shorted to export the reset signal to the D15 line on the RC2014 bus so that any I/O expanders will be reset at the same time as the AVR. This line is normally unused in the RC2014, so it is usually safe to repurpose.
- J3 is an ISP header for programming the AVR. It should not have any jumper blocks on it.

Note: on REV3/REV4 the silkscreen on the back of the board incorrectly identifies JP2 as VCC from SERIAL2.

### Rev 6 jumpers

- J4 (IO WAIT ADDR) allows you to select which range of IO addresses z80ctrl will respond to (None, 00-3FH, 40-7FH, 80-BFH, C0-FFH, or All). The default console, DMA, and Altair disk ports are in the first range. Start with the second position (00–3FH) when external peripherals decode their own ports. Use All when a configured firmware-handled port outside that range needs wait states.
- J6 (Link) jumpers allow selectively connecting signals to the bus. The signals are labeled next to the jumper on the board.
  - VCC can be connected to provide power from your USB-to-serial adapter for initial programming and testing of the board. It should not be used to power the entire RC2014. The jumper should be removed before the z80ctrl card is inserted in the backplane.
  - The reset signal can be connected to the D15 line on the RC2014 bus so that any I/O expanders will be reset at the same time as the AVR. This line is normally unused in the RC2014, so it is usually safe to repurpose.
  - The RX/TX and RX2/TX2 signals can be connected to the bus. You probably want to do this if you want to use the z80ctrl with the ESP8266 Wi-Fi board or a VGA or Raspberry Pi terminal board.  However, you should disconnect them if you have any other UART boards installed in your system.
- J3 is an ISP header for programming the AVR. It should not have any jumper blocks on it.

## Install a bootloader

- Note: AVRs provided in the kits come with the bootloader already installed.
- If you source your own AVR, I highly recommend programming it with the [MightyCore](https://github.com/MCUdude/MightyCore) bootloader so that z80ctrl can be updated over the serial port.
- The easiest way to flash the bootloader is using a stand-alone [AVR programmer](https://www.pololu.com/product/3172) and the [Arduino IDE](https://www.arduino.cc/). Follow the MightyCore [instructions](https://github.com/MCUdude/MightyCore#how-to-install). Make sure you select the following options in the tools menu:
  - Board: "ATmega1284"
  - Pinout: "Standard"
  - Clock: "20 MHz external"
  - Compiler LTO: "Disabled (default)"
  - Variant: "1284P"
  - BOD: "2.7v"
  - Port: (the correct port for your ISP)
  - Programmer: (the type of ISP you are using)
- If you flash the bootloader some other way:
  - Use the [optiboot_flash_atmega1284p_UART0_115200_20000000L_B0_BIGBOOT.hex](https://raw.githubusercontent.com/MCUdude/MightyCore/master/avr/bootloaders/optiboot_flash/bootloaders/atmega1284p/20000000L/optiboot_flash_atmega1284p_UART0_115200_20000000L_B0_BIGBOOT.hex) bootloader image
  - Set your fuses to 0xf7 (low), 0xd6 (high), 0xfd (extended).
  - For programmers that specify fuse bits individually, fuses named CKSEL3, SPIEN, EESAVE, BOOTRST, and BODLEVEL1 bits should be programmed. All others should be unprogrammed.

## Upload the firmware

Connect the serial adapter to the primary serial header (AVR UART0).
Continue with [Rev 6 firmware installation](../guides/firmware-installation.md#build-and-upload-on-rev-6)
for serial wiring and upload, then [run a program from the monitor](../guides/monitor.md#run-your-first-program).
