# SIMH and Altair disk images

z80ctrl emulates up to eight Altair 88-DSK floppy drives. Each drive uses a
disk image on the SD card. In CP/M, drives 0 through 7 appear as
`A:` through `H:`.

A good place to find disks is Peter Schorn's collection for AltairZ80,
the Altair simulator in SIMH. There are disks devoted to particular
languages, office applications, and games. The CP/M 2.2 download below
includes both the system disk and a disk of sample applications.

- [AltairZ80 CP/M 2.2 disk image download](https://schorn.ch/cpm/zip/cpm2.zip)
- [AltairZ80 simulator and software collection](https://schorn.ch/altair_4.php)
- [Altair Clone CP/M 2.2 disk images](https://altairclone.com/downloads/cpm/CPM%202.2/)

The stock Rev 6 firmware includes these emulated drives. Select a profile
with `FEAT_SIMH_FLOPPY=1` to use `boot` and the 88-DISK ports. For a build with
`FEAT_SIMH_FLOPPY=0` and `FEAT_ROMWBW=1`, boot RomWBW with `romwbw` and use its 512-byte disk images.
[Feature switches](developer.md#select-firmware-features)

## Boot an Altair or SIMH disk

Copy `SIMHBOOT.BIN` from the release package to the root of the SD card.
When booting a SIMH image, the monitor loads these 256 bytes at `FF00h`
for the guest BIOS. A missing or invalid file stops the boot at the monitor.
Original Altair images boot directly from their sectors.

Unpack `cpm2.zip` on your computer. Create a `/SIMH` directory at the
root of your SD card and copy `cpm2.dsk` and `app.dsk` into it. Keep the
original images on your computer so you can start over with fresh copies.
With the card in z80ctrl, enter these commands at the monitor.

```text
z80ctrl:/>haltkey ^Y
halt key is 19 (^Y)
z80ctrl:/>mount 1 /SIMH/app.dsk
z80ctrl:/>boot /SIMH/cpm2.dsk
...
A>
```

`haltkey ^Y` lets you return to the monitor with Ctrl+Y. `mount 1` puts
the application disk on `B:`, and `boot` mounts the system disk on `A:`
and starts CP/M. After the CP/M banner, you'll see an `A>` prompt.

## Try the CP/M utilities and a sample program

At the `A>` prompt, run `LS A:` to list files on the system disk and
`LS B:` to list files on the application disk.

```text
A>LS A:
Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes
...
DO      COM    4K ! LIB80   COM    6K ! SUBMIT  COM    2K ! ZTRAN4  COM    4K
DSKBOOT MAC    8K ! LOAD    COM    2K ! SURVEY  COM    2K
DUMP    COM    2K ! LS      COM    4K ! SURVEY  MAC   16K
82 File(s), occupying 740K of 984K total capacity
153 directory entries and 244K bytes remain on A:

A>LS B:
Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes
...
DIF     SPL   10K ! MTPLUS  006    6K ! RELDUMP COM    4K ! WC      SPL   14K
FAC     COM    2K ! MTPLUS  COM   36K ! RELDUMP SPL   10K ! WRITE   COM    4K
FAC     SPL    4K ! PASCFORMCOM   36K ! SHOWSEC COM    4K ! WRITE   SPL   16K
...
69 File(s), occupying 682K of 984K total capacity
169 directory entries and 302K bytes remain on B:

A>
```

Run `SURVEY` for a summary of both drives and a memory map. This example
shows the memory and I/O ports detected in Open SIMH.

```text
A>SURVEY
                *** System Survey (June 82) ***

Drive A: 748K bytes in 103 files with 244K bytes remaining
Drive B: 690K bytes in 87 files with 302K bytes remaining

Memory map:
0       8       16      24      32      40      48      56      64
|       |       |       |       |       |       |       |       |
 TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTCCCBBBR
T=TPA   C=CPM   B=BIOS or unassigned    R=ROM or bad
BIOS at F203    iobyte E5       drive 00        BDOS at E406

65279 Bytes RAM         256 Bytes ROM           58374 Bytes in TPA
0 Bytes Empty           65535 Total Active Bytes

Active I/O ports:
02 03 04 05 08 0A
10 11 12 13 14 15 16 17 18 19
28 29 2A 2B
32 33
A0 A1 A2 A3 A4 A5 A6 A7
FD FE FF
33 Ports active

A>
```

## Read and build the SPL example

[SPL](https://github.com/jblang/spl) is a higher-level language for the Z80.
Peter Schorn wrote both the language and the original AltairZ80 emulator in SIMH. The application disk includes the
compiler, sample programs, and the *Simple Programming Language* manual.

The system disk includes the WordMaster editor (`WM.COM`). It opens files
one screen at a time. Press Ctrl+C for the next screen and Ctrl+R for the
previous one. To return to CP/M, press Esc, enter `Q`, and enter `Y` at
the `ABORT (Y/N)?` prompt.

Open the factorial source with `WM B:FAC.SPL`. The multiplication loop
in this excerpt appears later in the file.

```text
A>WM B:FAC.SPL
PROGRAM Factorial;
...
        WHILE factor <<= n DO
                i := 0;
                carry := 0;
                REPEAT
                        mul := factor * digitsP^[i]:[1] + carry;
                        digitsP^[i]:[1] := mul MOD base;
                        carry := mul DIV base;
                        i := i + 1
                UNTIL i >> maxZ;
...
```

Open the language and compiler manual with `WM B:SPL.TXT`. The first
screen lists the compiler's command forms. Press Ctrl+C to see how to
select drives and link the object file.

```text
A>WM B:SPL.TXT
                        SSSSSSSS       PPPPPPPPP      L
                       S        S      P        P     L
                       S               P        P     L
                       S               P        P     L
                        SSSSSSSS       PPPPPPPPP      L
                                S      P              L
                                S      P              L
                       S        S      P              L
                        SSSSSSSS       P              LLLLLLLLL

                       Simple          Programming    Language
                             (C) Copyright 2023 by
                                 Peter Schorn
...
```

Switch to `B:` and run `SPL FAC` to compile `FAC.SPL` into `FAC.REL`.
Then run the system disk's Link-80 linker to produce `FACNEW.COM` on
the application disk. Run `FACNEW` and enter `5` to check the build.

```text
A>B:
B>SPL FAC

SPL V-1.03.17 (24-May-24 11:17:46)
No errors. Code = 848. Free memory = 29093.

B>A:L80 FAC,FACNEW/N/E
...
B>FACNEW

Factorial of: 5

120

5! has 3 digits.

Factorial of:
```

Press Ctrl+C at the factorial prompt. When you're back at the CP/M
prompt and ready to finish, press Ctrl+Y to return to the monitor. Run
`unmount` for each drive to flush and close its image.

```text
breaking due to halt key
z80ctrl:/>unmount 1
z80ctrl:/>unmount 0
z80ctrl:/>
```

## Image paths and mounts

The monitor numbers the disk slots from 0 through 7. The SIMH floppy
BIOS calls those same drives `A:` through `H:`. If CP/M reports
`Bad Sector` on `B:`, check that you mounted the image in slot 1 and
that it's in Altair floppy format. The 88-DISK controller expects 32
physical sectors of 137 bytes per track. Each sector holds one 128-byte
CP/M record.

It's worth checking the name of an image with `dir` before you mount
it. If you mistype the path, `mount` can create an empty file with the
name you typed. An initial slash tells the monitor to look in the root
of the card. Otherwise it looks in the current directory.

Unmount a disk before moving, replacing, or deleting its image. If
`unmount` reports a flush error, leave the card in the board until
you've resolved the error and unmounted the disk successfully.

- [Digital Research CP/M operating system manual](https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm)
- [Open SIMH and its simulators](https://opensimh.org/simulators/)
- [SIMH AltairZ80 manual](https://github.com/open-simh/simh/blob/master/doc/altairz80_doc.docx)
- [Disk slots and image protection](../../firmware/lib/emulation/diskimg.c)
- [Altair floppy controller](../../firmware/lib/emulation/floppy.c)
- [Test that disk writes survive a reboot](developer.md#disk-writes-across-a-reboot)
