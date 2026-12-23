# RomWBW on z80ctrl

Start with the prepared SD card files in the [z80ctrl Rev 6 package].
They include RomWBW and a bootable CP/M disk for a Rev 6 z80ctrl with
the [512 KiB CPU/RAM/RTC companion board]. The matching [monitor firmware]
is `firmware/firmware.hex` in the same ZIP.

Extract the ZIP on your computer. Copy **the contents of `sd_card/`**
to the root of an empty FAT32 card. You should see `/ROMWBW/ROMWBW.ROM`
and `/ROMWBW/HD0.IMG` on the card.

## Start the ROM and choose a disk slice

At the z80ctrl prompt, enter `romwbw`. The monitor automatically mounts
HD0.IMG in slot B for HDSK unit 0. When the device list appears,
look for `HDSK0:`, the disk image on your SD card. In this example
it is disk 1.

If the monitor reports an incompatible geometry, check the named slot
with `mount`. If needed, press Ctrl+] at the boot prompt, enter `reset`
to end the session, unmount that slot and try `romwbw` again.

```text
z80ctrl:/>romwbw

RomWBW HBIOS v3.7.0-dev.28, 2026-12-22

z80ctrl [RCZ80_z80ctrl_ram] Z80 @ 10.000MHz
0 MEM W/S, 1 I/O W/S, Z80CTRL MMU
0KB ROM, 512KB RAM, HEAP=0x5BA0

...

Unit        Device      Type              Capacity/Mode
----------  ----------  ----------------  --------------------
Char 0      SSER0:      RS-232            115200,8,N,1
Disk 0      MD0:        RAM Disk          256KB,LBA
Disk 1      HDSK0:      Hard Disk         49MB,LBA

z80ctrl [RCZ80_z80ctrl_ram] Boot Loader
```

RomWBW discovers the usable mounted hard disks and their capacities.
The prepared card has one 49 MiB image. To change mounts, press Ctrl+]
at the boot prompt and enter `reset` at the monitor before replacing an
image. Then start the ROM again.

Each *slice* in the disk image acts as a separate disk. At
`Boot [H=Help]:`, enter the disk number followed by `.0` to boot
CP/M 2.2 from slice 0. Here the command is `1.0`. Enter `H` at this
prompt to see the other [boot menu programs](#boot-menu-programs).

```text
Boot [H=Help]: 1.0

Booting Disk Unit 1, Slice 0, Sector 0x00000800...

Volume "CP/M 2.2" [0xD000-0xFE00, entry @ 0xE600]...

CBIOS v3.7.0-dev.28 [WBW]

Configuring Drives...

  A:=HDSK0:0
  B:=MD0:0
  C:=HDSK0:1
  D:=HDSK0:2
  E:=HDSK0:3
  F:=HDSK0:4
  G:=HDSK0:5
  H:=HDSK0:6
  I:=HDSK0:7

  2079 Disk Buffer Bytes Free

CP/M-80 v2.2, 54.0K TPA

A>
```

At `A>`, you’re running CP/M. Drive `A:` is the slice you booted and
`B:` is the RAM disk. Enter `DIR` to list the programs on `A:`. The
[CP/M 2.2 disk catalog] describes them. To return to z80ctrl, wait for
the CP/M prompt, then press **Ctrl+]**.

To copy files between this disk and a directory on the SD card, follow
the [CP/NET file sharing steps].

## Operating systems on the prepared disk

To try another system, start `romwbw` again and enter `S` at the boot
prompt. The `Un.Sl` column shows what to type for each slice. For example,
`1.3` boots CP/M 3 from disk 1.

```text
Boot [H=Help]: S

Un.Sl Label
----- ----------------
1.0   CP/M 2.2
1.1   ZSDOS 1.1
1.2   NZ-COM
1.3   CP/M 3
1.4   ZPM3
1.5   Word Processing
...
Boot [H=Help]:
```

The six labels indicate the bootable slices in the prepared image.
If the labels are missing, check the mounted images with `mount` at the
z80ctrl prompt.

| Slice | System | What you can do with it |
| --- | --- | --- |
| 0 | [CP/M 2.2] | Boot this slice to run classic CP/M programs and follow the file-sharing example below. |
| 1 | [ZSDOS 1.1 (Z-System)] | Run CP/M 2.2 applications with file date and time stamps. This slice pairs ZSDOS with the ZCPR-DJ command prompt. |
| 2 | [NZ-COM] | Try a customizable command prompt with aliases for frequently used commands. This slice starts ZSDOS, then loads the ZCPR 3.4 environment automatically. |
| 3 | [CP/M 3 (CP/M Plus)] | Digital Research’s successor to CP/M 2.2 uses banked memory to give applications more room. It also includes an interactive help system. |
| 4 | [ZPM3] | Run CP/M 3 programs alongside ZCPR3 command-line utilities. Most utilities live in user area 15, and you can launch them from any user area. |
| 5 | [Word Processing] | This slice holds WordStar 4 and the ZDE text editor. At the CP/M 2.2 prompt above, run `ASSIGN G:=1.5`, then `DIR G:WS.COM` to check the assignment. |

RomWBW’s user guide covers [booting from disk][guide to booting from disk]
and the [combo disk contents].

## Update an existing disk

A new firmware release can need new CP/NET clients on your RomWBW disk. The
disk in the ZIP already has them. To keep your own CP/M files, put both disks
on the card, boot the new one and copy its clients to yours. You can do this
even if the old clients no longer start.

1. Back up the whole card, including `/ROMWBW/HD0.IMG`. Keep the firmware
   that goes with it in case you want to go back.
2. Upload `firmware/firmware.hex` from the ZIP as described in [monitor
   firmware]. On your computer, copy the contents of `sd_card/` to the card,
   **except `romwbw/hd0.img` and any disk images in `SIMH/` you want to
   keep**. Copy the ZIP's `hd0.img` to the card as `/ROMWBW/HD1.IMG`. If you
   already have an `HD1.IMG`, use the next free number.
3. At the monitor, enter `romwbw`. In this example your disk is unit 1 and
   the new one is unit 2. Enter `2.3` to boot CP/M 3 from the new disk and
   check the drive letters it lists.

```text
Boot [H=Help]: 2.3
...
  A:=HDSK1:3
  B:=MD0:0
  C:=HDSK0:0
  D:=HDSK0:1
  E:=HDSK0:2
  F:=HDSK0:3
  G:=HDSK1:0
...
A>
```

Here your CP/M 2.2 slice (`HDSK0:0`) is `C:` and your CP/M 3 slice
(`HDSK0:3`) is `F:`. The new ones are `G:` and `A:`. If your list is
different, change the letters in the commands below to match. **The drive
before the equals sign receives the file.**

Save your old clients under new names, then copy the new ones.

```text
A>PIP C:SNIOSOLD.SPR=C:SNIOS.SPR[OV]
A>PIP C:SNIOS.SPR=G:SNIOS.SPR[OV]
A>PIP F:NDOS3OLD.COM=F:NDOS3.COM[OV]
A>PIP F:NDOS3.COM=A:NDOS3.COM[OV]
```

User area 4 holds a library with another copy of each client. Update those
too, so you don't reinstall an old client from them later.

```text
A>PIP C:CPN12OLD.LBR=C:CPN12Z8C.LBR[G4OV]
A>PIP C:CPN12Z8C.LBR[G4]=G:CPN12Z8C.LBR[G4OV]
A>PIP F:CPN3OLD.LBR=F:CPN3Z8C.LBR[G4OV]
A>PIP F:CPN3Z8C.LBR[G4]=A:CPN3Z8C.LBR[G4OV]
```

Press **Ctrl+]** to return to the monitor, then close both disks. Move the
new disk out of `/ROMWBW` so it isn't mounted next time.

```text
z80ctrl:/>reset
z80ctrl:/>unmount C:
z80ctrl:/>unmount B:
z80ctrl:/>ren /ROMWBW/HD1.IMG /NEWDISK.IMG
```

Follow the CP/NET steps below on `1.0` and `1.3` to check both clients. If
one prints `Init Err`, it doesn't match the firmware. Repeat its copy
commands. When both work, you can delete `/NEWDISK.IMG`. To go back, restore
the card from your backup and upload the old firmware.

## Share SD card files with CP/NET

CP/NET lets CP/M open a directory on the SD card as a drive. Here you’ll
use `K:` for that directory and `A:` for the CP/M boot disk.

### Export a directory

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

### Start CP/NET and map the drive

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

### Copy a file in either direction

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

### Manage exports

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

## Boot menu programs

At the RomWBW boot prompt, enter `H` to see the menu. To start a program
from ROM, enter its letter and press Enter.

```text
Boot [H=Help]: H

  <u>[.<s>]   - Boot from Disk <Unit>[.<Slice>]
  D           - Device Inventory
  S           - Slice Inventory
  W           - RomWBW Configure
  O           - Hardware Monitor
  M           - Monitor
  C           - CP/M 2.2
  Z           - Z-System
  N           - Network Boot
  B           - BASIC
  T           - Tasty BASIC
  F           - Forth
  P           - Play a Game
  X           - XModem Flash Updater
  U           - User App
  I <u> [<b>] - Console Interface <Unit> [<Baud>]
  V [<v>]     - View/Set HBIOS Diagnostic [Verbosity>]
  R           - Reboot System
```

| Key | What it does | More information |
| --- | --- | --- |
| `D`, `S` | View the attached devices (`D`) or the disk and slice numbers you can boot (`S`). | [Device inventory](https://wwarthen.github.io/RomWBW/UserGuide/#listing-device-inventory) · [Disk slices](https://wwarthen.github.io/RomWBW/UserGuide/#hard-disk-slices) |
| `W` | The configuration utility reports `NVRAM Not Found` and exits. The SIMH clock exposes only the time and date. | [Configuration options](https://wwarthen.github.io/RomWBW/UserGuide/#setting-nvram-options) |
| `O`, `M` | On z80ctrl, the hardware monitor entry (`O`) returns to the boot loader. Use `M` for the RomWBW monitor to inspect memory or load a program. | [RomWBW monitor commands](https://wwarthen.github.io/RomWBW/Applications/#monitor-commands) |
| `C`, `Z` | Start CP/M 2.2 (`C`) or Z-System (`Z`) directly from ROM. | [ROM CP/M 2.2](https://wwarthen.github.io/RomWBW/Applications/#cpm-22) · [ROM Z-System](https://wwarthen.github.io/RomWBW/Applications/#z-system) |
| `N` | Boot from a network server with a supported Ethernet module. | [Network boot requirements](https://wwarthen.github.io/RomWBW/UserGuide/#network-boot) |
| `B` | Run Microsoft BASIC for the NASCOM. | [BASIC](https://wwarthen.github.io/RomWBW/Applications/#basic) |
| `T` | Run Tasty BASIC, a small BASIC interpreter with integer arithmetic and single-letter variables. | [Tasty BASIC commands](https://wwarthen.github.io/RomWBW/Applications/#tastybasic) |
| `F` | Use CamelForth to evaluate expressions and define new Forth words interactively. | [Forth](https://wwarthen.github.io/RomWBW/Applications/#forth) |
| `P` | Play 2048, a sliding-tile puzzle for a color ANSI terminal. | [2048 controls](https://wwarthen.github.io/RomWBW/Applications/#play-a-game-2048) |
| `X` | Open the XModem updater for boards with flash ROM. On the z80ctrl companion board, the ROM image lives on the SD card. | [XModem Flash Updater](https://wwarthen.github.io/RomWBW/Applications/#xmodem-flash-updater) |
| `U` | Launch the sample user application. Press a key to return to the boot loader. | [User application](https://wwarthen.github.io/RomWBW/Applications/#user-application) |
| `I`, `V`, `R` | Select the console (`I`), change diagnostic output (`V`) or restart RomWBW (`R`). Set the UART baud rate at the z80ctrl monitor. | [Boot loader settings](https://wwarthen.github.io/RomWBW/UserGuide/#system-management) |

[z80ctrl Rev 6 package]: https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[512 KiB CPU/RAM/RTC companion board]: ../hardware/cpu-ram-rtc.md
[monitor firmware]: firmware-installation.md
[CP/M 2.2 disk catalog]: https://wwarthen.github.io/RomWBW/Catalog/#cpm-22
[CP/M 2.2]: https://wwarthen.github.io/RomWBW/UserGuide/#digital-research-cpm-22
[ZSDOS 1.1 (Z-System)]: https://wwarthen.github.io/RomWBW/UserGuide/#z-system
[NZ-COM]: https://wwarthen.github.io/RomWBW/UserGuide/#nzcom-automatic-z-system
[CP/M 3 (CP/M Plus)]: https://wwarthen.github.io/RomWBW/UserGuide/#digital-research-cpm-3
[ZPM3]: https://wwarthen.github.io/RomWBW/UserGuide/#zpm3
[Word Processing]: https://wwarthen.github.io/RomWBW/Catalog/#word-processing
[CP/NET file sharing steps]: #share-sd-card-files-with-cpnet
[guide to booting from disk]: https://wwarthen.github.io/RomWBW/UserGuide/#starting-operating-systems-from-disk
[combo disk contents]: https://wwarthen.github.io/RomWBW/UserGuide/#combo-hard-disk-image
