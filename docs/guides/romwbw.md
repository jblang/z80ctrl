# RomWBW boot guide

RomWBW gives you a choice of operating systems each time you turn on
the Z80. You can boot CP/M 2.2, try CP/M 3 or ZSDOS, or use applications
such as WordStar and ZDE, all from the same disk image. RomWBW divides
that image into sections called *slices*. Each slice appears to CP/M as a separate disk.

RomWBW also has drivers for a range of video and sound cards. The
z80ctrl version adds drivers for the board's serial ports and for disk
images on the SD card. Here we'll boot CP/M 2.2 on a Rev 6 z80ctrl with
the 512 KiB CPU/RAM/RTC companion board. The Rev 6 package includes the
ROM and disk image for this setup. Start with
[SD card preparation](#prepare-the-sd-card) if you're using the package.

- [RomWBW project](https://github.com/wwarthen/RomWBW)
- [RomWBW user guide](https://wwarthen.github.io/RomWBW/UserGuide/)
- [z80ctrl RomWBW fork](https://github.com/jblang/RomWBW/tree/z80ctrl)

## Choose the ROM for your hardware

There are two builds of the ROM. Which one you need depends on how
your memory board switches banks.

| RomWBW target | Memory board | Banking setting in the AVR firmware |
| --- | --- | --- |
| `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`) | ROMless 512 KiB RAM with two 32 KiB windows, as on the [companion board](../hardware/cpu-ram-rtc.md). | Stock Rev 6 `BANK_PORT=0x78`. |
| `RCZ80_z80ctrl` (`MM_Z2`) | Compatible 512 KiB ROM and 512 KiB RAM module with four 16 KiB windows and a bank-enable register. | Use `BANK_BASE=0x78` for a module decoded at `0x78`–`0x7C` and remove `BANK_PORT` from that build. If your module uses a different base address, set `BANK_BASE` to match. |

For this setup, put the [Rev 6 J4 jumper](../reference/classic-jumpers.md#j4-io-wait-address) in the `00h–3Fh` position.
The AVR will then respond to the default serial ports and the DMA port
at `07h`. The bank decoder and the optional TMS9918A video and SN76489
sound chips have ports outside this range, so they can respond without
the AVR holding /WAIT. If you've reassigned ports, choose the jumper
setting that fits your I/O map.

## Build the ROM and disk image

You'll need a case-sensitive filesystem, GNU Make, a C and C++ toolchain,
ncurses development headers, Python 3, unzip, hexdump, and SRecord. Make
sure you can run SRecord's `srec_cat` from your shell. The build also
compiles RomWBW's assembler, ZXCC, and CP/M disk utilities.

Run these commands from the z80ctrl repository root. They initialize the
RomWBW submodule and build the same ROM and disk image as the Rev 6 package.

```sh
git submodule update --init guest/RomWBW
make -C guest romwbw
```

The build copies `RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img` to
`guest/build/sd-card/romwbw/` as `romwbw.rom` and `hd0.img`. The combo image
contains a loader prefix followed by several 8 MiB slices. Single-system
images such as `hd1k_cpm22.img` and `hd1k_cpm3.img` are available in
`guest/RomWBW/Binary/`.

If you edit the z80ctrl CP/NET transport, rerun `make -C guest romwbw`.
The build replaces the client libraries in the CP/M 2.2 and CP/M 3 slices
and copies the updated combo image to the prepared SD card directory.

For the four-bank memory module, build its ROM after running the commands
above. Copy `guest/RomWBW/Binary/RCZ80_z80ctrl.rom` to the card as
`/ROMWBW/ROMWBW.ROM`.

```sh
make -C guest/RomWBW/Source/HBIOS ROM=RCZ80_z80ctrl
```

## Prepare the SD card

Extract the Rev 6 package on your computer and copy the contents of
`sd_card/` to the root of your FAT32 card. For a local build, use the
contents of `guest/build/sd-card/`.
[Download the latest Rev 6 package](https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip)

On an existing installation, use the ROM built for the same DMA ABI as the firmware. To retain a disk image with your own files, back it up and update the CP/NET client from the matching combo image. The client libraries are `CPN12Z8C.LBR` for CP/M 2.2 and `CPN3Z8C.LBR` for CP/M 3. Extract the matching library again if you already have a client installed. [Client installation](cpnet.md#start-the-cpm-22-client)

These are the files RomWBW uses.

```text
/
└── ROMWBW/
    ├── ROMWBW.ROM
    └── HD0.IMG
```

The monitor loads `ROMWBW.ROM` by default. When `DISKS.CFG` is absent,
it looks for `HD0.IMG` through `HD3.IMG` in `/ROMWBW/` and mounts the
combo image in slot 0. If your card already has a `DISKS.CFG`, set its
slot 0 entry to `0 HD0.IMG` to use the packaged image.

To add a separate CP/M 2.2 disk, copy `hd1k_cpm22.img` to `/ROMWBW/CPM22.IMG`
and create `/ROMWBW/DISKS.CFG` with these lines.

```text
0 HD0.IMG
1 CPM22.IMG ro
```

This opens the separate disk read-only in slot 1. You have eight slots,
numbered 0 through 7. If you leave out the number, z80ctrl uses the next
free slot. Paths that start with `/` are relative to the card root. Other
paths are relative to `/ROMWBW/`.

If a disk is missing from the RomWBW device table, check the filenames
in `DISKS.CFG`. When z80ctrl initializes the disks, it reloads images
listed there and retains any disk you mounted by hand in its slot.

- [Disk configuration implementation](../../firmware/lib/emulation/diskimg.c)

## Start the ROM and choose a disk slice

At the monitor, select the initial RAM mapping and set Ctrl+Y as the
key to return to the monitor. Then start RomWBW.

```text
z80ctrl:/>base 0
z80ctrl:/>haltkey ^Y
halt key is 19 (^Y)
z80ctrl:/>romwbw
...
Boot [H=Help]:
```

To start a ROM elsewhere on the card, give its path to the monitor,
as in `romwbw /path/file.rom`.

RomWBW prints a table of devices before it asks `Boot [H=Help]:`.
Look for the `Z8CDSK` entry for your combo disk. Use the unit number
in that table. It can differ from the slot in `DISKS.CFG` because
RomWBW also numbers devices such as the RAM disk.

If the combo disk is unit 1, enter `1.0` to boot slice 0. RomWBW
reports the disk unit and slice, then CP/M 2.2 prints its banner.
At the CP/M prompt, try listing the files.

```text
Boot [H=Help]: 1.0
...
A>DIR
...
A>
```

On the next boot, use the same unit number with a different slice
to try another operating system.

| Combo slice | What appears |
| --- | --- |
| 0 | CP/M 2.2 banner and an `A>` prompt. |
| 1 | ZSDOS startup and command prompt. |
| 3 | CP/M V3.0 loader, banked CP/M 3 banner, and an `A>` prompt. |

If you're using a single-system image, boot slice 0. If RomWBW says a
disk is unbootable, look at the device table again. It's easy to select
the RAM disk by mistake or to ask for a slice the image doesn't contain.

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
ordinary directory on the SD card using [CP/NET](cpnet.md).
