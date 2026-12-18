# AltairZ80 disk images

Peter Schorn’s [AltairZ80 collection] includes disk images of operating
systems, programming languages, applications and games for the [SIMH]
simulator. With z80ctrl, you can run them on a real Z80. Each disk image
on the SD card acts like a floppy in an Altair 88-DSK drive. You can mount
up to eight at once.

Try CP/M 2.2 with two disks. You’ll boot from the system disk in `A:` and
run a sample program from the application disk in `B:`.

## Boot an AltairZ80 image

Copy the contents of `sd_card/` from the [z80ctrl Rev 6 package] to the
root of a FAT32 card. If you already have a prepared card, check that
`SIMHBOOT.BIN` is in the root. The monitor needs it to boot AltairZ80 images.

Download and unpack [cpm2.zip] on your computer. Create a directory called
`/SIMH` on the card and copy `cpm2.dsk` and `app.dsk` into it. Keep the
originals on your computer so you can start over with fresh copies.

At the monitor, enter `dir /SIMH` and check both filenames before you mount
the disks. If you mistype a name, `mount` can create an empty file. Mount
the application disk first, then boot the system disk.

```text
z80ctrl:/>mount B: /SIMH/app.dsk
z80ctrl:/>boot /SIMH/cpm2.dsk
...
A>
```

After the CP/M banner, the `A>` prompt tells you the system disk is the
current drive.

## Run a program from the second disk

Enter `LS A:` to list the system utilities. Then try `LS B:` and look for
`FAC.COM`, a program that calculates factorials.

```text
A>LS B:
Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes   Name    Ext Bytes
...
DIF     SPL   10K ! MTPLUS  006    6K ! RELDUMP COM    4K ! WC      SPL   14K
FAC     COM    2K ! MTPLUS  COM   36K ! RELDUMP SPL   10K ! WRITE   COM    4K
FAC     SPL    4K ! PASCFORMCOM   36K ! SHOWSEC COM    4K ! WRITE   SPL   16K
...
```

If CP/M reports `Bad Sector` on `B:`, press **Ctrl+]** to return to the
monitor. Enter `mount` to check which file is on `B:`. If you mounted the
wrong file, enter `unmount B:` and repeat the boot steps with `app.dsk`.

From the `A>` prompt, enter `B:FAC` to run the program. Type `5` at the
first prompt. You should get `120`.

```text
A>B:FAC

Factorial of: 5

120

5! has 3 digits.

Factorial of:
```

Press **Ctrl+C** at the next factorial prompt to return to CP/M.

## Finish and close the disks

Wait for the CP/M prompt, then press **Ctrl+]** to return to the monitor.
Unmount both disks to save any pending changes before you remove the card
or replace either image.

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

[z80ctrl Rev 6 package]: https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[SIMH]: https://opensimh.org/
[AltairZ80 collection]: https://schorn.ch/altair.html
[cpm2.zip]: https://schorn.ch/cpm/zip/cpm2.zip
[AltairZ80 simulator and software collection]: https://schorn.ch/altair_4.php
[Altair Clone CP/M 2.2 disk images]:
  https://altairclone.com/downloads/cpm/CPM%202.2/
[Digital Research CP/M operating system manual]:
https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/index.htm
[AltairZ80 simulator manual]:
  https://github.com/open-simh/simh/blob/master/doc/altairz80_doc.docx
