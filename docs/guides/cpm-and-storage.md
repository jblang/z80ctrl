# Run CP/M software and manage storage

Start with a [working monitor](monitor.md#first-boot-on-rev-6) and a FAT32 SD
card. Choose the launch path for your program.

| What you have | How to start | Where the files live |
| --- | --- | --- |
| A standalone `.COM` file | Run the file from the monitor with the matching `bdos.bin`. | FAT directories on the SD card. |
| An Altair or SIMH CP/M `.DSK` | Boot the image in drive 0 with `boot FILE.DSK`. | A CP/M filesystem inside a disk image on the SD card. |
| A z80ctrl RomWBW ROM and matching CP/M image | Run `romwbw` from the monitor and select the disk and slice. | RomWBW disk slices inside images. A CP/NET client can also access FAT directory exports. |

## Run a standalone COM program

1. Copy the checked-in [bdos.bin](../../guest/bdos.bin) and
   [cpmhello.com](../../guest/cpmhello.com) to the root of the SD card. Use
   both files from the same source revision as the installed firmware.
   To rebuild the runtime from the host repository root, use:

   ```sh
   make -C guest ASSEMBLER=z80asm build/z80asm/bdos.bin
   ```

   Copy `guest/build/z80asm/bdos.bin` to the card. The
   [guest build guide](guest-programming.md#build-native-z80ctrl-programs)
   also describes SjASMPlus.

2. At the monitor, enter `cd /`, `haltsig halt`, and `cpmhello.com`.
   Expect `CP/M BDOS is ready.`, followed by a halt message and a return to
   the monitor. The loader runs the program at `0100h` through the
   `bdos.bin` runtime at `FA00h`. The runtime is searched for in the
   monitor's current directory, then the SD root. An old copy in a
   subdirectory takes precedence over the root copy.

3. To give a standalone program another drive, create a directory on the
   card and export it before launching the program. For example,
   `netmount B /WORK` makes `B:` point to `/WORK`. `netmount` should
   list `B: /WORK (R/W)`. `A:` always uses the monitor's current FAT
   directory for standalone programs. Drives `B:`–`H:` require exports.
   Use CP/M user area 0 and 8.3 filenames.

The firmware supplies the CP/M file API for these programs. A program that
expects hardware-specific BIOS calls or direct sector access should run in
a booted CP/M system. The FAT-backed filesystem reports 8 KiB allocation
blocks, 1,024 blocks, four reserved directory blocks, and a 128-byte
allocation vector. See the [BDOS mailbox and functions](../../firmware/lib/emulation/bdos.h)
and the [CP/M filesystem implementation](../../firmware/lib/emulation/cpmfs.c).

## Boot an Altair or SIMH disk

1. Put a disposable copy of a bootable image on the SD card. The Rev 6
   hardware check used `CPM2.DSK` from the AltairZ80 CP/M 2.2 distribution.
   [AltairZ80 software](https://schorn.ch/altair_4.php)
2. At the monitor, enter `haltkey ^Y`, then `boot /CPM2.DSK`. The
   monitor mounts drive 0 and boots from it. Expect the CP/M banner and
   an `A>` prompt. Enter `DIR` at that prompt to list the CP/M files in
   the image.
3. After the application returns to its CP/M prompt, use Ctrl+Y to return to
   the monitor. Enter `unmount 0` to flush and close the image before
   handling the file on the SD card.

To use a second image, enter `mount 1 /WORK.DSK` at the monitor before
booting. The eight slots use decimal numbers `0`–`7`. The SIMH floppy BIOS
maps these to `A:`–`H:`. Use images that match the booted BIOS's disk
format. The 88-DISK controller stores 137 bytes per physical sector with
32 sectors per track. CP/M file data uses 128-byte records.

## Boot RomWBW

Build or obtain the ROM for your bank hardware, then copy it and a
matching disk image to the card. Start the ROM with `romwbw` and choose a
unit and slice at the RomWBW boot prompt. RomWBW block I/O transfers
512-byte blocks. See the [RomWBW implementation record](../../firmware/ROMWBW_CPNET.md#romwbw-checkout-and-boot)
for the ROM variants and boot image configuration.

## Manage mounts and paths

- In the monitor, a path starting with `/` starts at the SD root. Other
  paths start in the current directory. `mount UNIT IMAGE` can create an
  empty file if the path is missing. Check the path with `dir` before mounting.
- In SIMH or RomWBW CP/M, a disk drive letter refers to a filesystem inside
  an image. An export made with `netmount` refers to a FAT directory.
  Use `netunmount` to remove that export. For a booted CP/M system, use a
  CP/NET client to map it to a free client drive letter.
- To mount a RomWBW image read-only, add `ro` to its line in
  `/ROMWBW/DISKS.CFG`. The monitor's `mount` form supplies no read-only
  option. A read-only image still occupies its disk slot.
- Unmount an image before moving, replacing, or deleting its FAT file.
  Guest FAT, BDOS, and CP/NET mutations check the starting cluster of
  a mounted image. Avoid modifying the file from the monitor while
  the image is mounted. If unmount
  reports a flush error, keep the card inserted and resolve the error
  before trying again.

[Disk slots and image protection](../../firmware/lib/emulation/diskimg.c) ·
[Altair controller](../../firmware/lib/emulation/floppy.c) ·
[Rev 6 disk and CP/M results](../../firmware/test/README)

## Upgrade an older SD card

Replace `BDOS.BIN` with the copy from your firmware checkout. If you have
a copy in both the root and your application directory, replace both or
keep a single copy in the root. Run `cpmhello.com` to check the runtime.

For a native program that includes the historical `filedma.asm`, migrate
the source to [z80ctrl.asm](../../guest/z80ctrl.asm). The old service at
`0x0B` exchanged FatFs objects with the guest. The current service at
`0x07` keeps the objects in firmware and returns one-byte handles. For
example, call `z8c_fat_open` with `HL` pointing to a zero-terminated
path and `A = FA_READ`, keep the returned handle from `B`, and then
pass it in `A` to `z8c_fat_read` and `z8c_fat_close`. On a successful
read, `BC` gives the number of bytes transferred. See
[cat.asm](../../guest/cat.asm) for the full error and EOF handling.

[Guest assembly calls](../../guest/REFERENCE.md#native-sd-files) ·
[Historical protocol record](../../firmware/test/README)

## Software and sample sessions

- z80ctrl is compatible with disk images from Peter Schorn's [AltairZ80 emulator](https://schorn.ch/altair_4.php). To start with, I recommend downloading [CP/M 2.2](https://schorn.ch/cpm/zip/cpm2.zip) from Peter Schorn's [website](https://schorn.ch/altair_4.php).  Copy cpm2.dsk to your SD card and run `boot cpm2.dsk` to boot it. You should get an `A>`.
- CP/M 2.2 disk images from the [Altair Clone](https://altairclone.com/downloads/cpm/CPM%202.2/) project will also work, but there's not much there that isn't already available from AltairZ80.
- The [Humongous CP/M Archive](http://www.classiccmp.org/cpmarchives/) has a massive collection of CP/M software including public domain software from the [Walnut Creek CP/M CD-ROM](http://www.classiccmp.org/cpmarchives/ftp.php?b=cpm/Software/WalnutCD).
- Commercial CP/M software is available on the [Retrocomputing Archive](http://www.retroarchive.org/).

### Standalone MBASIC

The original monitor tutorial used MBASIC to run CHASE from a FAT directory.

```
z80ctrl:/BASIC>dir
BASCOM.COM   BASCOM.HLP   BASCOM.SUB   BASCOM2.HLP  BASLIB.REL   BCLOAD
BLACKJAK.BAS BLACKJAK.COM BLACKJAK.INT BRUN.COM     CB80.COM     CB80.IRL
CB80.OV1     CB80.OV2     CB80.OV3     CB80.SUB     CBASE2.COM   CBASIC.COM
CBASIC.SUB   CBASXREF.COM CHASE.BAS    CRUN.COM     CRUN2.COM    DEMOGRAF.BAS
ELIZA.BAS    GRAPHCOM.BAS GRAPHR.BAS   GSXPREP.BAS  HAMURS.BAS   HORSE.BAS
KING4K.BAS   LANDER4K.BAS LIB.COM      LINK.COM     LK80.COM     MBASIC.COM
MBASIC45.COM MBASIC51.COM MBASIC52.COM MSTMND.BAS   OBSLIB.REL   RANTEST.ASC
RANTEST.BAS  RANTEST.COM  READ.ME      ROCKET.BAS   SAMPLE.BAS   SAMPLE.SUB
SIEVE.BAS    STARTREK.BAS TAXMAN.BAS   TRADE.BAS    TSTCIR.BAS   WUMPUS4K.BAS
XBASIC.COM   LIFE.BAS     DESCEND.BAS  MANDEL.BAS   RTC.BAS
59 item(s)
z80ctrl:/BASIC>mbasic chase
BASIC-80 Rev. 5.21
[CP/M Version]
Copyright 1977-1981 (C) by Microsoft
Created: 28-Jul-81
37944 Bytes free






THIS IS THE GAME OF CHASE
YOU ARE IN A HIGH VOLTAGE MAZE WITH FIVE
SECURITY MACHINES (+) TRYING TO DESTROY YOU (X).
YOU MUST MANEUVER THE SECURITY MACHINES INTO
THE HIGH VOLTAGE FENCE POSTS (O), OR INTO EACH OTHER
IN ORDER TO SURVIVE.   GOOD LUCK.

MOVES ARE:    1 2 3
              8 * 4     0  IS NO MOVE
              7 6 5     9  GIVE UP

 .  .  .  .  .  .  .  .  .  .

OOOOOOOOOOOOOOOOOOOO
O              +   O
O    O+    O    O  O       5 SECURITY MACHINES LEFT
OO   O    +    O   O
O      +           O
O        O     O   O
OX                 O            1 2 3
OO        OO       O            8 * 4     0  IS NO MOVE
OO          O O O+ O            7 6 5     9  GIVE UP
OOOOOOOOOOOOOOOOOOOO
MOVE? ^C
Break in 630
Ok
system

z80ctrl:/BASIC>
```

### SIMH CP/M 2.2

We will mount a CP/M 2.2 disk image from the SIMH project on A: and a secondary disk with some games on drive B:, then boot CP/M.

```
z80ctrl>mount 0 simh/cpm2.dsk
z80ctrl>mount 1 simh/games.dsk
z80ctrl>boot

64K CP/M Version 2.2 (SIMH ALTAIR 8800, BIOS V1.27, 2 HD, 02-May-2009)

A>
```

We can list the files on the drive, and run one of the programs:

```
A>dir
A: ASM      COM : BDOS     MAC : SYSCPM2  SUB : BOOT     MAC
A: SYSCPM2Z SUB : CBIOSX   MAC : CCP      MAC : CCPZ     MAC
A: CCPZ     TXT : CFGCCP   LIB : CFGCCPZ  LIB : COPY     COM
A: CPU      COM : CPU      MAC : CREF80   COM : DDT      COM
A: DDTZ     COM : MOVER    MAC : DO       COM : DSKBOOT  MAC
A: DUMP     COM : ED       COM : ELIZA    BAS : EX       MAC
A: EX       SUB : EX8080   COM : EXZ80ALL COM : EXZ80DOC COM
A: FORMAT   COM : GO       COM : HALT     COM : PRELIM   MAC
A: HDSKBOOT MAC : L80      COM : LADDER   COM : LADDER   DAT
A: LIB80    COM : LOAD     COM : LS       COM : LU       COM
A: M80      COM : MBASIC   COM : MC       SUB : MCC      SUB
A: MCCL     SUB : OTHELLO  COM : PIP      COM : EC8080   LIB
A: PRELIM   COM : ECZ80ALL LIB : RSETSIMH COM : RSETSIMH MAC
A: ECZ80DOC LIB : SID      COM : BOOT     COM : STAT     COM
A: SUBMIT   COM : SURVEY   COM : SURVEY   MAC : SPEED    COM
A: SYSCOPY  COM : URL      COM : TIMER    COM : TIMER    MAC
A: UNCR     COM : UNERA    COM : UNERA    MAC : USQ      COM
A: W        COM : WM       COM : WM       HLP : WORM     COM
A: XSUB     COM : ZAP      COM : ZSID     COM : ZTRAN4   COM
A: BOOTGEN  COM : DIF      COM : HDIR     COM : R        COM
A: SHOWSEC  COM : XFORMAT  COM

A>survey
                *** System Survey (June 82) ***

Drive A: 746K bytes in 103 files with 246K bytes remaining

Memory map:
0       8       16      24      32      40      48      56      64
|       |       |       |       |       |       |       |       |
 TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTCCCBBBB
T=TPA   C=CPM   B=BIOS or unassigned    R=ROM or bad
BIOS at F203    iobyte E5       drive 00        BDOS at E406

65535 Bytes RAM         0 Bytes ROM             58374 Bytes in TPA
0 Bytes Empty           65535 Total Active Bytes

Active I/O ports:
08 09 0A
10 11
5 Ports active

A>
```

Now we can switch to the B: drive and look at the files on the second disk we mounted.

```
B>dir
B: ADVT     DAT : ADVDDIA  SAV : ADVDDOM  SAV : ADVI     DAT
B: ADVI     PTR : ADVT     PTR : ADV      COM : CATCHUM  COM
B: CREDITS      : QT       ASM : QTERMR   PAT : QTERMW   PAT
B: README   1ST : CATCHUM  DAT : ROGUE    COM : WORTE    TXT
B: ROGUE    DOC : ROGUE    NOT : SCREEN   001 : SCREEN   002
B: SCREEN   003 : SCREEN   004 : SCREEN   005 : SCREEN   006
B: SCREEN   007 : SCREEN   008 : SCREEN   009 : SCREEN   010
B: SCREEN   011 : SCREEN   012 : SCREEN   013 : SCREEN   014
B: SCREEN   015 : SCREEN   016 : SCREEN   017 : SCREEN   018
B: SCREEN   019 : SCREEN   020 : SCREEN   021 : SCREEN   022
B: SCREEN   023 : SCREEN   024 : SCREEN   025 : SCREEN   026
B: SCREEN   027 : SCREEN   028 : SCREEN   029 : SCREEN   030
B: SCREEN   031 : SCREEN   032 : SCREEN   033 : SCREEN   034
B: SCREEN   035 : SCREEN   036 : SCREEN   037 : SCREEN   038
B: SCREEN   039 : SCREEN   040 : SCREEN   041 : SCREEN   042
B: SCREEN   043 : SCREEN   044 : SCREEN   045 : SCREEN   046
B: SCREEN   047 : SCREEN   048 : SCREEN   049 : SCREEN   050
B: WANDERER COM : WANDERER DOC : LADDER   COM : LADDER   DAT
B: WORM     COM
```

If we attempt to access a drive that has not been mounted, we will get a `Bad Sector` error:

```
B>c:
Bdos Err On C: Bad Sector
```
