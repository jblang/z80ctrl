# RomWBW boot guide

[RomWBW] gives you a choice of operating systems each time you turn on the Z80.
You can boot CP/M 2.2, try CP/M 3 or ZSDOS, or use applications such as
WordStar and ZDE, all from the same hard disk image. RomWBW divides that image
into sections called *slices*. Each slice appears to CP/M as a separate disk.

RomWBW also has drivers for a range of video and sound cards. The z80ctrl
version adds drivers for the board's serial ports and for disk images on the SD
card. Here we'll boot CP/M 2.2 on a Rev 6 z80ctrl with the 512 KiB CPU/RAM/RTC
companion board. The Rev 6 package includes the ROM and disk image for this
setup. Start with [SD card preparation] if you're using the package.

- [RomWBW project]
- [RomWBW user guide]
- [z80ctrl RomWBW fork]

If you're building your own AVR firmware, enable `FEAT_ROMWBW` so the monitor
can load the ROM and the Z80 can read its disk. The stock Rev 6 build already
includes both. [Feature switches]

## Choose the ROM for your hardware

There are two builds of the ROM. Which one you need depends on how your memory
board switches banks.

| RomWBW target | Memory board | Banking setting in the AVR firmware |
| --- | --- | --- |
| `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`) | ROMless 512 KiB RAM with two 32 KiB windows, as on the [companion board](../hardware/cpu-ram-rtc.md). | Stock Rev 6 `BANK_PORT=0x78`. |
| `RCZ80_z80ctrl` (`MM_Z2`) | Compatible 512 KiB ROM and 512 KiB RAM module with four 16 KiB windows and a bank-enable register. | Use `BANK_BASE=0x78` for a module decoded at `0x78`–`0x7C` and remove `BANK_PORT` from that build. If your module uses a different base address, set `BANK_BASE` to match. |

For this setup, put the [Rev 6 J4 jumper] in the `00h–3Fh` position. The AVR
will then respond to the default serial ports and the DMA port at `07h`. The
bank decoder and the optional TMS9918A video and SN76489 sound chips have ports
outside this range, so they can respond without the AVR holding /WAIT. If
you've reassigned ports, choose the jumper setting that fits your I/O map.

## Build the ROM and disk image

If you'd like to build the ROM and disk yourself, the PlatformIO `romwbw`
target runs the build scripts from the version of RomWBW included as a
submodule. Run the commands from the z80ctrl repository root.

On Linux, install GNU Make, a C and C++ toolchain, ncurses development headers,
Python 3, unzip, hexdump and SRecord. Use a case-sensitive filesystem and check
that `srec_cat` is on your path. RomWBW builds its own assembler, ZXCC and CP/M
disk utilities.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t romwbw
```

On Windows, the `host-win` target uses RomWBW's batch and PowerShell scripts
and bundled tools. PlatformIO supplies the Python interpreter for the CP/NET
build.

```powershell
git submodule update --init guest/RomWBW
pio run -e host-win -t romwbw
```

The build copies `RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img` to
`guest/build/sd-card/romwbw/` as `romwbw.rom` and `hd0.img`. The combo image
contains a loader prefix followed by several 8 MiB slices. Single-system images
such as `hd1k_cpm22.img` and `hd1k_cpm3.img` are available in
`guest/RomWBW/Binary/`.

Set `Z80CTRL_SD_CARD_DIR` to stage into another directory. Use a build
directory since each run replaces the ROM and disk there.

If you edit the z80ctrl CP/NET transport, rerun the `romwbw` target. The build
replaces the client libraries in the CP/M 2.2 and CP/M 3 slices and copies the
updated combo image to the prepared SD card directory.

For the four-bank memory module on Linux, build its ROM after running the
commands above. Copy `guest/RomWBW/Binary/RCZ80_z80ctrl.rom` to the card as
`/ROMWBW/ROMWBW.ROM`.

```sh
make -C guest/RomWBW/Source/HBIOS ROM=RCZ80_z80ctrl
```

## Prepare the SD card

Extract the Rev 6 package on your computer. The card files are in `sd_card/`,
or in `guest/build/sd-card/` for a local build. [Download the latest Rev 6
package]

On an empty FAT32 card, copy the package contents to the root. To upgrade a
populated card, power down the board and mount the card on the computer. Move
the existing `/ROMWBW/ROMWBW.ROM` and `/ROMWBW/HD0.IMG` into a new backup
directory, for example `/BACKUP/WBW001/`. Keep their filenames together there
so you can identify the pair and recover files from the old disk. Use a fresh
backup directory for each upgrade.

Install the matching new ROM and combo image under the two standard names shown
below. Compare both card files against the build, then safely unmount the card.
A bare `romwbw` at the monitor now starts the updated ROM and discovers the new
disk in slot 0. The backup directory is outside the scan.

If you also use the older disk with the new firmware, update its CP/NET client
from the matching combo image. The libraries are `CPN12Z8C.LBR` for CP/M 2.2
and `CPN3Z8C.LBR` for CP/M 3. [Client installation]

These are the files RomWBW uses.

```text
/
└── ROMWBW/
    ├── ROMWBW.ROM
    └── HD0.IMG
```

When you type `romwbw`, the monitor loads `ROMWBW.ROM`. When RomWBW initializes
its disks, z80ctrl looks in `/ROMWBW/` for images named `HD0.IMG` through
`HD7.IMG`. The number in the filename tells it which slot to use. For example,
the combo disk is already in slot 0. To add a CP/M 2.2 disk in slot 1, copy
`hd1k_cpm22.img` to `/ROMWBW/HD1.IMG`. You can leave gaps between the numbers.

If your card used `DISKS.CFG`, rename or copy each image to its numbered
filename. For any entry that used `ro`, set the FAT read-only attribute on the
image. The firmware ignores the old configuration file.

To use another filename for a session, mount it in the monitor before starting
RomWBW. Manual mounts take precedence when disk initialization rescans the
numbered images. [Monitor mount command]

## Start the ROM and choose a disk slice

At the monitor, select the initial RAM mapping and start RomWBW. To return to
the monitor, wait for disk writes to finish and press **Ctrl+]**.

```text
z80ctrl:/>base 0
z80ctrl:/>romwbw
...
Boot [H=Help]:
```

To start a ROM elsewhere on the card, give its path to the monitor, as in
`romwbw /path/file.rom`.

RomWBW prints a table of devices before it asks `Boot [H=Help]:`. Look for the
`Z8CDSK` entry for your combo disk. Use the unit number in that table. It can
differ from the digit in the image filename because RomWBW also numbers devices
such as the RAM disk.

If the combo disk is unit 1, enter `1.0` to boot slice 0. RomWBW reports the
disk unit and slice, then CP/M 2.2 prints its banner. At the CP/M prompt, try
listing the files.

```text
Boot [H=Help]: 1.0
...
A>DIR
...
A>
```

On the next boot, use the same unit number with a different slice to try
another operating system.

| Combo slice | What appears |
| --- | --- |
| 0 | CP/M 2.2 banner and an `A>` prompt. |
| 1 | ZSDOS startup and command prompt. |
| 3 | CP/M V3.0 loader, banked CP/M 3 banner, and an `A>` prompt. |

If you're using a single-system image, boot slice 0. If RomWBW says a disk is
unbootable, look at the device table again. It's easy to select the RAM disk by
mistake or to ask for a slice the image doesn't contain.

## Check the console, timer, and RTC

If you're typing commands at the CP/M prompt, you're already using the RomWBW
console driver. In both builds, HBIOS polls the serial ports through `z8cser`
(`INTMODE = 0`) and accesses the disks through `z8cdsk`. Rebuild the ROM when
upgrading from the old serial ports. At startup `z8cser` reads `SYS_INFO` to
find attached ACIAs at their default addresses in `10h–17h`. It skips moved or
detached pairs and numbers the remaining devices consecutively. Keep ACIA0 on
UART0 for the console. Change [attachments] before booting. HBIOS sets a
physical baud rate only when both directions use the same UART.

To see the 50 Hz system clock at work, run `TIMER` twice. The second reading
should be higher than the first.

You can also read the time of day if you have a DS1302 and the stock Rev 6 RTC
configuration. Try `date` at the monitor before you boot, then `WDATE` at the
CP/M 2.2 prompt. Both read the same clock. `WDATE` reaches it through the HBIOS
driver `z8crtc`. RomWBW's `RTC.COM` is for clocks connected directly to the Z80
bus.

Once CP/M is running, you can also give it a drive letter for an ordinary
directory on the SD card using [CP/NET].

[RomWBW]: https://github.com/wwarthen/RomWBW
[SD card preparation]: #prepare-the-sd-card
[RomWBW project]: https://github.com/wwarthen/RomWBW
[RomWBW user guide]: https://wwarthen.github.io/RomWBW/UserGuide/
[z80ctrl RomWBW fork]: https://github.com/jblang/RomWBW/tree/z80ctrl
[Feature switches]: firmware-installation.md#select-firmware-features
[Rev 6 J4 jumper]: ../reference/classic-jumpers.md#j4-io-wait-address
[Download the latest Rev 6 package]:
  https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[Client installation]: cpnet.md#install-and-map-the-drive
[Monitor mount command]:
  ../reference/monitor-commands.md#disk-images-and-directory-exports
[attachments]: ../reference/monitor-commands.md#serial-attachments
[CP/NET]: cpnet.md
