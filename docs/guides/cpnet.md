# Share SD card files with CP/NET

CP/NET gives a directory on the SD card a drive letter inside CP/M, so you
can edit a file on your computer and open it by name in your CP/M tools.
You'll need a card that [boots RomWBW]. To run a single CP/M program without
booting a disk, see [CP/M programs from the SD card].

Here you’ll use `K:` for the shared directory and `A:` for the CP/M boot disk.

## Export a directory

On your computer, open the prepared card and create a directory named
`SHARE` alongside `ROMWBW`. In `SHARE`, save a plain text file named
`HELLO.TXT` containing the line `Hello from the SD card.`

Put the card back in the board. At the z80ctrl monitor, share the directory
as server drive `C:`. Enter `share` to check the assignment. `(R/W)` means
CP/M can read and write files there.

```text
z80ctrl:/>share C /SHARE
mounted C: -> /SHARE
z80ctrl:/>share
C: /SHARE (R/W)
```

## Start CP/NET and map the drive

At the monitor, enter `romwbw`. Boot one of the two disk slices below,
then run its CP/NET loader once per session. You’ll find it on the boot
drive (`A:`) in the default user area (0).

| System | Boot entry when the SD disk is unit 1 | Command at `A>` | Startup message |
| --- | --- | --- | --- |
| CP/M 2.2 | `1.0` | `CPNETLDR` | `CP/NET 1.2 loading complete.` |
| CP/M 3 | `1.3` | `NDOS3` | `NDOS3 Started.` |

Map the shared directory to an unused CP/M drive letter. Here `K:` is the
letter you’ll type in CP/M, and `C:[0]` selects the monitor’s share on
server 0. Read the file to check the mapping.

```text
A>NETWORK K:=C:[0]
A>TYPE K:HELLO.TXT
Hello from the SD card.
```

If `TYPE` can’t find the file, check `dir /SHARE` and `share` at the
monitor. The first should list `HELLO.TXT` and the second should show
`C: /SHARE`. When you boot CP/M again, repeat the loader and `NETWORK`
commands.

## Copy a file in either direction

`PIP` takes the destination first. To copy the shared file to the boot
drive under the same name, enter the following at the CP/M prompt.

```text
A>PIP A:=K:HELLO.TXT
A>TYPE A:HELLO.TXT
Hello from the SD card.
```

To write a file back to the SD card, give the copy a new name.

```text
A>PIP K:BACK.TXT=A:HELLO.TXT
```

When CP/M returns to its prompt, press **Ctrl+]** to return to the
monitor. Enter `dir /SHARE`. You should see both `HELLO.TXT` and `BACK.TXT`.

If you switch CP/M user areas, you’ll still see the same files on `K:`.
For binary files, keep the original byte count. `PIP` copies in 128-byte
records, so a 129-byte file copied to CP/M 3 and back can occupy 256 bytes.

## Manage exports

You can share several SD card directories at once. For example, keep
`/SHARE` read-only for originals and use `/WORK` for files you want to
write. At the z80ctrl monitor, create `/WORK` if needed, then give it a
free server drive letter from `A:` through `H:`.

```text
z80ctrl:/>mkdir /WORK
z80ctrl:/>share C /SHARE ro
mounted C: -> /SHARE
z80ctrl:/>share D /WORK
mounted D: -> /WORK
z80ctrl:/>share
C: /SHARE (R/O)
D: /WORK (R/W)
```

After booting CP/M and loading CP/NET, map the two directories and copy
a file from the read-only drive to the writable one.

```text
A>NETWORK K:=C:[0]
A>NETWORK L:=D:[0]
A>PIP L:=K:HELLO.TXT
```

Back at the monitor, `dir /WORK` should list `HELLO.TXT`. To allow writes
to `/SHARE` again, enter `share C /SHARE` and check for `(R/W)` with
`share`. Use `unshare C` to remove just that export or `unshare all` to
remove every export. The files stay on the SD card.

[boots RomWBW]: romwbw.md
[CP/M programs from the SD card]: cpm-on-fat.md
