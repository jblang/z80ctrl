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
- [Glossary]

## Ways to run programs

CP/M is a disk operating system written for 8080 and Z80 computers. On z80ctrl
you can boot CP/M from a disk image or run individual CP/M applications
straight from the SD card.

If you have 64 KiB of RAM, you can try the native examples, run CP/M
applications that fit in that space, or boot the AltairZ80 CP/M 2.2 image
below. With a compatible banked memory board you can also run RomWBW.

### Direct CP/M on FAT

If you have a CP/M application on your computer and just want to run it, copy
its `.COM` file and any files it needs to a directory on the prepared card.
Leave `zsdos.bin` in the root. Type the application’s name at the monitor
from its directory. The program sees that directory as drive `A:`. If you
run MBASIC in a directory called `BASIC`, that’s where you’ll find the
files you save when you take the card back to your computer.

You can give each application a directory of its own and assign other
directories to additional drive letters. If a program needs a particular
BIOS or reads disk sectors directly, boot a full CP/M system.

- [Run CP/M programs directly from the SD card]
- [CP/M operating system manual]

### RomWBW

With the Rev 6 z80ctrl and the 512 KiB CPU/RAM/RTC companion board, you
can start RomWBW from the prepared SD card. Its boot menu lets you choose
among several operating systems on one disk image, including CP/M 2.2,
banked CP/M 3 and ZSDOS. The same image has a word-processing disk with
WordStar and ZDE.

If you’d like to edit a file on your computer and use it in CP/M, [CP/NET]
lets you give a directory on the card a CP/M drive letter. Your CP/M tools
can open those files by name while the rest of the system runs from the
disk image.

- [RomWBW setup for z80ctrl]
- [RomWBW software catalog]
- [RomWBW hardware support]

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
[Glossary]: reference/glossary.md
[Run CP/M programs directly from the SD card]: guides/cpm-on-fat.md
[CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
[RomWBW setup for z80ctrl]: guides/romwbw.md
[RomWBW software catalog]: https://wwarthen.github.io/RomWBW/Catalog/
[RomWBW hardware support]: https://wwarthen.github.io/RomWBW/Hardware/
[Peter Schorn's collection]: https://schorn.ch/altair_4.php
[AltairZ80 disk images]: guides/altairz80-disk-images.md
[AltairZ80 simulator manual and sample software]:
https://bitsavers.trailing-edge.com/simh.trailing-edge.com_201206/pdf/altairz80_doc.pdf#page=15
[Native z80ctrl programming]: guides/native-programming.md
[Guest assembly library reference]: reference/guest-assembly.md
[CP/NET]: guides/romwbw.md#share-sd-card-files-with-cpnet
[Monitor tutorials]: guides/monitor.md
[SPI I/O expander board assembly]: hardware/io-expander.md
[Monitor commands for optional hardware]:
  reference/monitor-commands.md#optional-video-and-flash
[ColecoVision loader command]:
  reference/monitor-commands.md#execution-and-debugging
