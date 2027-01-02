# CP/M programs from the SD card

The most convenient way to run CP/M programs on z80ctrl is directly from the
SD card. Simply copy the .COM and other supporting files from the program to
a directory on your card and type the name of the program in the monitor.
It will run with access to the files in that directory on the A: drive. Since
CP/M doesn't support directories, you can only see the files in that
directory, but you can use the monitor’s `share` command to give other
directories their own drive letters.

## Run a standalone COM program

Start with a [prepared SD card] that matches your firmware. Leave
`zsdos.bin` in the root so programs in any directory can use it.

Run the supplied test program from the monitor. The greeting and the
return of the monitor prompt tell you the card is ready.

```text
Z:\>cd /TESTS
Z:\TESTS>cpmtest.com
CP/M BDOS is ready.

Z:\TESTS>
```

If the program won’t start, check its directory for an older `zsdos.bin`.
The monitor tries that copy first. If you’ve updated the firmware, [upgrade
the card] to match.

## BASIC games from the SD card

Try Bagels, a number-guessing game from Creative Computing. The prepared card
already includes `MBASIC.COM` (Rev. 5.21) in `/TOOLS` and the bundled
[BASIC games collection] in `/GAMES/CCGAMES`. All 102 games share that
directory, with `MENU.BAS` selecting page 1 (`MENU1.BAS`, 52 games) or page 2
(`MENU2.BAS`, 50 games). With `/AUTOEXEC.Z8C` setting
`path /TOOLS;/DEV/Z80ASM`, you can launch `mbasic` from `/GAMES/CCGAMES`.

At the monitor, start MBASIC. When the prompt changes to `Ok`, enter the
`RUN` command. Answer `YES` for the rules or `NO` to start guessing.

```text
Z:\>cd /GAMES/CCGAMES
Z:\GAMES\CCGAMES>mbasic.com
BASIC-80 Rev. 5.21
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
When you finish, answer `NO` to playing again. At the games menu, choose a
page (`1` or `2`), enter another game’s name, or enter `Q` (or `SYSTEM`) to
return to z80ctrl. Next time, `RUN "MENU.BAS"` takes you straight to the menu.

### Write an SD card file from MBASIC

Start MBASIC again. The commands below create `BASNOTE.TXT`, write one
line, and close the file before returning to the monitor. Pick a new
filename if you already have a note you want to keep.

```text
Z:\GAMES\CCGAMES>mbasic.com
...
Ok
OPEN "O",1,"BASNOTE.TXT"
Ok
PRINT #1,"Hello from MBASIC."
Ok
CLOSE 1
Ok
SYSTEM

Z:\GAMES\CCGAMES>dir BASNOTE.TXT
 Directory of Z:\GAMES\CCGAMES

BASNOTE  TXT      ... 01-01-26 12:00p
      1 file(s)      ... bytes
      0 dir(s)  ... KiB free
```

On your computer you’ll find the note alongside `BAGELS.BAS`. For more
BASIC commands, see the [Microsoft BASIC-80 reference manual].

## Drive letters and FAT directories

To keep your work separate from the games, give another directory a CP/M
drive letter from `B:` through `H:`. For example, create `/WORK` if needed,
then share it as `B:` before starting MBASIC.

```text
Z:\GAMES\CCGAMES>mkdir /WORK
Z:\GAMES\CCGAMES>share B /WORK
mounted B: -> /WORK
Z:\GAMES\CCGAMES>share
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

The prepared card already keeps `MBASIC.COM` in `/TOOLS` and sets the
[monitor search path] in `/AUTOEXEC.Z8C`, so you can run the games menu
without copying `MBASIC.COM` into `/GAMES/CCGAMES`.

```text
Z:\>path /TOOLS
Z:\>cd /GAMES/CCGAMES
Z:\GAMES\CCGAMES>mbasic menu.bas
```

The monitor finds MBASIC in `/TOOLS`, but drive `A:` is still
`/GAMES/CCGAMES`. Programs look for files in the current drive first.
Support files found through the search path open read-only. An explicit
drive letter, such as `B:BASNOTE.TXT`, selects that drive directly.

To keep the default utilities available after power-on, the prepared card
ships `/AUTOEXEC.Z8C` with `path /TOOLS;/DEV/Z80ASM`. Enter `path` to see the
list or `path ;` to clear it.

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

To write your own programs that use the z80ctrl clock or timer, see [Use the
clock and timer from BASIC and Pascal].

[BASIC games collection]:
  http://www.retroarchive.org/cpm/games/ccgames.zip
[BASIC Computer Games, Microcomputer Edition (1978)]:
https://archive.org/details/Basic_Computer_Games_Microcomputer_Edition_1978_Creative_Computing
[Microsoft BASIC-80 reference manual]:
https://bitsavers.org/pdf/microsoft/cpm/Microsoft_BASIC-80_5.0_Reference_1979.pdf
[monitor search path]: monitor.md#find-programs-and-scripts
[Use the clock and timer from BASIC and Pascal]: basic-and-pascal.md
[prepared SD card]: sd-card.md
[upgrade the card]: sd-card.md#upgrade-an-existing-card
[AltairZ80 disk images]: altairz80-disk-images.md
[RomWBW boot guide]: romwbw.md
[Humongous CP/M Archive]: http://www.classiccmp.org/cpmarchives/
[Walnut Creek CP/M CD-ROM collection]:
  http://www.classiccmp.org/cpmarchives/ftp.php?b=cpm/Software/WalnutCD
[Retrocomputing Archive]: http://www.retroarchive.org/
[CP/M project archive]: https://www.cpm.z80.de/
[Digital Research CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
