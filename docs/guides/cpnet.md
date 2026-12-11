# CP/NET file access

Once you've booted CP/M under RomWBW, how do you get a file from your
computer onto a CP/M drive? One way is to put the file in an ordinary
directory on the SD card and give that directory a drive letter in
CP/M. Here we'll put a text file in a directory called `SHARE` and
read it from drive `K:`.

The software that makes this possible is CP/NET, Digital Research's
networking software for CP/M. CP/NET normally lets one computer use
files on another. In this case both ends are on the same board. The Z80
runs the client, and the AVR serves the files through the z80ctrl DMA
port at `07h`. You'll need the ROM and disk image from the
[z80ctrl build of RomWBW](romwbw.md). The CP/M 2.2 and CP/M 3 disks
each include their own client.

- [Digital Research CP/NET reference manual](https://electrickery.hosting.philpem.me.uk/comp/tf20/doc/Unofficial_CP-NET_Documentation.pdf)
- [CP/NET source archive](https://www.cpm.z80.de/source.html)

## Export a directory

On your computer, open the FAT32 card you prepared for RomWBW. Make a
directory called `SHARE` alongside `ROMWBW`. In it, save a plain text
file named `HELLO.TXT` containing the line “Hello from the SD card.”
Your card should now look like this.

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

The AVR now knows `/SHARE` as drive `C:`. [Start RomWBW](romwbw.md#start-the-rom-and-choose-a-disk-slice)
and boot the CP/M 2.2 or CP/M 3 slice. Follow the instructions for
the system you picked.

## Start the CP/M 2.2 client

On the boot disk, the CP/NET 1.2 client comes packed in a library in
user area 4. Start in user area 0. Use NULU to extract the files into
that area, then start the loader and log in.

```text
A>NULU 4:CPN12Z8C
...
-READY A0:>-E *.*
...
-Extract members A0:>-X
...
A>CPNETLDR
...
A>LOGIN
A>
```

NULU extracts `CPNETLDR.COM`, `NDOS.SPR`, `SNIOS.SPR`, and the client
utilities. Pick a free drive letter for the shared directory. Here
we'll use `K:`.

```text
A>NETWORK K:=C:[0]
A>TYPE K:HELLO.TXT
Hello from the SD card.
A>
```

When you ask CP/M for a file on `K:`, it asks server 0 (the AVR) for
that file on its drive `C:`. That's the directory you shared at the
monitor. Type `CPNETSTS` to see the assignment again.

## Start the CP/M 3 client

On the CP/M 3 boot disk, extract the CP/M 3 library from user area 4
into user area 0. Use `NDOS3` to load the networking extension, then
log in and assign the shared drive.

```text
A>NULU 4:CPN3Z8C
...
-READY A0:>-E *.*
...
-Extract members A0:>-X
...
A>NDOS3
...
A>LOGIN
A>NETWORK K:=C:[0]
A>TYPE K:HELLO.TXT
Hello from the SD card.
A>
```

## Build or locate the client archives

If you're using an older RomWBW disk that lacks the client, you can
rebuild the disk image or use your CP/M disk utilities to copy the
appropriate library into it. The RomWBW build makes both libraries
during `Source shared` and puts each in user area 4 of its matching
disk. You'll find copies called `cpn12z8c.lbr` and `cpn3z8c.lbr` in
`guest/RomWBW/Binary/CPNET/`.

If you've already built the host tools and just want the two libraries,
run this command from the z80ctrl repository root.

```sh
make -C guest/RomWBW/Source/CPNET cpn12z8c.lbr cpn3z8c.lbr
```

This command leaves the libraries in `guest/RomWBW/Source/CPNET/`.
The CP/M 2.2 library contains the z80ctrl DMA version of `SNIOS.SPR`.
The CP/M 3 library includes `NDOS3.COM` built with that same SNIOS.

- [RomWBW build instructions](romwbw.md#build-the-rom-and-disk-image)

## Check the server clock

If your board has a working RTC, try `RDATE` at the CP/M prompt after
you log in. It asks the server for the time. You can also run `WDATE`
under RomWBW to read the same clock through HBIOS. If you have trouble
reading the time, try `date` at the monitor before booting CP/M.

## Manage exports

You can share several directories at once. At the monitor,
`share DRIVE DIRECTORY` shares a directory for reading and writing.
Choose a server drive from `A` through `H`, or use its number from 0
through 7. A relative path starts in the monitor's current directory,
so you can share the directory you're in with `.` or its parent with
`..`. Type `share` by itself to see each shared directory and whether
you can write to it. When you're through, `netunmount C` removes the
share we used here. To remove all shares, type `netunmount all`.

Use `share C /SHARE ro` at the monitor for a read-only export.

If CP/M can't find `HELLO.TXT`, check each side of the assignment.

1. At the monitor, use `dir /SHARE` to check that the directory contains
   the file. Use `share` to check that `C:` points to that directory.
2. In CP/M, use `CPNETSTS` to check that `K:` refers to drive `C:`
   on node `00`. Use user area 0 for files in the shared directory.
   Area 4 holds the client library on the boot disk.

If the client itself won't load, check that you unpacked the z80ctrl
DMA library for your version of CP/M. There are also serial and
Ethernet versions of CP/NET. For a closer look at what the server is
doing, you can turn logging on at the monitor with `netdbg on` and
turn it off again with `netdbg off`.

Programs can also share directories through the guest mount service.
That service can make a share read-only. If a program gives it a
relative path for a drive that already has a share, the path starts
in that drive's shared directory.

- [Guest mount and packet protocol](../reference/dma-and-byte-io.md#cpnet-mount-and-info-0x140x15)
- [CP/NET firmware](../../firmware/lib/emulation/cpnet.c)
