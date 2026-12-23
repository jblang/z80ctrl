# Hardware selection

You can put together a complete Z80 computer with just two cards in an extended
RCBus backplane. The classic Rev 6 z80ctrl supplies the clock, serial console
and SD card interface. The companion board has the Z80 itself, 512 KiB of RAM
and a real-time clock. The backplane carries power and signals between them. If
you already have an RC2014, you may be able to [use the CPU and RAM you have].

## Hardware for a first build

- **[Classic Rev 6 z80ctrl].** This board runs the monitor, supplies the Z80
  clock and serial console, and reads the SD card. You'll need the PCB and
  parts from the Rev 6 assembly guide, including one supported microSD
  breakout. If you buy a blank AVR, you'll need an ISP programmer to [install
  the bootloader] before the first serial upload.
- **[CPU/RAM/RTC companion board].** This card holds the Z80 CPU, 512 KiB of
  RAM, and a battery-backed real-time clock. It works with the standard Rev 6
  firmware configuration.
- **Extended RCBus backplane.** Both cards need extended slots. If you don't
  already have a suitable backplane, you'll need to buy one separately from a
  backplane vendor.
- **Power supply.** Use a supply and connector that match the backplane's power
  input. For a backplane with a direct 5 V input, use a regulated 5 V supply.
- **USB-to-TTL serial adapter and a microSD card.** Choose an adapter
  compatible with 5 V TTL signals. One with a DTR pin can reset the AVR
  automatically during firmware upload. Format the card as FAT32 so the monitor
  can read it.

## Backplane options

Look at the connectors in the slots where you want to put the cards. The
original RC2014 backplane has one row of 40 pins per slot. The CPU signals
z80ctrl needs are on the second row of the **extended bus**. On some backplanes
you'll see holes for that row even though the kit doesn't come with the
connector. Check what's fitted when ordering a backplane or putting one
together.

Allow two extended slots for z80ctrl and the companion board, or three if your
CPU and RAM are on separate cards. I have tested z80ctrl with these backplanes:

- [SC112] (six slots) or [SC116] (three slots) from [Small Computer Central].
- [SC113 extension] for an existing powered backplane.
- [RC2014 Backplane Pro] from RFC2795 Ltd.

Check that the two slots you plan to use connect all six user signals between
z80ctrl and the companion board. The usual Backplane Pro sockets need four
extra contacts in each of those slots. On an SC11x backplane, fit the links
that carry the user signals between the selected slots.

- [Companion board backplane connections]

## Reusing RC2014 hardware

If you already have an RC2014 with an extended backplane, you may be able to
keep its CPU and memory cards. The RC2014 Z80 CPU v2.1 brings the control lines
that z80ctrl needs down to the extended connector. The two setups below let you
use that CPU card without buying the companion board.

- **Z80 CPU v2.1 and RC2014 64 KiB RAM.** Configure the RAM to start at
  `0000h`, with the lower 32 KiB enabled after you remove the ROM card. This
  gives the monitor all 64 KiB for native z80ctrl programs and CP/M software
  that fits in that memory.
- **Z80 CPU v2.1 and a compatible 512 KiB ROM/512 KiB RAM module.** The
  separate CPU and memory cards take the place of the companion board.
  The stock Rev 6 firmware is designed to detect this module automatically,
  but I haven't tested that on the hardware yet. RomWBW needs an [alternate
  ROM] for it.

Start with z80ctrl, the CPU, and RAM on the backplane. Leave the standard
RC2014 clock, serial, ROM, and CompactFlash cards out. z80ctrl supplies the
clock and console itself and loads software from the SD card into RAM.

- [RC2014 Z80 CPU v2.1]
- [RC2014 64 KiB RAM module and its jumpers]
- [RC2014 512 KiB ROM/512 KiB RAM module]
- [Bank switching on the memory modules]

## Assembly guides by revision

The current firmware build is configured for Rev 6, which is the board I
recommend for a new system. If you already have a PCB, the revision printed on
it will tell you which parts list and jumper positions to use.

- [Classic Rev 6 assembly]
- [Classic Rev 3 and Rev 4 assembly]
- [Rev 1, Rev 2, and Rev 5 hardware notes]

## Before you solder

If this is your first through-hole board, try a few joints on a scrap board or
a piece of perfboard. Set up on a well-lit bench with a soldering iron and
stand, electronics solder, flush cutters, and small pliers. A board holder or
masking tape can hold small parts in place when you turn the board over. Have a
multimeter for identifying resistors and checking for shorts, and a magnifier
for inspecting joints between closely spaced pins. Work with ventilation and
wear eye protection when clipping leads.

The short labels printed on the PCB tell you where each part goes. For example,
`R1` identifies one resistor, while `10 kΩ` is its value. Sort the parts by
value before you start soldering. A multimeter can help tell similar-looking
resistors apart. Measure them before installation, while they are apart from
the rest of the circuit.

[use the CPU and RAM you have]: #reusing-rc2014-hardware
[Classic Rev 6 z80ctrl]: classic-assembly-rev6.md
[install the bootloader]:
  ../guides/firmware-installation.md#first-time-bootloader-programming
[CPU/RAM/RTC companion board]: cpu-ram-rtc.md
[SC112]:
https://smallcomputercentral.com/rcbus/sc100-series/sc112-modular-backplane-rc2014/
[SC116]:
https://smallcomputercentral.com/rcbus/sc100-series/sc116-3-slot-backplane-rc2014/
[Small Computer Central]: https://smallcomputercentral.com/
[SC113 extension]:
https://smallcomputercentral.com/rcbus/sc100-series/sc113-modular-backplane-rc2014/
[RC2014 Backplane Pro]: https://rc2014.co.uk/backplanes/backplane-pro/
[Companion board backplane connections]: cpu-ram-rtc.md#backplane-connections
[RC2014 Z80 CPU v2.1]: https://rc2014.co.uk/modules/z80-cpu-v2-1/
[RC2014 64 KiB RAM module and its jumpers]:
  https://rc2014.co.uk/modules/64k-ram/
[RC2014 512 KiB ROM/512 KiB RAM module]:
  https://rc2014.co.uk/modules/512k-rom-512k-ram-module/
[alternate ROM]:
  ../developer/romwbw-port.md#alternate-rom-for-the-four-window-module
[Bank switching on the memory modules]:
  ../developer/romwbw-port.md#boot-and-bank-switching
[Classic Rev 6 assembly]: classic-assembly-rev6.md
[Classic Rev 3 and Rev 4 assembly]: classic-assembly-rev34.md
[Rev 1, Rev 2, and Rev 5 hardware notes]: known-issues.md
