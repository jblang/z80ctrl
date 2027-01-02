/SIMH/ - AltairZ80 disk images
===============================

Bootable system disks, application disk, and four empty 8 MiB hard disk
images for use with z80ctrl's AltairZ80 emulation. Back up I.DSK-L.DSK
before upgrading the card; replacing them with fresh empty copies erases
any files stored inside.

Quick start
-----------
The boot command mounts one or more floppy images starting at A: and
automatically mounts I.DSK-L.DSK on any unmounted I:-L: drives.

CP/M 2.2 with APP.DSK:
  boot /SIMH/CPM2.DSK /SIMH/APP.DSK

Banked CP/M 3:
  boot /SIMH/CPM3.DSK

Press Ctrl+] to return to the monitor, run "mount" to see open drives,
and run "unmount" for each open drive before removing the SD card.

Files
-----
APP.DSK       AltairZ80 application disk (e.g. FAC.COM, SPL).
CPM2.DSK      Bootable CP/M 2.2 system disk.
CPM3.DSK      Bootable banked CP/M 3 system disk (512 KiB RAM board).
I.DSK         Empty 8 MiB E5h-filled hard disk image (drive I:).
J.DSK         Empty 8 MiB E5h-filled hard disk image (drive J:).
K.DSK         Empty 8 MiB E5h-filled hard disk image (drive K:).
L.DSK         Empty 8 MiB E5h-filled hard disk image (drive L:).
README.TXT    This file.
SIMHBOOT.TXT  License notice for /SIMHBOOT.BIN (altairz80_dsk.c).

More information
----------------
z80ctrl AltairZ80 disk images guide:
  https://jblang.github.io/z80ctrl/docs/guides/altairz80-disk-images.html

Peter Schorn's AltairZ80 software collection:
  https://schorn.ch/altair.html

OpenSIMH:
  https://opensimh.org/

AltairZ80 simulator manual:
  https://github.com/open-simh/simh/blob/master/doc/altairz80_doc.docx
