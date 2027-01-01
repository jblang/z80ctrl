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
   card. You should see `examples/`, `tests/`, `SIMH/`, `romwbw/` and
   `zsdos.bin` there.
3. Put the card in the board and switch it on. If you haven't installed the
   monitor yet, [upload the firmware] first.

Run the supplied CP/M test program to check the card.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest.com
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

## What's on the card

| Path | What it's for |
| --- | --- |
| `examples/` | Sample programs from the [native programming guide]. |
| `tests/` | Programs that check the board and firmware. |
| `romwbw/` | The [RomWBW] ROM (`romwbw.rom`) and its disk (`hd0.img`). They go together. |
| `SIMH/` | [AltairZ80 disk images], including CP/M 2.2, CP/M 3 and an empty hard disk (`HD.DSK`). |
| `zsdos.bin` | Lets you run [CP/M programs from the SD card]. |
| `SIMHBOOT.BIN` | The 256-byte bootstrap for AltairZ80 images. |
| `FONT.BIN` | The 2,048-byte font for TMS9918A text and tile modes. |
| `ZSDOS/SOURCE/` | The source and license for `zsdos.bin`. |

Leave `zsdos.bin`, `SIMHBOOT.BIN` and `FONT.BIN` in the root, where the
monitor looks for them.

## Upgrade an existing card

1. Back up the whole card. Keep the firmware that goes with it in case you
   want to go back.
2. Extract the new package on your computer. Copy the contents of `sd_card/`
   to the card, **except `romwbw/hd0.img` and any disk images in `SIMH/` you
   want to keep**. The package's `HD.DSK` is empty, so copying it erases the
   files on yours.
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
z80ctrl:/>reset
z80ctrl:/>unmount C:
z80ctrl:/>unmount B:
z80ctrl:/>ren /ROMWBW/HD1.IMG /NEWDISK.IMG
```

[Start CP/NET] on `1.0` and `1.3` to check both clients. If one prints
`Init Err`, it doesn't match the firmware. Repeat its copy commands. When both
work, you can delete `/NEWDISK.IMG`. To go back, restore the card from your
backup and upload the old firmware.

## Update older scripts

If a script stops working after an upgrade, look for these commands.

| In the older script | Use instead |
| --- | --- |
| `do INIT.Z8C` | `INIT.Z8C`. Rename scripts that used another extension to `.Z8C`. |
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
