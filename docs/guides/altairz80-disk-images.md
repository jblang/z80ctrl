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
the disks. `mount` requires an existing 77- or 254-track image. Mount the
application disk first, then boot the system disk.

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

## Copy files between CP/M and the SD card

The optional SIMH pseudo-device lets `R.COM` (READ) and `W.COM` (WRITE)
copy files directly between CP/M and the FAT volume. Build and install
firmware with `-DFEAT_SIMH=1` enabled in `firmware/avr.ini`. On Rev 6,
select the all-I/O wait range (J4 pins 11–12) and check that no external
peripheral uses port FEh.

Create `/HELLO.TXT` and a directory called `/OUT` on the FAT volume.
ACIA1 starts detached, ready for the SIMH file utilities.

```text
z80ctrl:/>boot /SIMH/cpm2.dsk
...
A>R HELLO.TXT
...
A>W OUT/HELLO.TXT T
...
A>
```

READ imports the file into the current CP/M drive. WRITE exports it to
`/OUT/HELLO.TXT`; `T` requests text mode and `B` requests binary mode.
Binary exports include CP/M's padding to 128-byte records. READ supports
wildcards such as `R SRC/*.TXT`, and `HDIR SRC/*.TXT` lists matching
files. All FAT paths start at the card root, even if you boot from a
subdirectory. WRITE replaces an existing destination, so use a separate
output directory for copies. An empty FAT file produces no new CP/M
file with these READ clients.

The pseudo-device protects UART attachments and mounted disk images. If
you have connected ACIA1 to a UART, run `attach 1 rw none` before booting
to release both directions. If a transfer fails after opening the file,
check the monitor console for errors and inspect the resulting file. A
failed output transfer can leave a partial file on the card.

`CPU 2`, `CPU 4` and `CPU M` select 2 MHz, 4 MHz and maximum speed on
a 20 MHz Rev 6. The monitor's previous clock setting is restored when
you exit the guest. This implementation supports the SIMH003 file
transfer interface, interface reset and clock frequency commands.
Elapsed-time commands, RTC access, SIMH bank switching, interrupts and
URL downloads require further implementation.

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
