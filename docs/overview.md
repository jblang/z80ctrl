# What you can do with z80ctrl

<iframe
  src="https://www.youtube.com/embed/sVV1PYWX18A"
  title="z80ctrl first anniversary overview"
  style="width: 100%; max-width: 720px; aspect-ratio: 16 / 9; border: 0"
  loading="lazy"
  allowfullscreen>
</iframe>

[Watch the first anniversary overview on YouTube].

When you turn on a Z80 computer equipped with z80ctrl, you get a monitor prompt
on the serial console. What happens next depends on what you'd like to do. You
might run a BASIC interpreter from the SD card, boot a disk full of CP/M
software, or load a Z80 program you've written and watch it execute one
instruction at a time. You can keep all of these on the same FAT32 card.

- [Hardware selection]
- [Firmware installation]
- [First program from the monitor]

## Ways to run programs

CP/M is a disk operating system written for 8080 and Z80 computers. On z80ctrl
you can boot CP/M from a disk image or run individual CP/M applications
straight from the SD card.

If you have 64 KiB of RAM, you can try the native examples, run CP/M
applications that fit in that space, or boot the AltairZ80 CP/M 2.2 image
below. With a compatible banked memory board you can also run RomWBW.

### Direct CP/M on FAT

If you have a CP/M application on your computer and just want to run it, copy
its `.COM` file and the matching `zsdos.bin` to the card. Then type the
application's filename at the monitor. The program sees the directory you
started it from as drive `A:`. For instance, if you run MBASIC from a directory
called `BASIC`, that's where you'll find the files you save when you take the
card back to your computer.

You can give each application a directory of its own and assign other
directories to additional drive letters. Many CP/M programs get everything they
need by calling the part of the operating system called BDOS. z80ctrl supplies
those calls through `zsdos.bin`. If your program needs a particular BIOS or
reads disk sectors directly, you'll want to boot a full CP/M system.

- [Run CP/M programs directly from the SD card]
- [CP/M operating system manual]

### RomWBW

RomWBW comes with several operating systems on one disk image. From the boot
menu you can pick CP/M 2.2, banked CP/M 3, or ZSDOS. The same image has a
word-processing disk with WordStar and ZDE. The wider RomWBW distribution has
disks of games and programming tools, including HI-TECH C and Turbo Pascal.

RomWBW also has drivers for many of the video and sound cards used with these
machines. Which drivers you need depends on the cards you've installed. To get
started, you'll need the ROM from the z80ctrl fork that matches your banked
memory board and a disk image from the same build.

- [RomWBW setup for z80ctrl]
- [RomWBW software catalog]
- [RomWBW hardware support]
- [RomWBW releases]

### AltairZ80 disk images

If you'd like to use CP/M the way you would on a machine with floppy drives,
try an AltairZ80 image. You boot CP/M 2.2 from the disk in `A:` and put a
second disk in `B:` when you want to use the programs on it. [Peter Schorn's
collection] for the SIMH AltairZ80 simulator has separate disks for languages,
office programs, games, and operating systems.

Each floppy is a single file on the SD card. CP/M sees the files inside the
floppy when you mount it. If you'd like to add something to the disk from your
computer, you can use a disk image tool or open the image in AltairZ80.

- [AltairZ80 disk images]
- [AltairZ80 simulator manual and sample software]

### Native z80ctrl programs

For a small utility or an experiment with a new piece of hardware, you can
write a program that runs directly from the monitor. The monitor knows how to
run a native `.PRG` file and can also load Intel HEX files and raw binaries.
Your program can call routines in `z80ctrl.asm` to print on the console, read a
file, tell the time, or talk to the I/O expander. The native programming guide
starts with a few lines of assembly that print a greeting.

- [Native z80ctrl programming]
- [Guest assembly library reference]

## FAT file access from a booted CP/M system

Say you're working in CP/M under RomWBW and want to edit some source files on
your computer. With [CP/NET] you can keep them in a directory on the SD card
and give that directory a CP/M drive letter. Your CP/M tools can then open the
files by name, and you can put the card back in your computer to edit them.
Native programs and CP/M programs run directly from the monitor can use those
same files too.

## Monitor and hardware tools

If a program hangs, you can stop the Z80 from the serial console, look at the
instruction it's about to execute and step through the next few. You can set a
breakpoint, watch an I/O port, or change the contents of memory before letting
it run again. The monitor also lets you inspect the port map, adjust the Z80
clock and read the RTC if you have one.

You can use the same console to copy files on the card or send them over the
serial port. If you find yourself typing the same commands each time you start
the board, put them in a monitor script.

For a project that needs a few more I/O pins, the SPI expander adds GPIO. With
the appropriate video, sound and controller hardware, you can even use the
monitor's `coleco` command to load a ColecoVision BIOS and cartridge.

- [Monitor tutorials]
- [SPI I/O expander board assembly]
- [Monitor commands for optional hardware]
- [ColecoVision loader command]

[Watch the first anniversary overview on YouTube]:
  https://www.youtube.com/watch?v=sVV1PYWX18A
[Hardware selection]: hardware/getting-started.md
[Firmware installation]: guides/firmware-installation.md
[First program from the monitor]: guides/monitor.md#run-your-first-program
[Run CP/M programs directly from the SD card]: guides/cpm-on-fat.md
[CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
[RomWBW setup for z80ctrl]: guides/romwbw.md
[RomWBW software catalog]: https://wwarthen.github.io/RomWBW/Catalog/
[RomWBW hardware support]: https://wwarthen.github.io/RomWBW/Hardware/
[RomWBW releases]: https://github.com/wwarthen/RomWBW/releases
[Peter Schorn's collection]: https://schorn.ch/altair_4.php
[AltairZ80 disk images]: guides/altairz80-disk-images.md
[AltairZ80 simulator manual and sample software]:
https://bitsavers.trailing-edge.com/simh.trailing-edge.com_201206/pdf/altairz80_doc.pdf#page=15
[Native z80ctrl programming]: guides/native-programming.md
[Guest assembly library reference]: reference/guest-assembly.md
[CP/NET]: guides/cpnet.md
[Monitor tutorials]: guides/monitor.md
[SPI I/O expander board assembly]: hardware/io-expander.md
[Monitor commands for optional hardware]:
  reference/monitor-commands.md#optional-video-and-flash
[ColecoVision loader command]:
  reference/monitor-commands.md#execution-and-debugging
