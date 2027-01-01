# RomWBW on z80ctrl

RomWBW gives you a choice of CP/M systems on one disk image, along with
BASIC, Forth and a game in ROM. You'll need a z80ctrl with the [512 KiB
CPU/RAM/RTC companion board], the current [monitor firmware] and a [prepared
SD card]. Check that `/ROMWBW/ROMWBW.ROM`, `/ROMWBW/SIMH.ROM` and
`/ROMWBW/HD0.IMG` are on it.

If you already have a RomWBW disk with your own files on it, [upgrade the
disk] when you install new firmware.

## Start the ROM and choose a disk slice

At the z80ctrl prompt, enter `romwbw` (or `romwbw /romwbw/simh.rom` to boot
the bundled `SBC_simh_z80ctrl` SIMH-driver ROM instead of the native
`RCZ80_z80ctrl_ram` build). The monitor automatically mounts
HD0.IMG in slot A for block disk unit 0 (`Z8CDSK0:`). When the device list
appears, look for `Z8CDSK0:` (the disk image on your SD card). In this example
it is disk 1.

Floppies mounted in A–H and hard disks mounted in I–L appear empty to RomWBW
without warnings. To replace a manual mount, press Ctrl+] at the boot prompt,
enter `reset` to end the session, unmount that slot and try `romwbw` again.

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
Disk 1      Z8CDSK0:    Hard Disk         49MB,LBA

z80ctrl [RCZ80_z80ctrl_ram] Boot Loader
```

RomWBW discovers the usable mounted hard disks and their capacities.
The prepared card has one 49 MiB image. To change mounts, press Ctrl+]
at the boot prompt and enter `reset` at the monitor before replacing an
image. Then start the ROM again.

Each *slice* in the disk image acts as a separate disk. At
`Boot [H=Help]:`, enter the disk number followed by `.0` to boot
CP/M 2.2 from slice 0. Here the command is `1.0`. Enter `H` at this
prompt to see the other [boot menu programs].

```text
Boot [H=Help]: 1.0

Booting Disk Unit 1, Slice 0, Sector 0x00000800...

Volume "CP/M 2.2" [0xD000-0xFE00, entry @ 0xE600]...

CBIOS v3.7.0-dev.28 [WBW]

Configuring Drives...

  A:=Z8CDSK0:0
  B:=MD0:0
  C:=Z8CDSK0:1
  D:=Z8CDSK0:2
  E:=Z8CDSK0:3
  F:=Z8CDSK0:4
  G:=Z8CDSK0:5
  H:=Z8CDSK0:6
  I:=Z8CDSK0:7

  2079 Disk Buffer Bytes Free

CP/M-80 v2.2, 54.0K TPA

A>
```

At `A>`, you’re running CP/M. Drive `A:` is the slice you booted and
`B:` is the RAM disk. Enter `DIR` to list the programs on `A:`. The
[CP/M 2.2 disk catalog] describes them. To return to z80ctrl, wait for
the CP/M prompt, then press **Ctrl+]**.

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
| 0 | [CP/M 2.2] | Boot this slice to run classic CP/M programs or [share files with CP/NET]. |
| 1 | [ZSDOS 1.1 (Z-System)] | Run CP/M 2.2 applications with file date and time stamps. This slice pairs ZSDOS with the ZCPR-DJ command prompt. |
| 2 | [NZ-COM] | Try a customizable command prompt with aliases for frequently used commands. This slice starts ZSDOS, then loads the ZCPR 3.4 environment automatically. |
| 3 | [CP/M 3 (CP/M Plus)] | Digital Research’s successor to CP/M 2.2 uses banked memory to give applications more room. It also includes an interactive help system. |
| 4 | [ZPM3] | Run CP/M 3 programs alongside ZCPR3 command-line utilities. Most utilities live in user area 15, and you can launch them from any user area. |
| 5 | [Word Processing] | This slice holds WordStar 4 and the ZDE text editor. At the CP/M 2.2 prompt above, run `ASSIGN G:=1.5`, then `DIR G:WS.COM` to check the assignment. |

RomWBW’s user guide covers [booting from disk][guide to booting from disk]
and the [combo disk contents].

## Share SD card files with CP/NET

The CP/M 2.2 and CP/M 3 slices include CP/NET, which opens a directory on the
SD card as a CP/M drive. To copy files between that directory and this disk,
[share files with CP/NET].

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

[512 KiB CPU/RAM/RTC companion board]: ../hardware/cpu-ram-rtc.md
[monitor firmware]: firmware-installation.md
[CP/M 2.2 disk catalog]: https://wwarthen.github.io/RomWBW/Catalog/#cpm-22
[CP/M 2.2]: https://wwarthen.github.io/RomWBW/UserGuide/#digital-research-cpm-22
[ZSDOS 1.1 (Z-System)]: https://wwarthen.github.io/RomWBW/UserGuide/#z-system
[NZ-COM]: https://wwarthen.github.io/RomWBW/UserGuide/#nzcom-automatic-z-system
[CP/M 3 (CP/M Plus)]: https://wwarthen.github.io/RomWBW/UserGuide/#digital-research-cpm-3
[ZPM3]: https://wwarthen.github.io/RomWBW/UserGuide/#zpm3
[Word Processing]: https://wwarthen.github.io/RomWBW/Catalog/#word-processing
[share files with CP/NET]: cpnet.md
[prepared SD card]: sd-card.md
[upgrade the disk]: sd-card.md#upgrade-a-romwbw-disk
[boot menu programs]: #boot-menu-programs
[guide to booting from disk]: https://wwarthen.github.io/RomWBW/UserGuide/#starting-operating-systems-from-disk
[combo disk contents]: https://wwarthen.github.io/RomWBW/UserGuide/#combo-hard-disk-image
