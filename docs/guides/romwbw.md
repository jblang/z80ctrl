# Boot RomWBW and CP/M

Start with a [working Rev 6 monitor](monitor.md#run-your-first-program) and
the banking hardware for your ROM variant. This walkthrough uses the
ROMless 512 KiB CPU/RAM/RTC companion board and boots CP/M 2.2 from the
combo image.

## Choose the ROM for your hardware

| RomWBW target | Hardware | AVR banking definition |
| --- | --- | --- |
| `RCZ80_z80ctrl_ram` (`MM_Z80CTRL`) | ROMless 512 KiB RAM with two 32 KiB windows, as on the [companion board](../hardware/cpu-ram-rtc.md). | Stock Rev 6 `BANK_PORT=0x78`. |
| `RCZ80_z80ctrl` (`MM_Z2`) | Compatible 512 KiB ROM and 512 KiB RAM module with four 16 KiB windows and a bank-enable register. | Use `BANK_BASE=0x78` for a module decoded at `0x78`–`0x7C` and remove `BANK_PORT` from that build. Match the module's decode. |

On the Rev 6 board put `J4` in the `00–3Fh` position. This covers
the default UART channel ports and DMA on `07h` while leaving the
external bank decoder and optional TMS9918A video and SN76489 sound
ports outside the AVR's /WAIT range. If you change port assignments,
review the I/O map and jumper together. [Classic jumper guide](../hardware/classic-assembly.md#rev-6-jumpers)

## Build the ROM and disk image

On a case-sensitive host filesystem, install GNU Make, a C and C++
toolchain, Python 3, unzip, hexdump, and SRecord with `srec_cat` on
your PATH. The fork's `Tools` build supplies its native assembler,
ZXCC, and CP/M disk utilities.

These host commands run from the z80ctrl repository root. The branch
head checked for this guide was
[`be6c515`](https://github.com/jblang/RomWBW/commit/be6c515459f5074bfda0ee293c3d31397cb5db44).
The firmware reference revision is `3228010`.

```sh
git clone --branch z80ctrl https://github.com/jblang/RomWBW.git guest/RomWBW
git -C guest/RomWBW checkout be6c515459f5074bfda0ee293c3d31397cb5db44
make -C guest/RomWBW/Tools
make -C guest/RomWBW/Source shared
make -C guest/RomWBW/Source/HBIOS ROM="RCZ80_z80ctrl_ram RCZ80_z80ctrl"
make -C guest/RomWBW/Source/Images
```

The HBIOS build writes both `.rom` images under `guest/RomWBW/Binary/`.
For the ROMless setup use `RCZ80_z80ctrl_ram.rom`. The image build writes
`hd1k_combo.img` there too, along with individual images such as
`hd1k_cpm22.img`, `hd1k_zsdos.img`, and `hd1k_cpm3.img`.
The combo image includes several 8 MiB slices and a prefix used by the
RomWBW loader. The z80ctrl disk driver uses 512-byte block transfers for
both combo and individual images.

## Prepare the SD card

Create these files and directories in the root of the FAT32 card.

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

The first field is a decimal firmware disk slot from 0 through 7.
Relative image paths start in `/ROMWBW/`. A leading slash makes a path
relative to the SD root. `ro` requests a read-only mount. Without a slot
number, the file uses the next available slot.

Disk initialization reloads configuration-managed images and preserves
manual mounts. An already mounted slot takes precedence over its config
entry. If the firmware cannot open `DISKS.CFG`, it tries `HD0.IMG`
through `HD3.IMG` in the same directory. Check the config and file names
if the RomWBW device table omits a disk.
[Disk configuration implementation](../../firmware/lib/emulation/diskimg.c)

## Start the ROM and choose a disk slice

1. At the monitor, enter `base 0` for the initial RAM mapping and
   `haltkey ^Y` so you can return to the monitor. Enter `romwbw`. It
   reads `/ROMWBW/ROMWBW.ROM` by default. For another path, enter
   `romwbw /path/file.rom`.
2. At the RomWBW `Boot [H=Help]:` prompt, find the `Z8CDSK` unit for
   the combo image in the device table. Copy its RomWBW disk unit
   number, which can differ from the firmware slot number because
   RomWBW lists other devices too.
3. Enter the unit number, a dot, and the decimal slice number. For
   example, enter `1.0` if your table lists the combo disk as unit 1.
   Expect `Booting Disk Unit 1, Slice 0`, the CP/M 2.2 banner, and
   `A>`. At the CP/M prompt, `DIR` lists the boot image's files.

| Combo slice | What appears |
| --- | --- |
| 0 | CP/M 2.2 banner and an `A>` prompt. |
| 1 | ZSDOS startup and command prompt. |
| 3 | CP/M V3.0 loader, banked CP/M 3 banner, and an `A>` prompt. |

For a single-system disk image, select slice 0. If RomWBW reports that
the disk is unbootable, confirm that you selected the combo disk rather
than the RAM disk and that the selected image contains the requested
slice. The [Rev 6 record](../../firmware/ROMWBW_CPNET.md#verification-record)
identifies a board run booting CP/M 2.2 from disk unit 1, slice 0.

## Check the console, timer, and RTC

Both configurations use `INTMODE = 0`. HBIOS polls the serial channels
with `z8cser`, and `z8cdsk` supplies the block disks. The firmware's
50 Hz timer supplies the HBIOS system tick. Run `TIMER` from CP/M twice
and check that its counter increases.

With the DS1302 fitted and the stock Rev 6 RTC configuration, check
the clock using monitor `date` before booting. At the CP/M 2.2 prompt,
run `WDATE` to read it through HBIOS `z8crtc`. The December 7, 2026 Rev 6
run read 23:31:44 on the same date. RomWBW's `RTC.COM` uses an RTC
directly attached to the Z80 bus. Use `WDATE` for the clock accessed
through z80ctrl's AVR.

To read files from the FAT card in CP/M, continue with
[CP/NET](cpnet.md).
