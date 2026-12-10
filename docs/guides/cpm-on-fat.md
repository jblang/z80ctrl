# Running CP/M programs directly

The most convenient way to run CP/M programs on z80ctrl is to run
them directly from the monitor. Simply copy the .COM and other
supporting files from the program to a directory on your SD card and
type the name of the program in the monitor. It will run with access
to the files in that directory on the A: drive. Since CP/M doesn't
support directories, you can only see the files in that directory,
but it's possible to mount other directories on other drive letters
(more on that later).

## Run a standalone COM program

Copy the [SD-card files](../../guest/README.md#get-the-guest-binaries) from
the same Rev 6 package as your firmware to the root of the card. If you
[build locally](../../guest/README.md#build-the-guest-software), copy the
contents of the prepared SD card directory to the card.

- `/bdos.bin` supplies the runtime that CP/M programs share.
- `/tests/cpmtest.com` checks that the CP/M program can call BDOS.

With the card in the board, type these commands at the monitor.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest.com
CP/M BDOS is ready.
breaking due to halt signal

z80ctrl:/TESTS>
```

The monitor loaded the program at `0100h` and the BDOS runtime at
`FA00h`. You can leave `bdos.bin` in the root and run programs from any
directory on the card.

## BASIC games from the SD card

MBASIC is Microsoft's BASIC interpreter for CP/M. Let's use it to play
Bagels, a number-guessing game from Creative Computing's collection.
The interpreter is a CP/M program you start from the monitor. Once
you're in BASIC, you can run any of the games you've copied to the same
directory.

- [mbasic.zip from the RetroArchive programming collection](http://www.retroarchive.org/cpm/lang/mbasic.zip)
- [ccgames.zip from the RetroArchive games collection](http://www.retroarchive.org/cpm/games/ccgames.zip)
- [BASIC Computer Games, Microcomputer Edition (1978) at the Internet Archive](https://archive.org/details/Basic_Computer_Games_Microcomputer_Edition_1978_Creative_Computing)

1. Create `/CCGAMES` on the SD card and unpack the `DISK1` and `DISK2`
   directories from `ccgames.zip` into it. Extract `MBASIC.COM` from
   `mbasic.zip` and copy it into both `/CCGAMES/DISK1` and
   `/CCGAMES/DISK2`. Each directory has its own `MENU.BAS`, and
   `DISK1` also contains `BAGELS.BAS`. Keep `bdos.bin` in the root of
   the card.

2. Put the card back in z80ctrl. At the monitor, change to
   `/CCGAMES/DISK1` and start the interpreter.

   ```text
   z80ctrl:/>cd /CCGAMES/DISK1
   z80ctrl:/CCGAMES/DISK1>mbasic.com
   BASIC-85 Rev. 5.29
   [CP/M Version]
   Copyright 1985-1986  ©  by Microsoft
   Created: 28-Jul-85
   38456 Bytes free
   Ok
   ```

   MBASIC sees the files in `/CCGAMES/DISK1` on drive `A:`. To play
   the second disk's games, start `mbasic.com` from `/CCGAMES/DISK2`.

3. At the `Ok` prompt, type `RUN "BAGELS.BAS"`. You can answer `YES`
   to read the rules. This round skips the rules and starts with a
   guess of `123`. `PICO PICO` means two of those digits are right and
   both are in the wrong places. This round ends on the second guess.

   ```text
   Ok
   RUN "BAGELS.BAS"

                                   BAGELS

                 CREATIVE COMPUTING  MORRISTOWN, NEW JERSEY

   WOULD YOU LIKE THE RULES (YES OR NO)? NO

   O.K.  I HAVE A NUMBER IN MIND.
   GUESS # 1     ? 123
   PICO PICO
   GUESS # 2     ? 235
   YOU GOT IT!!!
   ```

4. When you finish the round, answer `NO` when asked if you'd like to
   play again. Bagels goes back to `MENU.BAS`, where you can type the
   name of another game or enter `SYSTEM` to return to the z80ctrl
   monitor. Next time you start MBASIC, you can get straight to that
   menu with `RUN "MENU.BAS"`.

   ```text
   PLAY AGAIN (YES OR NO)? NO

   A 1 POINT BAGELS BUFF!!
   HOPE YOU HAD FUN.  BYE.

                           GAMES MENU
                           ==========

   ...

   Enter the name of your selection: SYSTEM
   breaking due to halt signal

   z80ctrl:/CCGAMES/DISK1>
   ```

### Write an SD card file from MBASIC

The game read its program from the SD card. You can write files to the
same directory from BASIC. Back at the monitor, start `mbasic.com`
again. Use another filename if you already have a `BASNOTE.TXT` you'd
like to keep.

```text
z80ctrl:/CCGAMES/DISK1>mbasic.com
BASIC-85 Rev. 5.29
[CP/M Version]
Copyright 1985-1986  ©  by Microsoft
Created: 28-Jul-85
38456 Bytes free
Ok
OPEN "O",1,"BASNOTE.TXT"
Ok
PRINT #1,"Hello from MBASIC."
Ok
CLOSE 1
Ok
SYSTEM
breaking due to halt signal

z80ctrl:/CCGAMES/DISK1>dir BASNOTE.TXT
BASNOTE.TXT
1 item(s)
z80ctrl:/CCGAMES/DISK1>
```

`OPEN` opens the file for output, `PRINT #1` writes a line, and `CLOSE`
closes it. `SYSTEM` takes you back to the monitor. When you put the card
back in your computer, you'll find `BASNOTE.TXT` alongside `MBASIC.COM`
and the games.

- [Microsoft BASIC-80 reference manual](https://bitsavers.org/pdf/microsoft/cpm/Microsoft_BASIC-80_5.0_Reference_1979.pdf)

## Drive letters and FAT directories

A program sees whichever directory you started it from as drive `A:`.
If you'd like to keep your data on a separate drive, you can create a
directory called `WORK` and make it available as `B:` before you start
the program. Type `netmount` on its own to list the assignments.

```text
z80ctrl:/CCGAMES/DISK1>mkdir /WORK
z80ctrl:/CCGAMES/DISK1>netmount B /WORK
mounted B: -> /WORK
z80ctrl:/CCGAMES/DISK1>netmount
B: /WORK (R/W)
z80ctrl:/CCGAMES/DISK1>
```

Now a file the program saves on `B:` will turn up in `/WORK`. You can
use drives `B:` through `H:` this way. Use CP/M user area 0 and 8.3
filenames. When you're through with the assignment, remove it at the
monitor.

```text
z80ctrl:/CCGAMES/DISK1>netunmount B
unmounted B:
z80ctrl:/CCGAMES/DISK1>
```

## Program compatibility

If a program needs a particular machine's BIOS or reads disk sectors
directly, it needs more than BDOS can provide. You can run a full copy
of CP/M on z80ctrl by booting a disk image.

- [SIMH and Altair disk images](simh-disk-images.md)
- [RomWBW boot guide](romwbw.md)
- [Standalone BDOS reference](../reference/dma-and-byte-io.md#standalone-bdos-0x50)

## Upgrade an older SD card

When you update the firmware from the Rev 6 ZIP, copy `sd_card/bdos.bin`
from that ZIP to the root of the card. The monitor looks in the program's
directory first, then in the root.
If you have an old copy alongside an application, update that copy too,
or just keep one copy in the root. You can run `cpmtest.com` again to
try it out.

To assemble the runtime yourself, follow the
[guest build instructions](../../guest/README.md#build-the-guest-software).
The build produces `bdos.bin` in `guest/build/z80asm/` or
`guest/build/sjasmplus/`. Copy that file to the root of the SD card.

## CP/M software sources

- [Humongous CP/M Archive](http://www.classiccmp.org/cpmarchives/)
- [Walnut Creek CP/M CD-ROM collection](http://www.classiccmp.org/cpmarchives/ftp.php?b=cpm/Software/WalnutCD)
- [Retrocomputing Archive](http://www.retroarchive.org/)
- [CP/M project archive](https://www.cpm.z80.de/)
- [Digital Research CP/M operating system manual](https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm)
