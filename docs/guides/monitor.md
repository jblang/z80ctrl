# z80ctrl monitor user guide

When you turn on the board, the z80ctrl monitor greets you on the serial
console. From its prompt you can see what's on the SD card, run a program, or
stop the Z80 to see what it's doing. Type `help` for a list of the commands
your board supports. In the examples below, you type the commands after the `>`
prompt.

## Run your first program

Once you have a [working serial console], copy `sd_card/examples/greet.prg`
from the [latest package] to the root of a FAT32 SD card. Start the board with
the card in place. At the monitor, enter `dir /GREET.PRG` to check that the
file is there.

Then type `greet` to run it. The program prints a greeting and executes a Z80
`HALT` instruction to return to the monitor.

```text
z80ctrl:\>dir /GREET.PRG
2026-01-01 12:00 ----a      128 GREET.PRG
1 item(s), 128 byte(s)
... KiB free
z80ctrl:\>greet
Hello from my program!
z80ctrl:\>
```

Keep `GREET.PRG` on the card for the next examples. If you need to stop a
running program yourself, press **Ctrl+]**. The monitor returns quietly.
**Ctrl+C** goes to the running program. The stopped guest retains its
open files and pending control replies. Enter `run` to resume or `reset`
to end its session.

If the monitor lists the file but the program hangs, check that your RAM board
responds at `0000h` and that J4 is in the All I/O addresses position used for
initial setup.

- [Monitor command reference]
- [Classic jumper settings]
- [Console and SD card troubleshooting]

## File management

Make a directory called `/TEMP` and copy `GREET.PRG` into it. Start with the
original file in the root of the card and choose a directory name that doesn't
already exist. After `cd`, the prompt shows where you are, and `dir` lists the
files there.

```text
z80ctrl:\>mkdir /TEMP
z80ctrl:\>copy /GREET.PRG /TEMP/GREET.PRG
z80ctrl:\>cd /TEMP
z80ctrl:\TEMP>ls
GREET.PRG
1 item(s)
z80ctrl:\TEMP>
```

Rename the copy, then delete it. Once the directory is empty, `dir` prints
`file not found`. Go back to the root to remove the directory.

```text
z80ctrl:\TEMP>ren GREET.PRG DEMO.PRG
z80ctrl:\TEMP>ls
DEMO.PRG
1 item(s)
z80ctrl:\TEMP>del DEMO.PRG
z80ctrl:\TEMP>dir
file not found
z80ctrl:\TEMP>cd /
z80ctrl:\>rd /TEMP
z80ctrl:\>
```

Press **Ctrl+C** to stop a long listing, `more`/`type /p`/`cat -m` pager,
`deltree`/`rm -r`, memory dump, or `cat` command. If a script started the
command, the monitor skips the rest of the script. While you’re typing a
command, **Ctrl+C** cancels the line.

Use `dir` for detailed listings (with `/w`, `/a`, `/p`, and `/o...` sorting),
`ls` for wide sorted listings (with `-l`, `-a`, `-m`, `-S`, `-t`, `-r`, and
`-U`), `more` for paged viewing, `attrib` for FAT attributes, `touch` for
timestamps, `df` for free space, `deltree` or `rm -r` for nested directories
(with confirmation), and `sync` before removing an SD card. On reinsertion,
the monitor automatically detects the change and remounts.

- [File and directory command reference]

### Transfer a file over serial

#### Send from Minicom with ZMODEM

You can send files from Minicom at an empty monitor prompt without typing a
receive command. Minicom's `sz` program sends `rz` and Return for you. Install
`lrzsz` on the host if you don't already have `sz`.

Set up Minicom once for this connection.

1. Press **Ctrl+A** then **O**. In **File transfer protocols**, change the
   **upload** entry for ZMODEM to `sz -vv -b -w 1024`.
2. In **Serial port setup**, turn off hardware and software flow control. Save
   the configuration.

The `-w 1024` setting keeps Minicom from sending data faster than z80ctrl
can save it. If the monitor cancels an upload, check this setting first.

At the monitor, use `cd` to select the destination directory. Leave the prompt
empty, press **Ctrl+A** then **S**, choose **zmodem**, and select one or more
files. Use plain filenames without spaces or paths and with at most one dot
separating the name and extension.

The monitor keeps the first eight characters of the name and the first three of
the extension. For example, `developer.md` becomes `DEVELOPE.MD`. If any names
were shortened, the monitor prints a warning after the batch. If two names
shorten to the same 8.3 name, the first file wins. The monitor skips any file
whose destination already exists and reports skips separately. Use `dir` to
check the saved names. To cancel a transfer, use Minicom’s cancel
command. Check for a partial file before retrying.

#### Send to Minicom with ZMODEM

Install `lrzsz` on the host and enable automatic ZMODEM downloads in Minicom.
At the monitor prompt, enter `sz TEST.COM` to send a file from the SD card. To
send several files in one transfer, list their paths on the same line.

```text
z80ctrl:\>sz TEST.COM EMPTY BLOCK.BIN
```

Minicom starts `rz` automatically and saves the files in its download
directory. Only the filename goes to the host, so directory paths on the SD
card stay local. Minicom handles duplicate filenames.
The `-w 1024` setting applies only to uploads from Minicom.

- [Serial transfer command reference]

### Find programs and scripts

Use `path` to run programs and scripts from another directory without
changing where they look for data files. For example, with `GREET.PRG`
at the SD root, try these commands from the root.

```text
z80ctrl:\>path /
z80ctrl:\>cd /SIMH
z80ctrl:\SIMH>greet
Hello from my program!
z80ctrl:\SIMH>cd /
z80ctrl:\>path ;
```

The monitor checks built-ins and local files first. Use `path /TOOLS;/SCRIPTS`
to search two directories in order. Enter `path` to see the list or
`path ;` to clear it. See the [lookup order] when files share a name.

### Write scripts

A monitor script runs commands from a plain-text file, one command per line.
If you’ve set up the [AltairZ80 disk images], you can boot CP/M with a
single command. Save these two lines as `/SIMH/BOOT.Z8C` on the card.

```text
mount B: /SIMH/app.dsk
boot /SIMH/cpm2.dsk
```

At the monitor, enter `/SIMH/BOOT.Z8C`. If `/SIMH` is on your search path,
enter `boot.z8c` to distinguish the script from the built-in `boot` command.
For names that don't match a built-in or program, you can omit `.Z8C`,
`.SUB`, or `.BAT` (or invoke any script with `do <script> [args...]`).
Scripts run quietly by default; use `defecho on` to change the default or
`echo_on`/`echo_off` inside a script to override it locally. Scripts accept
`$1`–`$9` (or `%1`–`%9`) positional parameters, `echo`, `pause`, `rem`/`;`
comments, and (with `FEAT_SCRIPT_FLOW=1`) `:label`, `goto`, single-line
`if`, and `exit`/`return`. The script above mounts the application disk on
`B:` and boots CP/M from the system disk on `A:`.

Relative paths in scripts start in the monitor's current directory. The
absolute paths in this example also work if you save the script as
`/AUTOEXEC.Z8C` to boot CP/M automatically at startup.

- [Script command reference]

## Memory and program loading

When you type `greet`, the monitor reads the six-byte PRG header, selects
the requested RAM banks, copies the rest of the file into RAM, and starts
the Z80 at the load address. You can also load and run separately to look
at the program before it runs.

Here's how to load the same copy of `GREET.PRG` by hand. Its load address is
`1000h`, so these commands overwrite the program area starting there. The `6`
at the end of `loadbin` skips the six-byte header. The monitor
takes addresses, offsets, and byte values in hexadecimal.

```text
z80ctrl:\>base 0
z80ctrl:\>loadbin 1000 /GREET.PRG 6
z80ctrl:\>dump 1000 1005
ADDR   +0 +1 +2 +3  +4 +5 +6 +7  +8 +9 +A +B  +C +D +E +F   0123456789ABCDEF
01000  31 FF FF 21  16 14 CD 7E  10 76 3E 01  D3 05 DB 05   1..!...~.v>.....
z80ctrl:\>
```

`base 0` selects the initial RAM mapping on firmware with banking support. The
dump starts with `31 FF FF`, which encodes `LD SP,FFFFh`. Use `disasm` to see
the first two instructions, then run the loaded program. The address in
the second instruction points to the greeting and may vary between builds.

```text
z80ctrl:\>disasm 1000 1003
01000 31 ff ff    1..  ld sp, 0ffffh
01003 21 16 14    !..  ld hl, 1416h
z80ctrl:\>run 1000
Hello from my program!
z80ctrl:\>
```

You can paste an Intel HEX record right at the prompt. Press **Enter** to write
the bytes at the address in the record. This example writes `12 AB CD` at
`1234h` relative to the current `base`, then reads them back with `savehex`.

```text
z80ctrl:\>:0312340012ABCD2D
z80ctrl:\>savehex 1234 1236
:0312340012ABCD2D
:00000001FF
z80ctrl:\>
```

You can paste an extended address record to change banks. On a board with 512
KiB of RAM, the following example sets the usual base to `10000h`, switches to
`20000h` and writes three bytes at `21234h`. The end-of-file record restores
the last base you set with `base`.

```text
z80ctrl:\>base 10000
z80ctrl:\>:020000040002F8
z80ctrl:\>base
current base address is 20000
z80ctrl:\>:03123400ABCDEF50
z80ctrl:\>:00000001FF
z80ctrl:\>base
current base address is 10000
z80ctrl:\>
```

For several lines, type `loadhex` before pasting. The console accepts 79
characters per line, enough for 34 data bytes. If a line is longer, the monitor
discards it. Use `loadhex FILE.HEX` on the SD card for records with up to 255
data bytes. Either way, the monitor reports the physical address range it wrote
and restores the base that was active when you started `loadhex`. Select the
program's bank with `base` before you run it.

- [Memory command reference]
- [Native z80ctrl programming]

## Debugging

Let’s stop `GREET.PRG` at its first instruction. Select the original bank
and reload the program in case you tried the Intel HEX examples. Clear any
old address breakpoints and watches, then set a breakpoint on the first
instruction fetch at `1000h`.

```text
z80ctrl:\>base 0
z80ctrl:\>loadbin 1000 /GREET.PRG 6
z80ctrl:\>break off
z80ctrl:\>watch off
z80ctrl:\>break opfetch 1000
z80ctrl:\>debug 1000
z80ctrl:\>
```

A breakpoint stops the Z80 and gives you the prompt back. The first stop is
quiet because no watch covers the instruction fetch. A watch prints what the
Z80 is doing and lets it keep going. We can use the two together to follow the
program one instruction at a time. With the address left off, `break opfetch`
stops at any instruction fetch. Here we'll watch just the first few bytes of
the program.

```text
z80ctrl:\>break opfetch
z80ctrl:\>watch opfetch 1000 1005
z80ctrl:\>step
01003 21 16 14    !..  ld hl, 1416h
opfetch break at 1003
z80ctrl:\>
```

The watch prints the instruction at `1003h`, after the three-byte stack setup,
and the breakpoint stops execution there. Clear the settings, then enter `run`
without an address to finish from the current position.

```text
z80ctrl:\>break off
z80ctrl:\>watch off
z80ctrl:\>run
Hello from my program!
z80ctrl:\>
```

### Stop signals and the halt key

Type `break` to see which signals stop the Z80 and `watch` to see which
stops print a reason. By default, HALT and RESET stop execution quietly.
Try `watch halt on` and run `greet` again to see the reason. Use
`watch halt off` to turn the message off.

Type `break key` to check the shortcut for returning to the monitor. If your
program needs **Ctrl+]**, you can use **Delete** instead with `break key ^?`.
Your terminal must send the single byte `7F` for this to work. Enter
`break key ^]` to restore the default.

- [Execution and debugging command reference]

## Hardware management

If your classic board gets its clock from z80ctrl, use `clkdiv` to see how fast
the Z80 runs. On a stock z80ctrl, the AVR clock is 20 MHz. Try running
`greet` at half the usual speed, then restore the original divisor.

```text
z80ctrl:\>clkdiv
current speed is 10.000 MHz (clkdiv=2)
z80ctrl:\>clkdiv 4
current speed is 5.000 MHz (clkdiv=4)
z80ctrl:\>greet
Hello from my program!
z80ctrl:\>clkdiv 2
current speed is 10.000 MHz (clkdiv=2)
z80ctrl:\>
```

If an RTC is fitted and the firmware uses its driver, enter `date` to read the
time and date. The `survey` command shows the board revision, detected memory,
J4 I/O wait range, configured software peripherals, and probed hardware ports.
Enter `about features` to list enabled build-time features, one per line.

```text
z80ctrl:\>survey
Board: z80ctrl REV6 (20 MHz)
Memory: 512K RAM (banked)
I/O wait: 00-FF
Software peripherals:
  05-06 z80ctrl
  08-0A floppy
  10-11 acia0
  12-13 acia1 (unattached)
  14-15 acia2 (unattached)
  16-17 acia3 (unattached)
  A9-AA msxkey
  FD    hdsk
  FE    simh
Hardware peripherals:
  78    512k ram
  FF    sn76489
z80ctrl:\>
```

The `in` and `out` commands access devices directly on the bus. Check the
peripheral's documentation for its port and register assignments.

- [I/O and terminal command reference]
- [RTC firmware selection]

## Disk images and directory exports

To give AltairZ80 CP/M a second disk, put a spare copy of an AltairZ80
floppy image in the root of the card as `WORK.DSK`. Type `mount` to see which
drives are in use. If `B:` is free, check the filename and mount it there.

```text
z80ctrl:\>dir /WORK.DSK
WORK.DSK
1 item(s)
z80ctrl:\>mount B: /WORK.DSK
z80ctrl:\>mount
B: WORK.DSK (R/W)
z80ctrl:\>
```

Boot the system disk on `A:` as in [AltairZ80 disk images]. Back at the
monitor, run `unmount B:` to flush and close the image before moving or
replacing it.

A directory export lets you work with individual files on the SD card.
You can use it with [standalone CP/M programs] or [CP/NET under RomWBW].
Choose a new directory name and a free drive letter. Here we’ll share
`/SHARE` as `C:`.

```text
z80ctrl:\>mkdir /SHARE
z80ctrl:\>share C /SHARE
mounted C: -> /SHARE
z80ctrl:\>share
C: /SHARE (R/W)
z80ctrl:\>
```

When you're finished using the directory from CP/M, remove the export at the
monitor.

```text
z80ctrl:\>unshare C
unmounted C:
z80ctrl:\>
```

[working serial console]: firmware-installation.md#open-the-serial-console
[Monitor command reference]: ../reference/monitor-commands.md
[latest package]: https://jblang.github.io/z80ctrl/downloads/z80ctrl.zip
[Classic jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[Console and SD card troubleshooting]:
  firmware-installation.md#installation-troubleshooting
[File and directory command reference]:
  ../reference/monitor-commands.md#files-directories-and-scripts
[Serial transfer command reference]:
  ../reference/monitor-commands.md#memory-and-file-transfer
[lookup order]:
  ../reference/monitor-commands.md#command-lines-and-paths
[Script command reference]:
  ../reference/monitor-commands.md#files-directories-and-scripts
[Memory command reference]:
  ../reference/monitor-commands.md#memory-and-file-transfer
[Native z80ctrl programming]: native-programming.md
[Execution and debugging command reference]:
  ../reference/monitor-commands.md#execution-and-debugging
[I/O and terminal command reference]:
  ../reference/monitor-commands.md#io-and-terminal
[RTC firmware selection]: custom-firmware.md#select-the-rtc-driver
[AltairZ80 disk images]: altairz80-disk-images.md
[standalone CP/M programs]: cpm-on-fat.md
[CP/NET under RomWBW]: cpnet.md
