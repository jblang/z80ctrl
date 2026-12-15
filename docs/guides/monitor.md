# z80ctrl monitor user guide

When you turn on the board, the z80ctrl monitor greets you on the serial
console. From its prompt you can see what's on the SD card, run a program, or
stop the Z80 to see what it's doing. Type `help` for a list of the commands
your board supports. In the examples below, you type the commands after the `>`
prompt.

To try the examples, you'll need a [working serial console] and a FAT32 SD
card.

- [Monitor command reference]

If a directory listing or memory dump is scrolling past the part you wanted to
see, press **Ctrl+C**. The monitor finishes the row or block it's printing and
gives you the prompt back. This works with `cat`, too. If a script started the
listing, the monitor skips the rest of the script. If you press **Ctrl+C**
while typing a command, it cancels the line.

Once you've started a Z80 program, **Ctrl+C** goes to that program. The default
key for getting back to the monitor is **Ctrl+]**. During a serial file
transfer, use the transfer program's cancel command.

## Run your first program

Get `sd_card/examples/greet.prg` from the [Rev 6 package] or [build it
locally]. Copy it to the root of the SD card and start the board with the card
in place. At the monitor, enter `dir /GREET.PRG` to check that the file is
there.

Then type `greet` to run it. The program prints a greeting and executes a Z80
`HALT` instruction to return to the monitor.

```text
z80ctrl:/>dir /GREET.PRG
GREET.PRG
1 item(s)
z80ctrl:/>greet
Hello from my program!
z80ctrl:/>
```

To stop a running program yourself, press **Ctrl+]**. The monitor returns
quietly by default. Type `watch halt on` to report when a program executes
HALT. Use `watch halt off` to silence those messages again. The halt key always
returns quietly.

Keep `GREET.PRG` on the card for the next examples.

If the monitor lists the file but the program hangs, check that your RAM board
responds at `0000h` and that J4 is in the All I/O addresses position used for
initial setup.

- [Classic jumper settings]
- [Console and SD card troubleshooting]

## File management

Make a directory called `/TEMP` and copy `GREET.PRG` into it. Start with the
original file in the root of the card and choose a directory name that doesn't
already exist. After `cd`, the prompt shows where you are, and `dir` lists the
files there.

```text
z80ctrl:/>mkdir /TEMP
z80ctrl:/>copy /GREET.PRG /TEMP/GREET.PRG
z80ctrl:/>cd /TEMP
z80ctrl:/TEMP>dir
GREET.PRG
1 item(s)
z80ctrl:/TEMP>
```

Rename the copy, then delete it. Once the directory is empty, `dir` prints
`file not found`. Go back to the root to remove the directory.

```text
z80ctrl:/TEMP>ren GREET.PRG DEMO.PRG
z80ctrl:/TEMP>dir
DEMO.PRG
1 item(s)
z80ctrl:/TEMP>del DEMO.PRG
z80ctrl:/TEMP>dir
file not found
z80ctrl:/TEMP>cd /
z80ctrl:/>rd /TEMP
z80ctrl:/>
```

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

Why the `-w 1024`? The AVR has two 1 KiB buffers for the transfer. While it
writes one to the SD card, it can receive data in the other. Once both are
full, the sender has to wait. Without the window setting, `sz` can send more
than the AVR has room for and the monitor will cancel the transfer.

At the monitor, use `cd` to select the destination directory. Leave the prompt
empty, press **Ctrl+A** then **S**, choose **zmodem**, and select one or more
files. Use plain filenames without spaces or paths and with at most one dot
separating the name and extension.

The monitor keeps the first eight characters of the name and the first three of
the extension. For example, `developer.md` becomes `DEVELOPE.MD`. If any names
were shortened, the monitor prints a warning after the batch. If two names
shorten to the same 8.3 name, the first file wins. The monitor skips any file
whose destination already exists and reports skips separately. Use `dir` to
check the saved names. If a transfer fails, check for a partial file before
retrying.

#### Send to Minicom with ZMODEM

Install `lrzsz` on the host and enable automatic ZMODEM downloads in Minicom.
At the monitor prompt, enter `sz TEST.COM` to send a file from the SD card. To
send several files in one transfer, list their paths on the same line.

```text
sz TEST.COM EMPTY BLOCK.BIN
```

Minicom starts `rz` automatically and saves the files in its download
directory. Only the filename goes to the host, so directory paths on the SD
card stay local. The host receiver decides how to handle existing files. The
monitor waits for an acknowledgment after each block of up to 1 KiB. The
`-w 1024` setting applies only to uploads from Minicom.

- [Serial transfer command reference]

### Write scripts

A monitor script runs commands from a plain-text file, one command per line. To
boot CP/M with the AltairZ80 images, put `app.dsk` and `cpm2.dsk` in `/SIMH` on
the SD card and save these commands as `/SIMH/BOOT.Z8C`.

```text
mount B: /SIMH/app.dsk
boot /SIMH/cpm2.dsk
```

At the monitor, enter `do /SIMH/BOOT.Z8C`. The monitor echoes each command as
it runs. The script mounts the application disk on `B:` and boots CP/M from
the system disk on `A:`.

Relative paths in scripts start in the monitor's current directory. The
absolute paths in this example also work if you save the script as
`/AUTOEXEC.Z8C` to boot CP/M automatically at startup.

- [AltairZ80 image setup and CP/M walkthrough]
- [Script command reference]

## Memory and program loading

When you type `greet`, the monitor reads the load address from the first two
bytes of `GREET.PRG`, copies the rest of the file into RAM, and starts the Z80
at that address. You can also do the loading and running separately. That gives
you a chance to look at the program before it runs.

Here's how to load the same copy of `GREET.PRG` by hand. Its load address is
`1000h`, so these commands overwrite the program area starting there. The `2`
at the end of `loadbin` skips the two address bytes in the file. The monitor
takes addresses, offsets, and byte values in hexadecimal.

```text
z80ctrl:/>base 0
z80ctrl:/>loadbin 1000 /GREET.PRG 2
z80ctrl:/>dump 1000 1005
ADDR   +0 +1 +2 +3  +4 +5 +6 +7  +8 +9 +A +B  +C +D +E +F   0123456789ABCDEF
01000  31 FF FF 21  22 14 CD 5E  10 76 21 16  14 E5 06 0C   1..!"..^.v!.....
z80ctrl:/>
```

`base 0` selects the initial RAM mapping on firmware with banking support. The
dump starts with `31 FF FF`, which encodes `LD SP,FFFFh`. Use `disasm` to see
the first two instructions, then run the loaded program.

```text
z80ctrl:/>disasm 1000 1003
01000 31 ff ff    1..  ld sp, 0ffffh
01003 21 22 14    !".  ld hl, 1422h
z80ctrl:/>run 1000
Hello from my program!
z80ctrl:/>
```

You can paste an Intel HEX record right at the prompt. Press **Enter** to write
the bytes at the address in the record. This example writes `12 AB CD` at
`1234h` relative to the current `base`, then reads them back with `savehex`.

```text
z80ctrl:/>:0312340012ABCD2D
z80ctrl:/>savehex 1234 1236
:0312340012ABCD2D
:00000001FF
z80ctrl:/>
```

You can paste an extended address record to change banks. On a board with 512
KiB of RAM, the following example sets the usual base to `10000h`, switches to
`20000h` and writes three bytes at `21234h`. The end-of-file record restores
the last base you set with `base`.

```text
z80ctrl:/>base 10000
z80ctrl:/>:020000040002F8
z80ctrl:/>base
current base address is 20000
z80ctrl:/>:03123400ABCDEF50
z80ctrl:/>:00000001FF
z80ctrl:/>base
current base address is 10000
z80ctrl:/>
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

The monitor normally stops the Z80 on either HALT or RESET. Type `break` to
list address breakpoints, stop signals and the halt key. Type `watch` to list
address watches and see which signal stops print a reason. Use
`break reset off` to ignore RESET while keeping HALT enabled, then
`break reset on` to restore it. These settings apply to both full-speed
execution and debugging.

Each signal has its own watch. For example, `watch reset on` reports RESET
stops independently of `watch halt on`. To investigate an interrupt, use
`break int on` and `watch int on` together. Use `break nmi on` and
`watch nmi on` for a non-maskable interrupt. Both interrupt breakpoints start
disabled.

Type `break key` to check the UART0 halt key. The default **Ctrl+]** appears as
`^] (1D)`, with the hexadecimal ASCII value in parentheses. Choose a control
code from `01` through `1F` or ASCII Delete (`7F`). To use Delete, enter
`break key ^?` or `break key 7F`. Your terminal must send the single byte `7F`
for this to work. Use `break key off` to disable the shortcut or `break key ^]`
to restore the default.

Let's stop `GREET.PRG` just as the Z80 is about to execute its first
instruction. Load it at `1000h` as in the preceding example. The first two
commands below clear address breakpoints and watches. They leave the stop
signals and halt key unchanged. The `break opfetch` command tells the monitor
to stop when the Z80 fetches an instruction at the given address.

```text
z80ctrl:/>break off
z80ctrl:/>watch off
z80ctrl:/>break opfetch 1000
z80ctrl:/>debug 1000
z80ctrl:/>
```

A breakpoint stops the Z80 and gives you the prompt back. The first stop is
quiet because no watch covers the instruction fetch. A watch prints what the
Z80 is doing and lets it keep going. We can use the two together to follow the
program one instruction at a time. With the address left off, `break opfetch`
stops at any instruction fetch. Here we'll watch just the first few bytes of
the program.

```text
z80ctrl:/>break opfetch
z80ctrl:/>watch opfetch 1000 1005
z80ctrl:/>step
01003 21 22 14    !".  ld hl, 1422h
opfetch break at 1003
z80ctrl:/>
```

The watch prints the instruction at `1003h`, after the three-byte stack setup,
and the breakpoint stops execution there. Clear the settings, then enter `run`
without an address to finish from the current position.

```text
z80ctrl:/>break off
z80ctrl:/>watch off
z80ctrl:/>run
Hello from my program!
z80ctrl:/>
```

- [Execution and debugging command reference]

## Hardware management

If your classic board gets its clock from z80ctrl, use `clkdiv` to see how fast
the Z80 runs. On a stock Rev 6, the AVR clock is 20 MHz. Try running `greet` at
half the usual speed, then restore the original divisor.

```text
z80ctrl:/>clkdiv
current speed is 10.000 MHz (clkdiv=2)
z80ctrl:/>clkdiv 4
current speed is 5.000 MHz (clkdiv=4)
z80ctrl:/>greet
Hello from my program!
z80ctrl:/>clkdiv 2
current speed is 10.000 MHz (clkdiv=2)
z80ctrl:/>
```

If an RTC is fitted and the firmware uses its driver, enter `date` to read the
time and date. The `assign` command, with no arguments, shows the services the
monitor provides at Z80 I/O ports. The `in` and `out` commands access devices
directly on the bus. Check the peripheral's documentation for its port and
register assignments.

- [I/O and terminal command reference]
- [RTC firmware selection]

## Disk images and directory exports

To give CP/M a second disk, put a spare copy of a compatible image in the root
of the card as `WORK.DSK`. Type `mount` to see which drives are in use. If
`B:` is free, check the filename and mount the image there.

```text
z80ctrl:/>dir /WORK.DSK
WORK.DSK
1 item(s)
z80ctrl:/>mount B: /WORK.DSK
z80ctrl:/>mount
B: WORK.DSK (R/W)
z80ctrl:/>
```

You can now boot from `A:` and use both disks. When you're back at the
monitor, run `unmount B:` to flush and close the image before moving or
replacing it.

A directory export gives a CP/M program access to individual files on the FAT
card. To try one, choose a new directory name and a free server drive letter.
Here we'll share `/SHARE` as `C:`.

```text
z80ctrl:/>mkdir /SHARE
z80ctrl:/>share C /SHARE
mounted C: -> /SHARE
z80ctrl:/>share
C: /SHARE (R/W)
z80ctrl:/>
```

When you're finished using the directory from CP/M, remove the export at the
monitor.

```text
z80ctrl:/>netunmount C
unmounted C:
z80ctrl:/>
```

- [AltairZ80 disk images]
- [RomWBW boot and disk selection]
- [Run CP/M programs directly from the SD card]
- [SD card file access through CP/NET]

[working serial console]: firmware-installation.md
[Monitor command reference]: ../reference/monitor-commands.md
[Rev 6 package]: ../../guest/README.md#get-the-guest-binaries
[build it locally]: ../../guest/README.md#build-the-guest-software
[Classic jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[Console and SD card troubleshooting]:
  firmware-installation.md#installation-troubleshooting
[File and directory command reference]:
  ../reference/monitor-commands.md#files-directories-and-scripts
[Serial transfer command reference]:
  ../reference/monitor-commands.md#memory-and-file-transfer
[AltairZ80 image setup and CP/M walkthrough]:
  altairz80-disk-images.md#boot-an-altairz80-image
[Script command reference]:
  ../reference/monitor-commands.md#files-directories-and-scripts
[Memory command reference]:
  ../reference/monitor-commands.md#memory-and-file-transfer
[Native z80ctrl programming]: native-programming.md
[Execution and debugging command reference]:
  ../reference/monitor-commands.md#execution-and-debugging
[I/O and terminal command reference]:
  ../reference/monitor-commands.md#io-and-terminal
[RTC firmware selection]: firmware-installation.md#rtc-firmware-selection
[AltairZ80 disk images]: altairz80-disk-images.md
[RomWBW boot and disk selection]: romwbw.md
[Run CP/M programs directly from the SD card]: cpm-on-fat.md
[SD card file access through CP/NET]: cpnet.md
