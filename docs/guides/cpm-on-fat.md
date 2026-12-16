# Running CP/M programs directly

The most convenient way to run CP/M programs on z80ctrl is to run them directly
from the monitor. Simply copy the .COM and other supporting files from the
program to a directory on your SD card and type the name of the program in the
monitor. It will run with access to the files in that directory on the A:
drive. Since CP/M doesn't support directories, you can only see the files in
that directory, but you can use the monitor’s `share` command to give other
directories their own drive letters.

The stock Rev 6 firmware has both AVR BDOS and CP/NET. If you build with BDOS
alone, you can still share directories on B: through H: and keep utilities
on the monitor's search path. If you turn BDOS off (`FEAT_BDOS_FAT=0`), you'll
need to boot a CP/M disk image to run a .COM file. [Firmware feature switches]

## Run a standalone COM program

Copy the [SD-card files] from the same Rev 6 package as your firmware to the
root of the card. If you [build locally], copy the contents of the prepared SD
card directory to the card.

- `/zsdos.bin` supplies the runtime that CP/M programs share.
- `/tests/cpmtest.com` checks that the CP/M program can call BDOS.

With the card in the board, type these commands at the monitor.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest.com
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

When you typed the filename, the monitor loaded the program at `0100h` and set
up the BDOS runtime with its kernel at `F100h`. You can leave `zsdos.bin` in
the root and start a CP/M program from another directory on the card.

## BASIC games from the SD card

MBASIC is Microsoft's BASIC interpreter for CP/M. Let's use it to play Bagels,
a number-guessing game from Creative Computing's collection. The interpreter is
a CP/M program you start from the monitor. Once you're in BASIC, you can run
any of the games you've copied to the same directory.

- [mbasic.zip from the RetroArchive programming collection]
- [ccgames.zip from the RetroArchive games collection]
- [BASIC Computer Games, Microcomputer Edition (1978)] at the Internet Archive

1. Create `/CCGAMES` on the SD card and unpack the `DISK1` and `DISK2`
   directories from `ccgames.zip` into it. Extract `MBASIC.COM` from
   `mbasic.zip` and copy it into both `/CCGAMES/DISK1` and `/CCGAMES/DISK2`.
   Each directory has its own `MENU.BAS`, and `DISK1` also contains
   `BAGELS.BAS`. Keep `zsdos.bin` in the root of the card.

2. Put the card back in z80ctrl. At the monitor, change to `/CCGAMES/DISK1` and
   start the interpreter.

   ```text
   z80ctrl:/>cd /CCGAMES/DISK1
   z80ctrl:/CCGAMES/DISK1>mbasic.com
   BASIC-85 Rev. 5.29
   [CP/M Version]
   Copyright 1985-1986  ©  by Microsoft
   Created: 28-Jul-85
   36152 Bytes free
   Ok
   ```

   MBASIC sees the files in `/CCGAMES/DISK1` on drive `A:`. To play the second
   disk's games, start `mbasic.com` from `/CCGAMES/DISK2`.

3. At the `Ok` prompt, type `RUN "BAGELS.BAS"`. You can answer `YES` to read
   the rules. This round skips the rules and starts with a guess of `123`.
   `PICO PICO` means two of those digits are right and both are in the wrong
   places. This round ends on the second guess.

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

4. When you finish the round, answer `NO` when asked if you'd like to play
   again. Bagels goes back to `MENU.BAS`, where you can type the name of
   another game or enter `SYSTEM` to return to the z80ctrl monitor. Next time
   you start MBASIC, you can get straight to that menu with `RUN "MENU.BAS"`.

   ```text
   PLAY AGAIN (YES OR NO)? NO

   A 1 POINT BAGELS BUFF!!
   HOPE YOU HAD FUN.  BYE.

                           GAMES MENU
                           ==========

   ...

   Enter the name of your selection: SYSTEM

   z80ctrl:/CCGAMES/DISK1>
   ```

### Write an SD card file from MBASIC

The game read its program from the SD card. You can write files to the same
directory from BASIC. Back at the monitor, start `mbasic.com` again. Use
another filename if you already have a `BASNOTE.TXT` you'd like to keep.

```text
z80ctrl:/CCGAMES/DISK1>mbasic.com
BASIC-85 Rev. 5.29
[CP/M Version]
Copyright 1985-1986  ©  by Microsoft
Created: 28-Jul-85
36152 Bytes free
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
z80ctrl:/CCGAMES/DISK1>
```

`OPEN` opens the file for output, `PRINT #1` writes a line, and `CLOSE` closes
it. `SYSTEM` takes you back to the monitor. When you put the card back in your
computer, you'll find `BASNOTE.TXT` alongside `MBASIC.COM` and the games.

- [Microsoft BASIC-80 reference manual]

## Reading the clock from BASIC or Pascal

Read seconds first. That one read saves the whole date and time so a minute or
day change between reads can't mix two readings. Write the field number to port
5 and read its binary value from port 6. Use selectors 0, 1 and 2 for seconds,
minutes and hours. Continue with 3, 4 and 5 for day, month and year. Reading
seconds again refreshes all the fields. Both the DS1302 and DS1306 work the
same way.

### MBASIC

Save this program as `CLOCK.BAS` alongside `MBASIC.COM`. From that directory at
the monitor, run `mbasic clock.bas`.

```basic
10 OUT 5,0: S=INP(6)
20 OUT 5,1: M=INP(6)
30 OUT 5,2: H=INP(6)
40 PRINT H; M; S
50 SYSTEM
```

### Turbo Pascal

Save this program as `CLOCK.PAS` in your Turbo Pascal directory. Start `turbo`
from that directory, choose Run and enter `CLOCK` when prompted for the work
file.

```pascal
program Clock;
var h, m, s: byte;
begin
  Port[5] := 0; s := Port[6];
  Port[5] := 1; m := Port[6];
  Port[5] := 2; h := Port[6];
  WriteLn(h, ':', m, ':', s)
end.
```

To set the clock, write the fields in reverse order and **write seconds last**.
That last write sets the whole calendar. Keep reads and writes separate. See
[RTC port access] for field ranges and battery-backed RAM.

## Waiting one second in MBASIC

The board timer runs at 50 Hz even without an RTC. Save this as `TICKS.BAS`
alongside `MBASIC.COM` and run `mbasic ticks.bas` from the monitor. The program
prints the elapsed number of ticks.

```basic
10 OUT 5,17
20 T=INP(6)
30 D=(INP(6)-T+256) MOD 256
40 IF D<50 THEN 30
50 PRINT D;"ticks"
60 SYSTEM
```

Line 10 selects the low byte of the [tick counter] using decimal 17
(hexadecimal `11h`). Line 30 samples it again on each pass. Adding 256 before
taking the remainder keeps the difference positive when the byte wraps from 255
to 0. For waits of 256 ticks or longer, use more counter bytes.

## Drive letters and FAT directories

Drive `A:` is the directory you started the program from. Its absolute path can
be up to 39 characters. If you'd like to keep your data on a separate drive,
you can create a directory called `WORK` and make it available as `B:` before
you start the program. Type `share` on its own to list the assignments.

```text
z80ctrl:/CCGAMES/DISK1>mkdir /WORK
z80ctrl:/CCGAMES/DISK1>share B /WORK
mounted B: -> /WORK
z80ctrl:/CCGAMES/DISK1>share
B: /WORK (R/W)
z80ctrl:/CCGAMES/DISK1>
```

Now a file the program saves on `B:` will turn up in `/WORK`. You can use
drives `B:` through `H:` this way. Use 8.3 filenames. When you're through with
the assignment, remove it at the monitor.

```text
z80ctrl:/CCGAMES/DISK1>unshare B
unmounted B:
z80ctrl:/CCGAMES/DISK1>
```

## Users, utilities, and dates

All user numbers from 0 through 31 share each drive’s files. For example,
`cpmuser 3` starts the next COM as user 3. It opens the same `NOTES.TXT` that
user 0 opens, and deleting the file removes it for both.

### Find shared utilities

The utility search path starts empty. Use the monitor’s `path` command to set
the directories to search for shared programs and support files. To search
`/ZSDOS` and then `/TOOLS`, enter the directories on one line without spaces.

```text
z80ctrl:/>path /ZSDOS;/TOOLS
z80ctrl:/>path
/ZSDOS;/TOOLS
z80ctrl:/>
```

Use `path ;` to clear the list. Each new `path` setting replaces the whole
list. Put your chosen command in `/AUTOEXEC.Z8C` to apply it at power-on.

Local commands take precedence. Starting a shared COM keeps your current
directory as drive `A:`. When the program opens a support file by name, BDOS
checks the current drive first, then the search list. Files opened through the
list are read-only. An explicit drive letter bypasses the list, and new files
go on the selected drive. Set the search list from the monitor. ZPATH’s native
ZSDOS drive/user list has no effect here.

### File dates

ZXD shows the FAT modification date and time to the minute. COPY 1.73 can
preserve that time when copying, and LBREXT 3.6 can restore it from an archive.
Standalone ZSDOS accepts modification dates from 1980 through
2077. Ordinary FAT writes take their timestamps from the board clock,
which supports 2000 through 2077.

ZXD reads the stamps in directory listings. COPY and LBREXT use ZSDOS function
103 to set the modification time. Function 102 is unsupported. For FILEDATE or
date-based backups with DATSWEEP, use a disk image with DateStamper installed.
Programs that need creation or access dates or direct access to directory
sectors also need a disk-image environment.

## Program compatibility

CP/M reads and writes 128-byte records. A read of a short final record fills
the remaining bytes with `1Ah`. Record-based copies can include that padding in
the destination. Exact-name opens can find files beyond the 768 extents visible
in a standalone directory search.

CP/M tools see a fixed 8 MiB drive geometry. FAT determines how much data the
card can actually store. The reported allocation block numbers are relative to
each file, so a CP/M disk checker can report false cross-links.

If a program needs a particular machine's BIOS or reads disk sectors directly,
it needs more than BDOS can provide. You can run a full copy of CP/M on z80ctrl
by booting a disk image.

- [AltairZ80 disk images]
- [RomWBW boot guide]
- [Standalone BDOS reference]

## Upgrade an older SD card

If you're upgrading from a card that has `bdos.bin`, the new monitor looks for
a file called `zsdos.bin`. Copy `sd_card/zsdos.bin` from the same Rev 6 ZIP as
the firmware to the root of your card.

If a program still won't start, look in its own directory. The monitor tries
that directory first, so an old copy of `zsdos.bin` there takes precedence over
the one you just installed. It stops if the first copy has a bad header, load
address or size, or if the COM program would overlap it. Update the local copy
or move it aside, then try `cpmtest.com` again. You can keep a single copy in
the root for all your programs.

To assemble the runtime yourself, follow the [guest build instructions]. Copy
`guest/build/platformio/zsdos.bin` to the root of the SD card.

## CP/M software sources

- [Humongous CP/M Archive]
- [Walnut Creek CP/M CD-ROM collection]
- [Retrocomputing Archive]
- [CP/M project archive]
- [Digital Research CP/M operating system manual]

[Firmware feature switches]: firmware-installation.md#select-firmware-features
[SD-card files]: ../../guest/README.md#get-the-guest-binaries
[build locally]: ../../guest/README.md#build-the-guest-software
[mbasic.zip from the RetroArchive programming collection]:
  http://www.retroarchive.org/cpm/lang/mbasic.zip
[ccgames.zip from the RetroArchive games collection]:
  http://www.retroarchive.org/cpm/games/ccgames.zip
[BASIC Computer Games, Microcomputer Edition (1978)]:
https://archive.org/details/Basic_Computer_Games_Microcomputer_Edition_1978_Creative_Computing
[Microsoft BASIC-80 reference manual]:
https://bitsavers.org/pdf/microsoft/cpm/Microsoft_BASIC-80_5.0_Reference_1979.pdf
[RTC port access]: ../reference/dma-and-byte-io.md#rtc-port-access
[tick counter]: ../reference/dma-and-byte-io.md#timer-port-access
[AltairZ80 disk images]: altairz80-disk-images.md
[RomWBW boot guide]: romwbw.md
[Standalone BDOS reference]: ../reference/dma-and-byte-io.md#standalone-zsdos
[guest build instructions]: ../../guest/README.md#build-the-guest-software
[Humongous CP/M Archive]: http://www.classiccmp.org/cpmarchives/
[Walnut Creek CP/M CD-ROM collection]:
  http://www.classiccmp.org/cpmarchives/ftp.php?b=cpm/Software/WalnutCD
[Retrocomputing Archive]: http://www.retroarchive.org/
[CP/M project archive]: https://www.cpm.z80.de/
[Digital Research CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
