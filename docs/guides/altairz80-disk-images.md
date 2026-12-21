# AltairZ80 disk images

Peter Schorn’s [AltairZ80 collection] includes disk images of operating
systems, programming languages, applications and games for the [SIMH]
simulator. With z80ctrl, you can run them on a real Z80.
The [Rev 6 package] includes all the disks you need for these examples
in `/SIMH` on the SD card. You can boot CP/M 2.2 and run a program from
the application disk or boot CP/M 3 with an empty 8 MiB hard disk.

## Boot an AltairZ80 image

Choose a system disk below. The monitor mounts the disk you boot as
drive `A:`. Changes you make in CP/M stay in the disk image. Back up
your images before you update the card. Replacing `HD.DSK` with the
empty copy from the package erases the files you saved there.

Before you switch images or remove the card, [close the disks].

### Boot CP/M 2.2 and run a program from a second disk

Mount the supplied application disk as `B:`, then boot CP/M 2.2.
Use `DIR` to look for `FAC.COM` on the application disk.

```text
z80ctrl:/>mount B: /SIMH/APP.DSK
z80ctrl:/>boot /SIMH/CPM2.DSK
...
A>DIR B:FAC.COM
B: FAC      COM
A>
```

`FAC.COM` calculates factorials. Run it from `B:` and enter `5` at the
first prompt. Press **Ctrl+C** at the next prompt to return to CP/M.

```text
A>B:FAC

Factorial of: 5

120

5! has 3 digits.

Factorial of: ^C
A>
```

If CP/M reports `Bad Sector` on `B:`, press **Ctrl+]** to return to the
monitor. Enter `mount` to check which file is on `B:`. If you mounted the
wrong file, enter `unmount B:` and repeat the boot steps with `APP.DSK`.

To use the hard disk with CP/M 2.2, enter
`mount B: /SIMH/HD.DSK simh` in place of the application disk mount
before booting. CP/M sees the hard disk as `I:`.

### Boot banked CP/M 3

Use the supplied `/SIMH/CPM3.DSK` with the [512 KiB CPU/RAM/RTC board].
This version of CP/M 3 uses the z80ctrl banking scheme.

Mount the hard disk as `B:` at the monitor, then boot the system disk.
Look for `z80ctrl banking` in the startup message. At the `A>` prompt,
enter `DIR` to list the files on the system disk.

```text
z80ctrl:/>mount B: /SIMH/HD.DSK simh
z80ctrl:/>boot /SIMH/CPM3.DSK
...
A>DIR
...
A>
```

CP/M sees the hard disk as `I:`. The first time you use it, `DIR I:`
reports `No File`. Try copying a program to the disk with `PIP`, then
check that `RCOPY.COM` appears in the directory.

```text
A>DIR I:
No File
A>PIP I:RCOPY.COM=A:R.COM[O]
A>DIR I:RCOPY.COM
I: RCOPY    COM
A>
```

## Copy files between CP/M and the SD card

Use `R` to read a file from the SD card into the current CP/M drive.
Use `W` to write a copy back to the card. Both commands start at the
root of the card.

1. On your computer, save `Hello from the SD card.` as `/HELLO.TXT`
   on the card. Create an empty directory called `/OUT` for the copy.
   **`W` replaces existing files.**
2. Boot either version of CP/M. Read the file, display it with `TYPE`
   and write a text copy to `/OUT/HELLO.TXT`.

```text
A>R HELLO.TXT
...
A>TYPE HELLO.TXT
Hello from the SD card.
A>W OUT/HELLO.TXT T
...
A>
```

Use `T` for text and `B` for binary files. Binary copies include any
padding CP/M added to the last record.

After you [close the disks], check the copy in `/OUT` on your computer.

## Finish and close the disks

Wait for the CP/M prompt, then press **Ctrl+]** to return to the monitor.
Enter `mount` to see which images are open. Unmount each one before
removing the card. If you booted with just the system disk, skip
`unmount B:`.

```text
z80ctrl:/>unmount B:
z80ctrl:/>unmount A:
z80ctrl:/>
```

If `unmount` reports a flush error, leave the card in the board until
you’ve resolved the error and unmounted the disk successfully.

## More CP/M software

- [AltairZ80 simulator and software collection]
- [Altair Clone CP/M 2.2 disk images]
- [Digital Research CP/M operating system manual]
- [AltairZ80 simulator manual]

[AltairZ80 collection]: https://schorn.ch/altair.html
[SIMH]: https://opensimh.org/
[Rev 6 package]: https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[512 KiB CPU/RAM/RTC board]: ../hardware/cpu-ram-rtc.md
[close the disks]: #finish-and-close-the-disks
[AltairZ80 simulator and software collection]: https://schorn.ch/altair_4.php
[Altair Clone CP/M 2.2 disk images]:
  https://altairclone.com/downloads/cpm/CPM%202.2/
[Digital Research CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
[AltairZ80 simulator manual]:
  https://github.com/open-simh/simh/blob/master/doc/altairz80_doc.docx
