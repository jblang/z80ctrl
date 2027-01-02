# Prepare or upgrade the SD card

z80ctrl keeps its programs and disk images on a FAT32 SD card. The [latest
package] has a set of files ready to copy that work identically on Rev 6 and
Rev 4. You can start with an empty card or upgrade one you've been using and
keep the files on it.

The firmware and the programs on the card must come from the same package or
build. If you [build your own firmware], stage a matching card and use it in
place of the package's `sd_card/` directory.

## Prepare a new card

1. Start with an empty FAT32 card. If you need to format it, back up its
   contents, select the correct removable drive in your computer's
   formatting tool, and choose FAT32. The firmware can't read exFAT. Some
   formatting tools only offer FAT32 on cards of 32 GB or less.
2. Extract the ZIP and copy **the contents of `sd_card/`** to the root of the
   card. You should see `AUTOEXEC.Z8C`, `TOOLS/`, `DEV/`, `DOCS/`, `GAMES/`,
   `examples/`, `tests/`, `SIMH/`, `romwbw/` and `zsdos.bin` there.
3. Put the card in the board and switch it on. If you haven't installed the
   monitor yet, [upload the firmware] first.

Run the supplied CP/M test program to check the card.

```text
Z:\>cd /TESTS
Z:\TESTS>cpmtest.com
CP/M BDOS is ready.

Z:\TESTS>
```

## Edit, assemble and run a program

The prepared card puts `path /TOOLS;/DEV/Z80ASM` in `/AUTOEXEC.Z8C`, so `ZDE`,
`Z80ASM`, `SLRNK` and `SLRIB` are ready from any directory. Run the starter
program in `/DEV/DRASM` with `ASM` and `LOAD`, edit the message with `ZDE`
(**Ctrl+Q** then `A` opens Find/Replace; **Ctrl+K** then `X` saves and exits),
then rebuild and run it again.

```text
Z:\>cd /DEV/DRASM
Z:\DEV\DRASM>ASM HELLO
...
Z:\DEV\DRASM>LOAD HELLO
...
Z:\DEV\DRASM>HELLO.COM
Hello World from CP/M!

Z:\DEV\DRASM>ZDE HELLO.ASM
(press Ctrl+Q then A, Find: World, Change to: z80ctrl, Chg? Y, Ctrl+K then X)
Z:\DEV\DRASM>ASM HELLO
...
Z:\DEV\DRASM>LOAD HELLO
...
Z:\DEV\DRASM>HELLO.COM
Hello z80ctrl from CP/M!

Z:\DEV\DRASM>
```

## What's on the card

| Path | What it's for |
| --- | --- |
| `AUTOEXEC.Z8C` | Sets the default `path /TOOLS;/DEV/Z80ASM` search path at startup. |
| `TOOLS/` | `ZDE`/`ZDENST`, `ZSID`, `DDT`, `MBASIC` and archive extractors (`LBREXT`, `UNCR`, `UNARC`, `UNZIP`). |
| `DEV/` | Compilers, assemblers and sample programs: `Z80ASM/` (on default path), `M80/` (`M80`/`L80`/`LIB80`/`CREF80`), `DRASM/` (`ASM`/`LOAD`/`MAC`/`RMAC`/`LINK`/`LIB`/`XREF`), `HITECHC/`, `TPASCAL/`, `BASCOM/` and `BBCBASIC/`. |
| `DOCS/` | Third-party notices (`LICENSES.TXT`), `README.TXT`, and `DOCS/ZSDOS/` (source and license for `zsdos.bin`). |
| `GAMES/` | Creative Computing BASIC Games (`CCGAMES/`, 102 games with `MENU.BAS`, run with `MBASIC` from `TOOLS/`) and Infocom interactive fiction (`INFOCOM/`: *Zork I–III*, *Planetfall*, and *The Hitchhiker's Guide to the Galaxy*). |
| `examples/` | Native `.PRG` examples from the [native programming guide], their SLR-ready `.Z80` sources and `Z80CTRL.ASM`. |
| `tests/` | Programs that check the board and firmware. |
| `romwbw/` | The [RomWBW] ROMs (`romwbw.rom`, `simh.rom`) and combo disk (`hd0.img`). They go together. |
| `SIMH/` | [AltairZ80 disk images], including CP/M 2.2, CP/M 3, `APP.DSK` and empty 8 MiB hard disks (`I.DSK`–`L.DSK`). |
| `zsdos.bin` | Lets you run [CP/M programs from the SD card]. |
| `SIMHBOOT.BIN` | The 256-byte bootstrap for AltairZ80 images. |
| `FONT.BIN` | The 2,048-byte font for TMS9918A text and tile modes. |

Leave `zsdos.bin`, `SIMHBOOT.BIN` and `FONT.BIN` in the root, where the
monitor looks for them. Invoke HI-TECH C as `C.COM` (or `C309`) because bare
`c` is the monitor debugger alias.

## Software compatibility

The table below is generated from `firmware/scripts/sd_catalog.json`. Results
match each program's SHA-256 digest and reset to `untested` whenever a binary
changes.

<!-- BEGIN GENERATED COMPATIBILITY TABLE -->

| Program | Version / Digest | Standalone ZSDOS | RomWBW CP/M 2.2 | RomWBW CP/M 3 | AltairZ80 | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| `TOOLS/ZDE.COM` | 1.9 (`be971846`) | passed (host) | untested | untested | untested | ANSI/VT100 80x24 terminal |
| `DEV/Z80ASM/Z80ASM.COM` | 1.32 (`40c84951`) | passed (host) | untested | untested | untested | Zilog/Mostek Z80 relocating macro assembler with sample sources. |
| `DEV/Z80ASM/SLRNK.COM` | 1.31 (`344d061c`) | passed (host) | untested | untested | untested | Linker for Z80ASM and Microsoft .REL files. |
| `DEV/Z80ASM/SLRIB.COM` | 1.30 (`cf82a2d1`) | untested | untested | untested | untested | SLR librarian utility. |
| `DEV/M80/M80.COM` | 3.44 (`8729b411`) | passed (host) | untested | untested | untested | Microsoft MACRO-80 assembler (8080 and Z80 syntax) with HELLO.MAC sample. |
| `DEV/M80/L80.COM` | 3.44 (`7407f61e`) | passed (host) | untested | untested | untested | Link-80 linker for M80, BASCOM, and FORTRAN-80. |
| `DEV/M80/LIB80.COM` | 3.44 (`28f5af4a`) | untested | untested | untested | untested | Microsoft .REL librarian. |
| `DEV/M80/CREF80.COM` | 3.44 (`2e616ed6`) | untested | untested | untested | untested | Microsoft cross-reference generator. |
| `DEV/DRASM/ASM.COM` | 2.0 (`ef403388`) | passed (host) | untested | untested | untested | Standard CP/M 2.2 8080 assembler. |
| `DEV/DRASM/LOAD.COM` | CP/M 2.2 (`c885d061`) | passed (host) | untested | untested | untested | Converts Intel HEX output from ASM/MAC to .COM. |
| `DEV/DRASM/MAC.COM` | 2.0 (`aad715f6`) | passed (host) | untested | untested | untested | 8080 macro assembler with sample HELLO.ASM. |
| `DEV/DRASM/RMAC.COM` | 1.1 (`5c012921`) | passed (host) | untested | untested | untested | Relocating 8080 macro assembler. |
| `DEV/DRASM/LINK.COM` | 1.31 (`71411591`) | passed (host) | untested | untested | untested | Digital Research linker for RMAC .REL files. |
| `DEV/DRASM/LIB.COM` | CP/M 2.2 (`2a7d7214`) | untested | untested | untested | untested | Digital Research library manager. |
| `DEV/DRASM/XREF.COM` | CP/M 2.2 (`75bb1b8c`) | untested | untested | untested | untested | Cross-reference utility for MAC/RMAC. |
| `TOOLS/ZSID.COM` | 1.4 (`7a3a3ff3`) | passed (host) | untested | untested | untested | Z80 symbolic debugger patched for RST 6. |
| `TOOLS/DDT.COM` | 2.2 (`bc4b0f08`) | passed (host) | untested | untested | untested | 8080 debugger patched for RST 6. |
| `TOOLS/MBASIC.COM` | 5.21 (`29d957fc`) | passed (host) | untested | untested | untested | Interactive BASIC-80 interpreter (Rev. 5.21). |
| `TOOLS/LBREXT.COM` | 3.6 (`8aa54bb9`) | passed (host) | untested | untested | untested | Extracts .LBR members and restores ZSDOS timestamps. |
| `TOOLS/UNCR.COM` | CP/M (`5ccea696`) | passed (host) | untested | untested | untested | Decompresses .?Z? files. |
| `TOOLS/UNARC.COM` | 1.1 (`4d06d66f`) | passed (host) | untested | untested | untested | Extracts .ARC and .ARK archives. |
| `TOOLS/UNZIP.COM` | 0.4-1 (`9875a7c8`) | passed (host) | untested | untested | untested | Extracts .ZIP archives on CP/M. |
| `DEV/HITECHC/C.COM` | 3.09-21 (`ccdf409a`) | limited (host) | untested | untested | untested | Invoke as C.COM or C309; monitor alias c shadows bare C |
| `DEV/TPASCAL/TURBO.COM` | 3.01A (`f869b77f`) | passed (host) | untested | untested | untested | ANSI/VT100 terminal |
| `DEV/BASCOM/BASCOM.COM` | 5.30a (`9080222f`) | passed (host) | untested | untested | untested | Pairs with L80 in /DEV/M80/. |
| `GAMES/INFOCOM/ZORK1.COM` | CP/M (`edca41f9`) | passed (host) | untested | untested | untested | Zork I-III, Planetfall, and Hitchhiker's Guide to the Galaxy (original CP/M .COM + .DAT). |

<!-- END GENERATED COMPATIBILITY TABLE -->

## Upgrade an existing card

1. Back up the whole card. Keep the firmware that goes with it in case you
   want to go back.
2. Extract the new package on your computer. Copy the contents of `sd_card/`
   to the card, **except `AUTOEXEC.Z8C`, `romwbw/hd0.img` and any disk images
   in `SIMH/` you want to keep (`I.DSK`–`L.DSK`)**. The package's
   `I.DSK`–`L.DSK` are empty, so copying them erases the files on yours.
3. [Upload the firmware] from the same package.
4. Put the card back in the board and run `cpmtest.com` as shown above. If it
   won't start, check its directory for an older `zsdos.bin`. The monitor
   tries that copy first. Cards from before `zsdos.bin` used `bdos.bin`.
5. If you use RomWBW, [upgrade its disk] as well. If you wrote your own
   monitor scripts, check them for [older commands].

## Upgrade a RomWBW disk

A new firmware release can need new CP/NET clients on your RomWBW disk. The
disk in the ZIP already has them. To keep your own CP/M files, put both disks
on the card, boot the new one and copy its clients to yours. You can do this
even if the old clients no longer start.

1. [Upgrade the rest of the card] and the firmware
   first. Leave your `/ROMWBW/HD0.IMG` in place.
2. On your computer, copy `romwbw/hd0.img` from the ZIP to the card as
   `/ROMWBW/HD1.IMG`. If you already have an `HD1.IMG`, use the next free
   number.
3. At the monitor, enter `romwbw`. In this example your disk is unit 1 and
   the new one is unit 2. Enter `2.3` to boot CP/M 3 from the new disk and
   check the drive letters it lists.

```text
Boot [H=Help]: 2.3
...
  A:=Z8CDSK1:3
  B:=MD0:0
  C:=Z8CDSK0:0
  D:=Z8CDSK0:1
  E:=Z8CDSK0:2
  F:=Z8CDSK0:3
  G:=Z8CDSK1:0
...
A>
```

Here your CP/M 2.2 slice (`Z8CDSK0:0`) is `C:` and your CP/M 3 slice
(`Z8CDSK0:3`) is `F:`. The new ones are `G:` and `A:`. If your list is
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
Z:\>reset
Z:\>unmount C:
Z:\>unmount B:
Z:\>ren /ROMWBW/HD1.IMG /NEWDISK.IMG
```

[Start CP/NET] on `1.0` and `1.3` to check both clients. If one prints
`Init Err`, it doesn't match the firmware. Repeat its copy commands. When both
work, you can delete `/NEWDISK.IMG`. To go back, restore the card from your
backup and upload the old firmware.

## Update older scripts

Run `sync` before removing an SD card while the board is powered; when you
insert another card, the monitor detects the change, drops stale mounts and
shares without writing, and remounts automatically.

If a script stops working after an upgrade, look for these commands.

| In the older script | Use instead |
| --- | --- |
| `do INIT.Z8C` | Works as written with `FEAT_SCRIPT_FLOW=1`, and `.Z8C`/`.SUB`/`.BAT` scripts also run directly without `do`. Rename scripts that use other extensions. |
| `haltkey` | `break key`. If your shortcut was a printable character, choose a control code. Leave the command out to use the default key. |
| `haltsig halt` | `break halt on`, then `break reset off` |
| `haltsig reset` or `haltsig off` | `break reset on`, then `break halt off` |
| `haltsig all`, `haltsig both` or `haltsig on` | `break halt on`, then `break reset on` |
| `haltsig none` | `break halt off`, then `break reset off` |
| `assign` | Remove the line. Ports are now [set when you build the firmware]. |

The `break` commands above leave INT and NMI unchanged.

The `romwbw` command no longer uses `DISKS.CFG`. Copy each image it lists to a
[numbered filename] in `/ROMWBW`. For entries marked `ro`, set the image file's
FAT read-only attribute.

[latest package]: ../../README.md#latest-development-build
[build your own firmware]: custom-firmware.md
[upload the firmware]: firmware-installation.md#upload-the-monitor
[native programming guide]: native-programming.md
[RomWBW]: romwbw.md
[AltairZ80 disk images]: altairz80-disk-images.md
[CP/M programs from the SD card]: cpm-on-fat.md
[upgrade its disk]: #upgrade-a-romwbw-disk
[older commands]: #update-older-scripts
[Upgrade the rest of the card]: #upgrade-an-existing-card
[Start CP/NET]: cpnet.md#start-cpnet-and-map-the-drive
[set when you build the firmware]:
  custom-firmware.md#port-bases-and-j4-io-wait-overrides
[numbered filename]: ../reference/monitor-commands.md#romwbw-disk-images
