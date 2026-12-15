# CP/NET file access

Once you've booted CP/M under RomWBW, how do you get a file from your computer
onto a CP/M drive? One way is to put the file in an ordinary directory on the
SD card and give that directory a drive letter in CP/M. Here we'll put a text
file in a directory called `SHARE` and read it from drive `K:`.

The software that makes this possible is CP/NET, Digital Research's networking
software for CP/M. CP/NET normally lets one computer use files on another. In
this case both ends are on the same board. The Z80 runs the client, and the AVR
serves the files through the z80ctrl DMA port at `07h`. You'll need the ROM and
disk image from the [z80ctrl build of RomWBW]. The CP/M 2.2 and CP/M 3 disks
each include their own client. The stock Rev 6 firmware enables directory
exports through `FEAT_BDOS_FAT` and `FEAT_CPNET_FAT`. [Feature switches]

- [Digital Research CP/NET reference manual]
- [CP/NET source archive]

## Export a directory

On your computer, open the FAT32 card you prepared for RomWBW. Make a directory
called `SHARE` alongside `ROMWBW`. In it, save a plain text file named
`HELLO.TXT` containing the line “Hello from the SD card.” Your card should now
look like this.

```text
/
├── ROMWBW/
│   ├── ROMWBW.ROM
│   └── HD0.IMG
└── SHARE/
    └── HELLO.TXT
```

At the z80ctrl monitor, export the directory as server drive `C:`.

```text
z80ctrl:/>share C /SHARE
mounted C: -> /SHARE
z80ctrl:/>share
C: /SHARE (R/W)
z80ctrl:/>
```

The AVR now knows `/SHARE` as drive `C:`. [Start RomWBW] and boot the CP/M 2.2
or CP/M 3 slice.

## Install and map the drive

From the boot drive in user area 0, load the requester once per session. Run
`CPNETLDR` on CP/M 2.2 or `NDOS3` on CP/M 3. The CP/M 2.2 loader reads the
supplied `CCP.SPR`, `NDOS.SPR` and `SNIOS.SPR` from that drive.

Now CP/M needs to know what to call the drive. Pick any unused drive letter and
assign it with `NETWORK`, which works the same way on both systems. Here we'll
use `K:` for the directory the AVR calls `C:`. The zero in brackets is the
server number. Try reading the file you put there from your computer.

```text
A>NETWORK K:=C:[0]
A>TYPE K:HELLO.TXT
Hello from the SD card.
```

Use `PIP A:=K:HELLO.TXT` to copy the file to the boot drive.

To display the mapping with `CPNETSTS` on a fresh combo disk, extract the
utility into user area 0 first. Run `NULU 4:CPN12Z8C` on CP/M 2.2 or
`NULU 4:CPN3Z8C` on CP/M 3. At the NULU prompt enter `-E CPNETSTS.COM` and then
`-X`. Run `CPNETSTS` at the CP/M prompt.

## Build or locate the client archives

If you're using an older RomWBW disk that lacks the client, you can rebuild the
disk image or use your CP/M disk utilities to copy the appropriate library into
it. The RomWBW build makes both libraries during `Source shared` and puts each
in user area 4 of its matching disk. You'll find copies called `cpn12z8c.lbr`
and `cpn3z8c.lbr` in `guest/RomWBW/Binary/CPNET/`.

If you've already built the host tools and just want the two libraries, run
this command from the z80ctrl repository root.

```sh
make -C guest/RomWBW/Source/CPNET cpn12z8c.lbr cpn3z8c.lbr
```

This command leaves the libraries in `guest/RomWBW/Source/CPNET/`. The CP/M 2.2
library contains the z80ctrl DMA version of `SNIOS.SPR`. The CP/M 3 library
includes `NDOS3.COM` built with that same SNIOS.

- [RomWBW build instructions]

## Check the server clock

If your board has a working RTC, try `RDATE` at the CP/M prompt after mapping
the drive. It asks the server for the time. You can also run `WDATE` under
RomWBW to read the same clock through HBIOS. If you have trouble reading the
time, try `date` at the monitor before booting CP/M.

## Manage exports

You can share several directories at once. At the monitor,
`share DRIVE DIRECTORY` shares a directory for reading and writing. Choose a
server drive from `A` through `H`, or use its number from 0 through 7. A
relative path starts in the monitor's current directory, so you can share the
directory you're in with `.` or its parent with `..`. Type `share` by itself to
see each shared directory and whether you can write to it. When you're through,
`netunmount C` removes the share we used here. To remove all shares, type
`netunmount all`.

If you want CP/M to be able to read the files but you're keeping the originals
on the card, use `share C /SHARE ro` at the monitor. Logging out and back in or
resetting the drive in CP/M leaves that setting in effect. CP/M can also
write-protect a writable drive for itself. That protection lasts until CP/M
resets the drive.

If the AVR gets an error flushing a file, it keeps the directory shared so you
can retry the unmount or replace the share. [Packet protocol]

## Use files and user areas

CP/NET accepts user numbers 0 through 15. All of them access the same files in
the exported FAT directory, including files marked as system files. An ordinary
search labels results with the requested user number. An all-user search lists
each file extent once under user 0. The standalone runtime also accepts user
numbers 16 through 31.

If you copy a 129-byte file to CP/M and back, how big will the copy be? With
PIP on the packaged CP/M 3 disk it came back as 256 bytes. PIP copies whole
128-byte records, and the server fills out the last record with `1Ah` when it
reads the file. CP/M 3 programs that ask for the byte count in the last record
and set it on the copy can preserve the original 129 bytes. For a binary copied
a record at a time, keep track of the original length. The last `1Ah` could be
part of the file.

The CP/M 3 full directory view spans up to 256 sectors. The first sector has a
directory label in its first slot, and all other slots can hold file entries.
That leaves room for 1,023 file extents, with one entry per 64 KiB extent and
one for an empty file. Files outside the full view remain accessible by exact
name. Use the monitor's `dir` command to view FAT modification dates. The
CP/NET file-date call returns empty stamps.

The server reports a fixed 65,280 free records of 128 bytes on each mounted
export. File creation and growth depend on the FAT volume's available space and
directory entries, within the supported size of each CP/M file.

The requester translates temporary file names beginning with `$$$` or ending in
`.$$$` to names containing its node ID. A directory listing shows the
translated name.

## Server capabilities

The stock `rev6` firmware supports the CP/M 3 file and directory extensions. A
build with `FEAT_CPNET_FAT_CPM3=0` serves record-sized files, ordinary and
all-user directory searches, and `RDATE`. It reports no directory label and
rejects full-directory searches, exact-length updates and truncation.
Standalone ZSDOS keeps its clock and stamped directory entries in both builds.
Use the matching release's RomWBW disk image with either setting. [Build
instructions]

Server 0 serves one requester. Login, password changes, drive reservation and
record locks succeed locally. Lock and unlock return the caller’s FCB. A
partial close releases the FAT handle. Subsequent I/O reopens the file from its
FCB. Server status reports FFh for the temporary drive.

- [Guest request and reply layouts]
- [CP/NET firmware]

## Troubleshooting

If CP/M can't find `HELLO.TXT`, check each side of the assignment.

1. At the monitor, use `dir /SHARE` to check that the directory contains the
   file. Use `share` to check that `C:` points to that directory.
2. In CP/M, use `CPNETSTS` to check that `K:` refers to drive `C:` on node
   `00`. The client library is in user area 4 of the boot disk.

If the client itself won't load, check that you unpacked the z80ctrl DMA
library for your version of CP/M. There are also serial and Ethernet versions
of CP/NET. To trace file operations, build with `-DDEBUG_BDOS=1` and use
`bdosdbg on` at the monitor.

[z80ctrl build of RomWBW]: romwbw.md
[Feature switches]: firmware-installation.md#select-firmware-features
[Digital Research CP/NET reference manual]:
https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf
[CP/NET source archive]: https://www.cpm.z80.de/source.html
[Start RomWBW]: romwbw.md#start-the-rom-and-choose-a-disk-slice
[RomWBW build instructions]: romwbw.md#build-the-rom-and-disk-image
[Packet protocol]: ../reference/dma-and-byte-io.md#romwbw-snios-replies
[Build instructions]: ../developer/firmware-build.md#build-rev-6
[Guest request and reply layouts]:
  ../reference/dma-and-byte-io.md#romwbw-snios-replies
[CP/NET firmware]: ../../firmware/lib/emulation/cpnet.c
