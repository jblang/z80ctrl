# Building the guest software

This page is for anyone changing the Z80 programs in `guest/` or preparing a
card from source. It covers assembling the programs, staging a card and
regenerating the CP/M 3 disk. To use the programs as supplied, [copy them from
the Rev 6 package]. To write your own, see [native programming].

The firmware and guest programs must use the same version of the [control
interface]. After changing it, rebuild the native programs, ZSDOS, the RomWBW
ROM and the CP/NET requesters together.

## Assemble the programs

Install [PlatformIO Core]. Run the commands below from the repository root. The
first build fetches [z80asm 1.8 from Savannah] and verifies its SHA-256
checksum. PlatformIO builds the assembler from source. See the [host tool
cache] for offline builds.

On Windows, run the following command in PowerShell. PlatformIO supplies MinGW.
You can build the programs without MSYS2, Make or a separate assembler
installation.

```powershell
pio run -e host-win -t guest
```

On Linux or macOS, install GCC or Clang and run this command.

```sh
pio run -e host -t guest
```

Both builds assemble the 13 programs into `guest/build/platformio/`. Use
`-t z80asm` to build just the assembler. Its executable goes under
`firmware/.pio/build/host/z80asm/` or `firmware/.pio/build/host-win/z80asm/`.
The programs and [shared library] use the same source syntax with z80asm and
SjASMPlus.

## Stage an SD card

Staging also needs RomWBW for the ZSDOS license and the Priority 1 catalog
files listed in `firmware/scripts/sd_catalog.json`. Use `host-win` in place
of `host` on Windows.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t sd-card
```

The staging script (`firmware/scripts/sd_catalog.py`) copies `AUTOEXEC.Z8C`,
`TOOLS/`, `DEV/`, `DOCS/`, and per-directory `README.TXT` files (staged in
lowercase on disk), generates `DOCS/LICENSES.TXT`, stages `DOCS/ZSDOS/` and
`SIMH/SIMHBOOT.TXT`, prunes stale deferred, retired, or legacy uppercase
files via `prune_inactive()`, and atomically creates empty 8 MiB `E5h`-filled
`SIMH/I.DSK`–`L.DSK` without overwriting existing disk images. To refresh the
generated compatibility table in the SD card guide after recording new test
results, run
`python3 -B firmware/scripts/sd_catalog.py --update-doc docs/guides/sd-card.md`.

Copy the contents of `guest/build/sd-card/` to the root of your card. If the
card already has files on it, [upgrade it] instead. Set
`Z80CTRL_SD_CARD_DIR` to stage elsewhere. The [RomWBW ROM and disk image] are
built separately.

## Check compatibility with SjASMPlus

To check the same sources with another assembler, install [SjASMPlus] on your
path. On Windows you can use the [Windows ZIP] and substitute `host-win` for
`host`.

```sh
pio run -e host -t guest-compare
```

The check compares the 13 z80asm binaries with fresh SjASMPlus output in a
temporary directory. It reports the first mismatch and leaves the staged SD
card untouched.

## Regenerate the packaged CP/M 3 disk

The SD card staging target copies the verified `guest/assets/CPM3.DSK`
asset into `SIMH/CPM3.DSK`. The image adapts Peter Schorn's AltairZ80
CP/M 3 disk to the z80ctrl two-window banking scheme. The modified
`BIOS3.MAC` selects physical pages through port 78h, keeping page 1
mapped at 8000h–FFFFh. The original C000h-common system is regenerated
for 8000h using the CP/M 3 disk's assembler, linker and GENCPM.

To update the packaged asset, use the supplied CP/M 2.2 disk and
download the [CP/M 3 archive]. Install GNU mtools or build it with
`pio run -e host -t mtools`. Run from the repository root.

```sh
pio run -e host
python3 -B firmware/scripts/cpm3_image.py guest/assets/CPM2.DSK cpm3.zip -o guest/assets/CPM3.DSK
pio run -e host -t sd-card
Z80CTRL_SUITE=guests pio run -e host -t integration
```

On Windows, use `host-win`. Use `--runner` to specify an integration
executable in another build directory. If mtools is outside your PATH,
set `Z80CTRL_MTOOLS` to the executable built by PlatformIO.

The [disk builder] runs CP/M 2.2 on the host to assemble and regenerate
the modified system. It verifies the `z80ctrl banking` BIOS banner,
57K TPA, banked load addresses and saved regeneration files before
replacing the asset. The downloaded source disks are preserved.

[PlatformIO Core]: https://docs.platformio.org/en/latest/core/installation/index.html
[z80asm 1.8 from Savannah]: https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz
[host tool cache]: host-integration.md#build-the-host-tools
[shared library]: ../../guest/lib/z80ctrl.asm
[RomWBW ROM and disk image]: romwbw-port.md#build-the-rom-and-disk-image
[SjASMPlus]: https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md
[Windows ZIP]: https://github.com/z00m128/sjasmplus/releases/latest
[CP/M 3 archive]: https://schorn.ch/cpm/zip/cpm3.zip
[disk builder]: ../../firmware/scripts/cpm3_image.py
[copy them from the Rev 6 package]: ../guides/sd-card.md
[native programming]: ../guides/native-programming.md
[control interface]: ../reference/control-interface.md
[upgrade it]: ../guides/sd-card.md#upgrade-an-existing-card
