# z80ctrl monitor user guide

When you turn on the board, the z80ctrl monitor greets you on the
serial console. From its prompt you can see what's on the SD card,
run a program, or stop the Z80 to see what it's doing. Type `help` for
a list of the commands your board supports. In the examples below,
you type the commands after the `>` prompt.

To try the examples, you'll need a working serial console and a FAT32
SD card.

- [Firmware installation and serial console](firmware-installation.md)
- [Monitor command reference](../reference/monitor-commands.md)

## Run your first program

Copy `greet.prg` to the root of the SD card and start the board with the
card in place. At the monitor, enter `dir /GREET.PRG` to check that the
file is there.

- [Download greet.prg](../../guest/greet.prg)

Our first program prints a greeting and ends with a Z80 `HALT`
instruction, which returns you to the monitor.

```text
z80ctrl:/>greet
Hello from my program!
breaking due to halt signal
z80ctrl:/>
```

The program prints its greeting and returns you to the prompt. Keep
`GREET.PRG` on the card and we'll use it again below.

If the monitor lists the file but the program hangs, check that your
RAM board responds at `0000h` and that J4 is in the All I/O addresses
position used for initial setup.

- [Classic jumper settings](../reference/classic-jumpers.md#j4-io-wait-address)
- [Console and SD card troubleshooting](firmware-installation.md#installation-troubleshooting)
- [First-program verification record](../development/romwbw-cpnet-implementation.md#verification-record)

## File management

Here is a demonstration of the most common file management commands
supported by the monitor.  This example assumes `GREET.PRG` already
exists in the root of your SD card and a directory named `/TEMP` doesn't.

- [File and directory command reference](../reference/monitor-commands.md#files-directories-and-scripts)

### Create a directory

```text
z80ctrl:/>mkdir /TEMP
```

### Copy a file

```text
z80ctrl:/>copy /GREET.PRG /TEMP/GREET.PRG
```

### Change to the new directory

```text
z80ctrl:/>cd /TEMP
z80ctrl:/TEMP>
```

Notice how the prompt changes to reflect the new current directory.

### List the directory contents

```text
z80ctrl:/TEMP>dir
GREET.PRG
1 item(s)
```

### Rename the copy

```text
z80ctrl:/TEMP>ren GREET.PRG DEMO.PRG
z80ctrl:/TEMP>dir
DEMO.PRG
1 item(s)
```

### Delete the copy

```text
z80ctrl:/TEMP>del DEMO.PRG
z80ctrl:/TEMP>dir
file not found
```

### Return to the root directory

Use `cd /` to return to the root of the SD card before removing `/TEMP`.

```text
z80ctrl:/TEMP>cd /
z80ctrl:/>
```

### Remove the empty directory

Use `rd` to remove the empty `/TEMP` directory.

```text
z80ctrl:/>rd /TEMP
```

### Transfer a file over serial

If your terminal program supports XMODEM, you can copy a file without
removing the SD card.

1. At the monitor, enter `xmrx NOTE.TXT`. Pick a different name if you already have
   a file called `NOTE.TXT` in this directory. When the monitor starts
   waiting, select XMODEM send in your terminal program and choose a
   small text file.
2. When the prompt returns, enter `dir NOTE.TXT` to find the received
   file. To send it back to the host, enter `xmtx NOTE.TXT`, then start
   XMODEM receive in your terminal program.

For several files, enter `xmrx` without a filename and use YMODEM batch
send. Press Ctrl+X twice to cancel a transfer.

- [Serial transfer command reference](../reference/monitor-commands.md#memory-and-file-transfer)

### Write scripts

A monitor script runs commands from a plain-text file, one command per
line. To boot CP/M with the SIMH disks, put `app.dsk` and `cpm2.dsk` in
`/SIMH` on the SD card and save these commands as `/SIMH/BOOT.Z8C`.

```text
haltkey ^Y
mount 1 /SIMH/app.dsk
boot /SIMH/cpm2.dsk
```

At the monitor, enter `do /SIMH/BOOT.Z8C`. The monitor echoes each
command as it runs. `haltkey ^Y` sets Ctrl+Y as the key to return to the
monitor. `mount 1` attaches the application disk as `B:`, and `boot`
mounts the system disk as `A:` and starts CP/M at the `A>` prompt.

Relative paths in scripts start in the monitor's current directory.
The absolute paths in this example also work if you save the script as
`/AUTOEXEC.Z8C` to boot CP/M automatically at startup.

- [SIMH disk setup and CP/M walkthrough](simh-disk-images.md#boot-an-altair-or-simh-disk)
- [Script command reference](../reference/monitor-commands.md#files-directories-and-scripts)

## Memory and program loading

When you type `greet`, the monitor reads the load address from the
first two bytes of `GREET.PRG`, copies the rest of the file into RAM,
and starts the Z80 at that address. You can also do the loading and
running separately. That gives you a chance to look at the program
before it runs.

Here's how to load the same copy of `GREET.PRG` by hand. Its load
address is `1000h`, so these commands overwrite the program area
starting there. The `2` at the end of `loadbin` skips the two address
bytes in the file. The monitor takes addresses, offsets, and byte
values in hexadecimal.

```text
z80ctrl:/>base 0
z80ctrl:/>loadbin 1000 /GREET.PRG 2
z80ctrl:/>dump 1000 1005
ADDR   +0 +1 +2 +3  +4 +5 +6 +7  +8 +9 +A +B  +C +D +E +F   0123456789ABCDEF
01000  31 FF FF 21  22 14 CD 5E  10 76 21 16  14 E5 06 0C   1..!"..^.v!.....
z80ctrl:/>
```

`base 0` selects the initial RAM mapping on firmware with banking
support. The dump starts with `31 FF FF`, which encodes `LD SP,FFFFh`.
Use `disasm` to see the first two instructions, then run the loaded program.

```text
z80ctrl:/>disasm 1000 1003
01000 31 ff ff    1..  ld sp, 0ffffh
01003 21 22 14    !".  ld hl, 1422h
z80ctrl:/>run 1000
Hello from my program!
breaking due to halt signal
z80ctrl:/>
```

For an Intel HEX file, use `loadhex FILE.HEX`. Its records specify the
addresses. The monitor reports the loaded range, then you can use
`run` with the program's entry address.

- [Memory command reference](../reference/monitor-commands.md#memory-and-file-transfer)
- [Native z80ctrl programming](native-programming.md)

## Debugging

Let's stop `GREET.PRG` just as the Z80 is about to execute its first
instruction. Load it at `1000h` as in the preceding example. The first
two commands below clear any breakpoints and watches you set earlier.
The `break opfetch` command tells the monitor to stop when the Z80
fetches an instruction at the given address.

```text
z80ctrl:/>break off
z80ctrl:/>watch off
z80ctrl:/>break opfetch 1000
z80ctrl:/>debug 1000
opfetch break at 1000
z80ctrl:/>
```

A breakpoint stops the Z80 and gives you the prompt back. A watch
prints what the Z80 is doing and lets it keep going. We can use the
two together to follow the program one instruction at a time. With
the address left off, `break opfetch` stops at any instruction fetch.
Here we'll watch just the first few bytes of the program.

```text
z80ctrl:/>break opfetch
z80ctrl:/>watch opfetch 1000 1005
z80ctrl:/>step
01003 21 22 14    !".  ld hl, 1422h
opfetch break at 1003
z80ctrl:/>
```

The watch prints the instruction at `1003h`, after the three-byte stack
setup, and the breakpoint stops execution there. Clear the settings,
then enter `run` without an address to finish from the current position.

```text
z80ctrl:/>break off
z80ctrl:/>watch off
z80ctrl:/>run
Hello from my program!
breaking due to halt signal
z80ctrl:/>
```

- [Execution and debugging command reference](../reference/monitor-commands.md#execution-and-debugging)

## Hardware management

If your classic board gets its clock from z80ctrl, you can slow the
Z80 down from the monitor. Type `clkdiv` to see the current divisor.
A stock Rev 6 has a 20 MHz AVR and uses a divisor of 2, so the Z80
runs at 10 MHz. Try `clkdiv 4`. You should now see 5 MHz. You can run
`greet` at this speed, then put the divisor back where it was.

If an RTC is fitted and the firmware uses its driver, enter `date` to
read the time and date. The `assign` command, with no arguments, shows
the services the monitor provides at Z80 I/O ports. The `in` and `out`
commands access devices directly on the bus. Check the peripheral's
documentation for its port and register assignments.

- [I/O and terminal command reference](../reference/monitor-commands.md#io-and-terminal)
- [RTC firmware selection](firmware-installation.md#rtc-firmware-selection)

## Disk images and directory exports

Suppose you're going to boot CP/M and want a second disk for your
files. Put a spare copy of a compatible image on the card as
`WORK.DSK`. At the monitor, type `dir /WORK.DSK` to see that it's there.
If slot 1 is free, `mount 1 /WORK.DSK` puts the disk in that slot. You
can now boot from another slot and use both disks. When you're back at
the monitor, type `unmount 1` to finish writing the image and close it
before you move or replace the file.

A directory export gives a CP/M program access to files that live
directly on the FAT card. To try one, create an empty directory on the
card with `mkdir /SHARE`. If server drive `C:` is free, enter
`netmount C /SHARE`, then `netmount` to check that `C:` points to
`/SHARE`. Enter `netunmount C` to remove the export when you finish.

- [SIMH and Altair disk images](simh-disk-images.md)
- [RomWBW boot and disk selection](romwbw.md)
- [Run CP/M programs directly from the SD card](cpm-on-fat.md)
- [SD card file access through CP/NET](cpnet.md)
