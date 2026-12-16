# Back from the Dead

2026-12-15 · J.B. Langston

In June of 2018, I [wrote about using z80ctrl to program a flash ROM] with
RomWBW. There was one minor inconvenience involved in actually running it.

> You will have to remove the z80ctrl module and replace it with the clock
> module and SIO/2 module in order to use RomWBW for now.

Spoiler: You can put the z80ctrl back in now.

## Whatever happened to z80ctrl?

If you've been watching the project on GitHub for the past few years, you'd be
forgiven for thinking it was dead. The last commit to `master` was in February
of 2024 to revise the [new board] I was designing using the [AVR128DB64].
Around this time, I started the [platformio branch] and got the firmware for
the ATmega1284P on the [Rev 6 board](../hardware/classic-assembly-rev6.md)
compiling with PlatformIO. Then I started porting it to the AVR128DB64's
peripherals, but never finished. By March, I'd made nine commits to the branch.
Then the code sat untouched until last month, and I still haven't gotten around
to having the board made.

## A brief word about AI

Starting last month, I made 149 commits in three weeks. The diff for those
three weeks shows 68,940 lines added and 11,032 deleted across 358 files. As
you may have guessed, I have used AI to help develop every new feature and bug
fix since I picked up development again. With the limited amount of free time I
have to spend on this hobby, quite a bit of what I'm going to describe would
otherwise still be on my to-do list.

I know some in the retro community [strongly object] to the use of AI in our
hobby and in the world at large. To each their own, but z80ctrl wouldn't exist
if I didn't enjoy mashing up old and new, and I find AI to be an incredibly
useful tool. I find the [tools] running some of the AI companies considerably
less useful. Both can be true.

## RomWBW without a ROM

The last time I [blogged about z80ctrl], I'd just finished Rev 6 and a
companion board with a Z80, 512 KiB of banked RAM and a real-time clock.

![Rev 6 z80ctrl above the Z80 CPU, 512 KiB RAM and RTC board][two boards]

The z80ctrl at the top supplies the clock, serial ports, bootloader and SD card
interface. The [CPU/RAM/RTC board](../hardware/cpu-ram-rtc.md) provides the Z80
CPU, 512 KiB of banked RAM, and a DS1302+ RTC. Together with an [extended RCBus
backplane], they form a computer that should be able to run RomWBW. All that
was missing was the software support I never got around to developing until
now. Here's part of RomWBW's sign-on message.

```text
z80ctrl [RCZ80_z80ctrl_ram] Z80 @ 10.000MHz
0 MEM W/S, 1 I/O W/S, Z80CTRL MMU
0KB ROM, 512KB RAM, HEAP=0x59BB
```

The ROM is in the RAM, and the AVR loaded it there from the microSD card. I
added a memory manager to [my fork of RomWBW] that supports the [banking
scheme](../hardware/cpu-ram-rtc.md#512kb-ram) on the CPU/RAM/RTC board with two
of the sixteen 32 KiB banks at a time. I also added drivers for the serial
ports, disk images, timer and real-time clock.

With RomWBW, z80ctrl can now run CP/M 2.2, ZSDOS and banked CP/M 3 all from
[one hard disk image]. Each OS gets its own 8 MiB slice. With the default
image, type `1.0` at the boot prompt for CP/M 2.2, `1.1` for ZSDOS and `1.3`
for CP/M 3. z80ctrl looks for the ROM file and hard drive images named
`HD0.IMG` through `HD7.IMG` in the `/ROMWBW` directory.

## A drive letter for each directory

Long before I got RomWBW running, z80ctrl could [run CP/M programs directly
from the monitor]. When I [announced that feature in 2019], a program could
only see files in the SD card directory I started it from. That directory was
drive `A:`. Now I can give another directory its own drive letter, too. Let's
try it with MBASIC.

Say you've got two disks' worth of [BASIC games]. Each disk has its own
`MENU.BAS`, so you unpack the disks into separate directories on the SD card.
Put one copy of `MBASIC.COM` in `/TOOLS` and add `path /TOOLS` to your
`AUTOEXEC.Z8C`. Now you can start MBASIC from either directory.

What if you want to play games from both disks without exiting MBASIC? The
directory you start it from becomes drive `A:`, so at the monitor you can use
the first disk as your [working directory] and share the second one as `B:`.

```text
cd /CCGAMES/DISK1
share B /CCGAMES/DISK2
mbasic
```

At BASIC's `Ok` prompt, type `RUN "A:BAGELS.BAS"` to play Bagels from the first
disk. When you've had enough of guessing numbers, press **Ctrl+C** at the
game's prompt to get back to `Ok`. Then type `RUN "B:HURKLE.BAS"` to go hunting
for the Hurkle on the second disk.

## A two-computer network

Once I'd gotten used to accessing files directly on the SD card, it was a
little inconvenient to lose that access once I booted into RomWBW.

Luckily, Digital Research had already solved this problem for me. With CP/NET,
you can assign a drive letter on one computer to a drive on another. It just so
happens I have two computers plugged into the same backplane.

The Z80 runs the CP/NET client, and the AVR is the file server. I actually had
them talking to each other over an emulated serial port at first. Next, I used
direct memory access (DMA) to have the AVR read the whole packet out of the
Z80's memory. Eventually I got rid of the packet handling on the AVR
altogether. The CP/NET driver on the Z80 now makes the [same file requests] of
the AVR that my standalone version of ZSDOS does.

For instance, I put a file called `HELLO.TXT` in a directory called `/SHARE` on
the SD card and typed `share C /SHARE` at the monitor. After booting RomWBW and
loading [CP/NET] with `CPNETLDR` under CP/M 2.2 or `NDOS3` under CP/M 3, I
could do this on either one.

```text
A>NETWORK K:=C:[0]
A>TYPE K:HELLO.TXT
Hello from the SD card.
A>
```

The first line tells CP/M to use drive `C:` on server 0 as drive `K:`. Now
consider what happens when you type `PIP A:=K:HELLO.TXT`. PIP reads the file
over the network and writes it to the local hard disk. Both ends of the copy go
through the same AVR to the same SD card. One copy of `HELLO.TXT` is in the
`SHARE` directory, and the other is buried inside `HD0.IMG`.

## Native API

Accessing two directories from CP/M is nice, but what I really want is to write
Z80 programs that can access all the files on my SD card regardless of what
directory they're in.

```text
z80ctrl:/EXAMPLES>cat.prg /SHARE/HELLO.TXT
Hello from the SD card.
z80ctrl:/EXAMPLES>
```

When I type `cat.prg`, the monitor loads this [assembly language program] from
the SD card and runs it on the Z80. The program asks the AVR to open the file
and read it into Z80 memory, then sends the text back to the console one
character at a time through the emulated serial port. Not very useful since the
monitor now has a built-in `cat` command, but it does show how to use the
z80ctrl [assembly library] to [write native z80ctrl
programs](../guides/native-programming.md).

The library provides a convenient interface for accessing the filesystem, RTC,
and other peripherals. The Z80 code puts the arguments in a 12-byte area of RAM
called the [mailbox](../reference/dma-and-byte-io.md#make-a-dma-transaction),
then writes the command to the DMA port (`07h` by default). The AVR takes over
the bus, does the work, and leaves the results in memory for the Z80 at the
requested address.

## Coding from my couch

I've been doing most of my development remotely from my laptop while the
z80ctrl is hooked up to a desktop in the other room. To make this workable, I
needed to be able to get back to the monitor remotely. z80ctrl had this feature
already via the `haltkey` command but it was off by default and I always forgot
to turn it on. Another problem was choosing a [default
key](../guides/monitor.md#debugging) that wouldn't interfere with the keys in
common use by CP/M programs. I took some inspiration from `telnet` and settled
on **Ctrl+]** as the default. Now I can retrocompute from the comfort of my
couch. If this is inconvenient to type on your keyboard, you can change it to
**Ctrl+\\** with `break key ^\`. You can use any ASCII control code except NUL,
but be aware that using something like Ctrl+C will prevent the running program
from receiving it.

The other thing that was interfering with my quest to remain recumbent was
getting files to and from the SD card. z80ctrl has long had XMODEM support but
it was too slow and unreliable to use for large file transfers. Having to
initiate the transfer on z80ctrl with one command and then do it again in
Minicom was also cramping my style. The solution to both problems was to switch
to [ZMODEM]. Uploads are fast and reliable because the AVR's serial receive
interrupt handler can fill one 1 KiB buffer while the main loop writes the
other to the SD card. Laziness has its virtues.

## Where to get it

You can [download the Rev 6 development build] in one ZIP file. Use
`firmware/firmware.hex` to [update the AVR] and copy the contents of `sd_card/`
to the root of a fresh FAT32 card. Use the firmware, Z80 programs and RomWBW
files from the same ZIP so they all agree on how to talk to one another. The
[AltairZ80 bootstrap] and the TMS9918A font now live on the SD card too, in
`SIMHBOOT.BIN` and `FONT.BIN`.

I've moved the wiki into the repository and put together a [new site] where you
can search the assembly instructions, tutorials, [command
reference](../reference/monitor-commands.md) and [archive of the old blog
posts]. There's also a [firmware reference] generated from the source code with
Doxygen.

If there are any z80ctrl users still out there, I'd love to hear what you
think. Find me over on [retro-comp].

## Epilogue: Almost seven years to fix a bug

In [December of 2019], I announced that you could run CP/M programs directly
from the z80ctrl monitor. I'd gotten everything from Turbo Pascal to Zork
working. There was one holdout.

> Currently the ZDE editor is the only program I am aware of that does not
> work. I still need to investigate why.

I finally did. When you pass a filename to a CP/M program, the monitor puts the
length of the command tail at `0080h` and the text starting at `0081h`. My code
filled the rest of the buffer with spaces. ZDE was looking for a zero after the
filename. I put one there and tried [ZDE 1.7] on the Rev 6 board. It opened the
file!

So now I have an editor that will open the file I give it, a way to get the
file back to my PC and a place to put it. Maybe I ought to write the next post
in ZDE. Nah, I'll probably just have AI do it.

*Updated 2026-12-15. The CP/NET link now points to the file-sharing
instructions in the RomWBW guide.*

[wrote about using z80ctrl to program a flash ROM]:
  2018-06-28-transparent-paging.md
[new board]: ../developer/plans/nextgen-design.md
[AVR128DB64]: https://www.microchip.com/en-us/product/avr128db64
[platformio branch]: https://github.com/jblang/z80ctrl/tree/platformio
[strongly object]: https://rc2014.co.uk/ai-policy/
[tools]: https://www.youtube.com/watch?v=R_8UPhJNrZ4
[blogged about z80ctrl]:
  2020-10-03-z80ctrl-rev-6-and-cpuramrtc-board.md
[two boards]: images/rev6-rc2014-system.jpg
[extended RCBus backplane]: ../hardware/getting-started.md#backplane-options
[my fork of RomWBW]: https://github.com/jblang/RomWBW/tree/z80ctrl
[one hard disk image]:
  ../guides/romwbw.md#start-the-rom-and-choose-a-disk-slice
[same file requests]: ../reference/dma-and-byte-io.md#shared-bdos-service-0x50
[CP/NET]: ../guides/romwbw.md#share-sd-card-files-with-cpnet
[run CP/M programs directly from the monitor]: ../guides/cpm-on-fat.md
[announced that feature in 2019]:
  2019-12-22-new-features.md#seamless-cpm-integration
[BASIC games]: ../guides/cpm-on-fat.md#basic-games-from-the-sd-card
[working directory]: ../guides/cpm-on-fat.md#drive-letters-and-fat-directories
[assembly language program]: ../../guest/cat.asm
[assembly library]: ../../guest/z80ctrl.asm
[ZMODEM]: ../guides/monitor.md#transfer-a-file-over-serial
[download the Rev 6 development build]:
  https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[update the AVR]: ../guides/firmware-installation.md#build-and-upload-on-rev-6
[AltairZ80 bootstrap]:
  ../guides/altairz80-disk-images.md#boot-an-altairz80-image
[new site]: https://jblang.github.io/z80ctrl/
[archive of the old blog posts]: README.md
[firmware reference]: https://jblang.github.io/z80ctrl/doxygen/index.html
[retro-comp]: https://groups.google.com/g/retro-comp
[December of 2019]: 2019-12-22-new-features.md#seamless-cpm-integration
[ZDE 1.7]:
  ../developer/plans/complete/firmware-code-review.md#findings-and-fixes
