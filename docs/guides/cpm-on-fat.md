# CP/M programs from the SD card

The most convenient way to run CP/M programs on z80ctrl is directly from the
SD card. Simply copy the .COM and other supporting files from the program to
a directory on your card and type the name of the program in the monitor.
It will run with access to the files in that directory on the A: drive. Since
CP/M doesn't support directories, you can only see the files in that
directory, but you can use the monitor’s `share` command to give other
directories their own drive letters.

## Run a standalone COM program

Start with the [z80ctrl Rev 6 package] that matches your firmware. Copy
**the contents of `sd_card/`** to the root of a FAT32 card. Leave
`zsdos.bin` in the root so programs in any directory can use it.

Run the supplied test program from the monitor. The greeting and the
return of the monitor prompt tell you the card is ready.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest.com
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

If you’re updating a card that used `bdos.bin`, install the matching
`zsdos.bin` in the root. If a program still won’t start, check its
directory for an older `zsdos.bin`. The monitor tries that copy first.

## BASIC games from the SD card

Try Bagels, a number-guessing game from Creative Computing. Download
[MBASIC] and the [BASIC games collection] to your computer.

Unpack the games into `/CCGAMES` on the card. Keep the
`DISK1` and `DISK2` directories separate because each has its own
`MENU.BAS`. Copy `MBASIC.COM` from the interpreter archive into
`/CCGAMES/DISK1`, alongside `BAGELS.BAS`.

At the monitor, start MBASIC. When the prompt changes to `Ok`, enter the
`RUN` command. Answer `YES` for the rules or `NO` to start guessing.

```text
z80ctrl:/>cd /CCGAMES/DISK1
z80ctrl:/CCGAMES/DISK1>mbasic.com
BASIC-85 Rev. 5.29
...
Ok
RUN "BAGELS.BAS"

                                BAGELS
...
WOULD YOU LIKE THE RULES (YES OR NO)? NO

O.K.  I HAVE A NUMBER IN MIND.
GUESS # 1     ? 123
PICO PICO
```

In this round, two digits are correct and both are in the wrong places.
When you finish, answer `NO` to playing again. At the games menu, enter
another game’s name or type `SYSTEM` to return to z80ctrl. Next time,
`RUN "MENU.BAS"` takes you straight to the menu.

### Write an SD card file from MBASIC

Start MBASIC again. The commands below create `BASNOTE.TXT`, write one
line, and close the file before returning to the monitor. Pick a new
filename if you already have a note you want to keep.

```text
z80ctrl:/CCGAMES/DISK1>mbasic.com
...
Ok
OPEN "O",1,"BASNOTE.TXT"
Ok
PRINT #1,"Hello from MBASIC."
Ok
CLOSE 1
Ok
SYSTEM

z80ctrl:/CCGAMES/DISK1>dir BASNOTE.TXT
BASNOTE.TXT
1 item(s)
```

On your computer you’ll find the note alongside `BAGELS.BAS`. For more
BASIC commands, see the [Microsoft BASIC-80 reference manual].

## Drive letters and FAT directories

To keep your work separate from the games, give another directory a CP/M
drive letter from `B:` through `H:`. For example, create `/WORK` if needed,
then share it as `B:` before starting MBASIC.

```text
z80ctrl:/CCGAMES/DISK1>mkdir /WORK
z80ctrl:/CCGAMES/DISK1>share B /WORK
mounted B: -> /WORK
z80ctrl:/CCGAMES/DISK1>share
B: /WORK (R/W)
```

Repeat the note example with `OPEN "O",1,"B:BASNOTE.TXT"`. After
`CLOSE 1` and `SYSTEM`, enter `dir /WORK` at the monitor to see the new
file. Use `unshare B` when you’re done. The files stay in `/WORK`.

Use CP/M filenames of up to eight characters plus a three-character
extension. Standalone programs start at user 0. Changing CP/M user areas
still shows the same files on each drive. Use separate directories when
you want separate sets of files.

## Find shared utilities

To use one copy of MBASIC with both games directories, move `MBASIC.COM`
from `/CCGAMES/DISK1` to `/TOOLS`. Set the [monitor search path] and
start the second disk’s menu.

```text
z80ctrl:/>path /TOOLS
z80ctrl:/>cd /CCGAMES/DISK2
z80ctrl:/CCGAMES/DISK2>mbasic menu.bas
```

The monitor finds MBASIC in `/TOOLS`, but drive `A:` is still
`/CCGAMES/DISK2`. Programs look for files in the current drive first.
Support files found through the search path open read-only. An explicit
drive letter, such as `B:BASNOTE.TXT`, selects that drive directly.

Enter `path` to see the list or `path ;` to clear it. To use the same
utilities after power-on, put `path /TOOLS` in `/AUTOEXEC.Z8C`.

## Program compatibility

Programs such as MBASIC and CP/M text editors can work directly with
files on the card. If a program needs a particular machine’s BIOS or
reads raw disk sectors, boot a matching [RomWBW][RomWBW boot guide] or
[AltairZ80 disk image][AltairZ80 disk images].

Many CP/M utilities copy whole 128-byte records. If you copy a binary back
to your computer, the last record may contain padding. Keep the original
byte count when the exact file size matters.

### File dates

Use ZXD to see when a file was last modified. COPY 1.73 can preserve that
time when copying a file. Enter `copy.com` at the monitor to select the
CP/M utility. LBREXT 3.6 can restore modification times from an archive.
For FILEDATE or DATSWEEP backups that depend on DateStamper, use a CP/M
disk image with DateStamper installed.

## CP/M software sources

- [Humongous CP/M Archive] and [Walnut Creek CP/M CD-ROM collection]
- [Retrocomputing Archive] and [CP/M project archive]
- [BASIC Computer Games, Microcomputer Edition (1978)]
- [Digital Research CP/M operating system manual]

For programs that use the z80ctrl clock or timer, see
[Read the clock in MBASIC or Turbo Pascal] and [Wait one second in MBASIC].

[z80ctrl Rev 6 package]: https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[MBASIC]:
  http://www.retroarchive.org/cpm/lang/mbasic.zip
[BASIC games collection]:
  http://www.retroarchive.org/cpm/games/ccgames.zip
[BASIC Computer Games, Microcomputer Edition (1978)]:
https://archive.org/details/Basic_Computer_Games_Microcomputer_Edition_1978_Creative_Computing
[Microsoft BASIC-80 reference manual]:
https://bitsavers.org/pdf/microsoft/cpm/Microsoft_BASIC-80_5.0_Reference_1979.pdf
[monitor search path]: monitor.md#find-programs-and-scripts
[Read the clock in MBASIC or Turbo Pascal]:
  ../reference/dma-and-byte-io.md#read-the-clock-in-mbasic
[Wait one second in MBASIC]:
  ../reference/dma-and-byte-io.md#wait-one-second-in-mbasic
[AltairZ80 disk images]: altairz80-disk-images.md
[RomWBW boot guide]: romwbw.md
[Humongous CP/M Archive]: http://www.classiccmp.org/cpmarchives/
[Walnut Creek CP/M CD-ROM collection]:
  http://www.classiccmp.org/cpmarchives/ftp.php?b=cpm/Software/WalnutCD
[Retrocomputing Archive]: http://www.retroarchive.org/
[CP/M project archive]: https://www.cpm.z80.de/
[Digital Research CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
