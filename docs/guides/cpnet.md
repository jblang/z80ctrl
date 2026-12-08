# Read an SD card file from CP/M with CP/NET

Use CP/NET on the [z80ctrl RomWBW build](romwbw.md) to access a FAT directory
on the same SD card. z80ctrl firmware is server node `00`. The client
talks to it through port `07h`, so this setup only needs the board, card,
and serial console.

## Export a directory

From the host, create `SHARE` on the FAT32 card and save a plain text
file `HELLO.TXT` in it with one line, `Hello from the SD card.`.
Keep the boot files from the [RomWBW card setup](romwbw.md#prepare-the-sd-card).

```text
/
├── ROMWBW/
│   ├── ROMWBW.ROM
│   ├── COMBO.IMG
│   └── DISKS.CFG
└── SHARE/
    └── HELLO.TXT
```

At the z80ctrl monitor, export the directory as server drive `C:`.

```text
z80ctrl:/>netmount C /SHARE
mounted C: -> /SHARE
z80ctrl:/>netmount
C: /SHARE (R/W)
```

Then start RomWBW and boot the combo disk's CP/M 2.2 slice. To use CP/M 3,
boot its slice instead and follow the CP/M 3 procedure below.

## Start the CP/M 2.2 client

1. At the CP/M boot drive prompt in user area 0, enter `NULU 4:CPN12Z8C`.
   In NULU, enter `-E *.*` to extract the files to user area 0 and
   `-X` to return to CP/M. The package supplies `CPNETLDR.COM`,
   `NDOS.SPR`, `SNIOS.SPR`, and the client utilities.
2. At the CP/M prompt, enter `CPNETLDR`. Check for the CP/NET 1.2 loader
   completion message. Enter `LOGIN` to start the session.
3. Choose a client drive letter that is free. This example uses `K:`.
   Enter the following at the CP/M prompt:

   ```text
   A>NETWORK K:=C:[0]
   A>TYPE K:HELLO.TXT
   Hello from the SD card.
   ```

   `K:` is the drive letter the client uses. `C:` is the server drive
   exported from `/SHARE`. `[0]` selects server node `00`. Run
   `CPNETSTS` to inspect that mapping.

## Start the CP/M 3 client

At the CP/M 3 boot drive prompt in user area 0, open `NULU 4:CPN3Z8C`,
extract with `-E *.*`, and leave the library with `-X`. Run `NDOS3`
and check that it returns to CP/M after installing its networking
extension. Run `LOGIN`, then `NETWORK K:=C:[0]` and
`TYPE K:HELLO.TXT` as in the CP/M 2.2 example.

## Build or locate the client archives

The [RomWBW build](romwbw.md#build-the-rom-and-disk-image) builds the
client archives during `Source shared` and adds them to user area 4
of the corresponding CP/M disk slices during the image build.
The archives are `guest/RomWBW/Binary/CPNET/cpn12z8c.lbr` and
`guest/RomWBW/Binary/CPNET/cpn3z8c.lbr`.

To build just the archives after building the host tools, run from the
host repository root:

```sh
make -C guest/RomWBW/Source/CPNET cpn12z8c.lbr cpn3z8c.lbr
```

With these explicit targets, the files are written under
`guest/RomWBW/Source/CPNET/`. The CP/M 2.2 library uses the DMA
`SNIOS.SPR`. The CP/M 3 library uses the `NDOS3.COM` generated with
the same DMA SNIOS. For a disk image built before those packages were
available, rebuild the matching image or transfer the archive into the
CP/M filesystem on the image using its CP/M utilities.

## Check the clock and manage exports

With the AVR RTC fitted and running, enter `RDATE` at the CP/M prompt
after logging in. This reads the clock through server node `00`.
The December 7, 2026 board run reported 23:31:43 on December 7 and
`WDATE` reported 23:31:44 on the same clock. Check the monitor's `date`
before booting if clock reads fail.
[Rev 6 verification record](../../firmware/ROMWBW_CPNET.md#verification-record)

At the monitor:

- `netmount` lists current exports with read/write or read-only status.
  Use `A`–`H` or decimal 0–7 for the server drive. A monitor mount
  resolves relative paths from the current SD directory. `.` is the
  current directory and `..` walks to its parent.
- `netmount DRIVE DIRECTORY` exports read/write. The guest mount
  service supports read-only exports and resolves a relative path
  from the current export for that drive when one exists.
- `netunmount C` removes the sample export. `netunmount all` removes
  all exports. `netdbg on` and `netdbg off` control server logging.
- Use CP/M user area 0 for the exported files. User area 4 is where
  the client archive lives on the CP/M boot disk.

If `TYPE` cannot find the test file, check that `dir /SHARE` lists it
at the monitor, `netmount` shows server drive `C:`, and the client
maps the intended letter to that drive on node `00`. If loading fails,
check the CP/M version and archive name. The serial and Ethernet
packages use different transports from the z80ctrl DMA archives.

[CP/NET firmware](../../firmware/lib/emulation/cpnet.c) ·
[Guest mount and packet protocol](../reference/dma-and-byte-io.md#cpnet-mount-and-info-0x140x15)
