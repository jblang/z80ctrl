# RomWBW boot guide

RomWBW gives you a choice of operating systems each time you turn on
the Z80. You can boot CP/M 2.2, try CP/M 3 or ZSDOS, or use applications
such as WordStar and ZDE, all from the same disk image. RomWBW divides
that image into sections called *slices*. Each slice appears to CP/M as a separate disk.

RomWBW also has drivers for a range of video and sound cards. The
z80ctrl version adds drivers for the board's serial ports and for disk
images on the SD card. Here we'll boot CP/M 2.2 on a Rev 6 z80ctrl with
the 512 KiB CPU/RAM/RTC companion board. If you already have a RomWBW
ROM for your memory board and a matching disk image, you can skip ahead
to SD card preparation.

- [RomWBW project](https://github.com/wwarthen/RomWBW)
- [RomWBW user guide](https://wwarthen.github.io/RomWBW/UserGuide/)
- [z80ctrl RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl)
- [SD card preparation](#prepare-the-sd-card)

## Choose the ROM for your hardware

There are two builds of the ROM. Which one you need depends on how
your memory board switches banks.

| RomWBW target | Memory board | Banking setting in the AVR firmware |
| --- | --- | --- |
| `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`) | ROMless 512 KiB RAM with two 32 KiB windows, as on the [companion board](../hardware/cpu-ram-rtc.md). | Stock Rev 6 `BANK_PORT=0x78`. |
| `RCZ80_z80ctrl` (`MM_Z2`) | Compatible 512 KiB ROM and 512 KiB RAM module with four 16 KiB windows and a bank-enable register. | Use `BANK_BASE=0x78` for a module decoded at `0x78`–`0x7C` and remove `BANK_PORT` from that build. If your module uses a different base address, set `BANK_BASE` to match. |

For this setup, put the Rev 6 `J4` jumper in the `00h–3Fh` position.
The AVR will then respond to the default serial ports and the DMA port
at `07h`. The bank decoder and the optional TMS9918A video and SN76489
sound chips have ports outside this range, so they can respond without
the AVR holding /WAIT. If you've reassigned ports, choose the jumper
setting that fits your I/O map.

- [J4 jumper settings](../reference/classic-jumpers.md#j4-io-wait-address)

## Build the ROM and disk image

You'll need a case-sensitive filesystem, GNU Make, a C and C++ toolchain,
Python 3, unzip, hexdump, and SRecord. Make sure you can run SRecord's
`srec_cat` from your shell. RomWBW builds its own assembler, ZXCC, and
CP/M disk utilities in the first Make step below.

Run these commands from the z80ctrl repository root. The checkout
selects the version of RomWBW used with z80ctrl firmware `3228010`
for this example.

```sh
git clone --branch z80ctrl https://github.com/jblang/RomWBW.git guest/RomWBW
git -C guest/RomWBW checkout be6c515459f5074bfda0ee293c3d31397cb5db44
make -C guest/RomWBW/Tools
make -C guest/RomWBW/Source shared
make -C guest/RomWBW/Source/HBIOS ROM="RCZ80_z80ctrl_ram RCZ80_z80ctrl"
make -C guest/RomWBW/Source/Images
```

You'll find both ROMs and the disk images in `guest/RomWBW/Binary/`.
For the companion board, the two files you need are
`RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img`. The combo image contains a
prefix for the loader followed by several 8 MiB slices. If you prefer a
disk with just one system on it, the build also produces
`hd1k_cpm22.img`, `hd1k_zsdos.img`, and `hd1k_cpm3.img`. The z80ctrl
disk driver reads and writes both kinds of images in 512-byte blocks.

- [RomWBW revision used in this example](https://github.com/jblang/RomWBW/commit/be6c515459f5074bfda0ee293c3d31397cb5db44)

## Prepare the SD card

Make a directory called `ROMWBW` in the root of your FAT32 card. Copy
the ROM and the images you want into it, giving them the names on the
left below.

```text
/
└── ROMWBW/
    ├── ROMWBW.ROM   from Binary/RCZ80_z80ctrl_ram.rom
    ├── COMBO.IMG    from Binary/hd1k_combo.img
    ├── CPM22.IMG    optional, from Binary/hd1k_cpm22.img
    └── DISKS.CFG    plain text, shown below
```

Use the following contents for `DISKS.CFG`. Omit the second line if
you only copied the combo image.

```text
0 COMBO.IMG
1 CPM22.IMG ro
```

The line `0 COMBO.IMG` tells z80ctrl to open the combo image in disk
slot 0. The second line puts a separate CP/M 2.2 disk in slot 1 and
opens it read-only (`ro`). You have eight slots, numbered 0 through 7.
If you leave out the number, z80ctrl uses the next free slot. It looks
for images in `/ROMWBW/` unless you give a path beginning with `/`.

If a disk is missing from the RomWBW device table, check the filenames
in `DISKS.CFG`. When z80ctrl initializes the disks, it reloads images
listed there but leaves any disk you mounted by hand in its slot. If it
can't open `DISKS.CFG`, it looks for `HD0.IMG` through `HD3.IMG` in the
same directory.

- [Disk configuration implementation](../../firmware/lib/emulation/diskimg.c)

## Start the ROM and choose a disk slice

At the monitor, type `base 0` to select the initial RAM mapping and
`haltkey ^Y` so you can get back to the monitor with Ctrl+Y. Then type
`romwbw`. The monitor loads `/ROMWBW/ROMWBW.ROM`. If your ROM is
elsewhere, you can give its path, as in `romwbw /path/file.rom`.

RomWBW prints a table of devices before it asks `Boot [H=Help]:`.
Look for the `Z8CDSK` entry for your combo disk. Use the unit number
in that table. It can differ from the slot in `DISKS.CFG` because
RomWBW also numbers devices such as the RAM disk.

For example, if the combo disk is unit 1, type `1.0` to boot slice 0.
You'll see `Booting Disk Unit 1, Slice 0`, then the CP/M 2.2 banner and
an `A>` prompt. Try `DIR` to see the files on that disk. The next time
you boot, you can use the same unit number with a different slice to
try another operating system.

| Combo slice | What appears |
| --- | --- |
| 0 | CP/M 2.2 banner and an `A>` prompt. |
| 1 | ZSDOS startup and command prompt. |
| 3 | CP/M V3.0 loader, banked CP/M 3 banner, and an `A>` prompt. |

If you're using a single-system image, boot slice 0. If RomWBW says a
disk is unbootable, look at the device table again. It's easy to select
the RAM disk by mistake or to ask for a slice the image doesn't contain.

- [Rev 6 boot example with disk unit 1, slice 0](../development/romwbw-cpnet-implementation.md#verification-record)

## Check the console, timer, and RTC

If you're typing commands at the CP/M prompt, you're already using the
RomWBW console driver. In both builds, HBIOS polls the serial ports
through `z8cser` (`INTMODE = 0`) and accesses the disks through
`z8cdsk`. To see the 50 Hz system clock at work, run `TIMER` twice.
The second reading should be higher than the first.

You can also read the time of day if you have a DS1302 and the stock
Rev 6 RTC configuration. Try `date` at the monitor before you boot,
then `WDATE` at the CP/M 2.2 prompt. Both read the same clock.
`WDATE` reaches it through the HBIOS driver `z8crtc`. RomWBW's
`RTC.COM` is for clocks connected directly to the Z80 bus.

Once CP/M is running, you can also give it a drive letter for an
ordinary directory on the SD card. The CP/NET guide shows how.

- [SD card file access through CP/NET](cpnet.md)
