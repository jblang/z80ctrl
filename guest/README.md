# z80ctrl guest software

The programs here run on the Z80. If you'd like to write one of your own, the
[native programming guide] starts with a short program that prints a greeting
and gives you the monitor prompt back. It uses the same [assembly library] as
the file, clock and I/O expander examples.

- [Guest assembly library reference]
- [Guest test suites]
- [Run CP/M programs directly from the SD card]

## Get the guest binaries

[Download the latest Rev 6 package] and extract it on your computer. Copy the
contents of `sd_card/` to the root of your FAT32 card, and use
`firmware/firmware.hex` from the same ZIP when updating the board. If you
already use RomWBW, [update your disk] to keep your CP/M files.

The firmware and guest programs must use the same version of the [control
interface]. If you build from source, rebuild the native programs, ZSDOS, the
RomWBW ROM and the CP/NET requesters together.

You'll find the sample programs in `/examples` and the tests in `/tests`. For
the [RomWBW companion board setup], the ROM (`romwbw.rom`) and the disk
(`hd0.img`) go together in `/romwbw`.

The [AltairZ80 boot guide] uses the disks in `/SIMH`. Start CP/M 2.2
with `CPM2.DSK` and `APP.DSK`, or boot CP/M 3 with `CPM3.DSK` and the
empty hard disk `HD.DSK`. The supplied CP/M 3 disk uses z80ctrl banking.
Keep your existing disk images when updating the card.

Leave `zsdos.bin`, `FONT.BIN` and `SIMHBOOT.BIN` in the root. The first lets
you run standalone CP/M programs. The second holds the 256 eight-byte glyphs
for the TMS9918A. The firmware reads them each time it sets up text or tile
mode. The third is the bootstrap for AltairZ80 images.

The standalone runtime adapts the ZSDOS 1.1 console and record routines from
RomWBW revision `be6c515459f5074bfda0ee293c3d31397cb5db44`. The SD-card package
includes the corresponding assembly source and GPL license under
`/ZSDOS/SOURCE`. [Upstream source and notices]

The runtime supplies the RTC date and time, shows FAT modification times in
ZXD, and supports preserving modification times with COPY and LBREXT.
[Standalone compatibility]

## Build the guest software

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

On Linux or macOS, install GCC or Clang and run

```sh
pio run -e host -t guest
```

Both builds assemble the 13 programs into `guest/build/platformio/`. Use
`-t z80asm` to build just the assembler. Its executable goes under
`firmware/.pio/build/host/z80asm/` or `firmware/.pio/build/host-win/z80asm/`.
The programs and [shared library] use the same source syntax with z80asm and
SjASMPlus.

### Stage an SD card

Staging also needs RomWBW for the ZSDOS license. Use `host-win` in place of
`host` on Windows.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t sd-card
```

Copy the contents of `guest/build/sd-card/` to the root of your card. Set
`Z80CTRL_SD_CARD_DIR` to stage elsewhere. The [RomWBW ROM and disk image] are
built separately.

### Check compatibility with SjASMPlus

To check the same sources with another assembler, install [SjASMPlus] on your
path. On Windows you can use the [Windows ZIP] and substitute `host-win` for
`host`.

```sh
pio run -e host -t guest-compare
```

The check compares the 13 z80asm binaries with fresh SjASMPlus output in a
temporary directory. It reports the first mismatch and leaves the staged SD
card untouched.

[native programming guide]: ../docs/guides/native-programming.md
[assembly library]: z80ctrl.asm
[Guest assembly library reference]: ../docs/reference/guest-assembly.md
[Guest test suites]: ../docs/developer/guest-tests.md
[Run CP/M programs directly from the SD card]: ../docs/guides/cpm-on-fat.md
[Download the latest Rev 6 package]:
  https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip
[update your disk]: ../docs/guides/romwbw.md#update-an-existing-disk
[control interface]: ../docs/reference/dma-and-byte-io.md
[RomWBW companion board setup]: ../docs/guides/romwbw.md
[Upstream source and notices]:
https://github.com/jblang/RomWBW/blob/be6c515459f5074bfda0ee293c3d31397cb5db44/Source/ZSDOS/zsdos.z80
[Standalone compatibility]:
  ../docs/guides/cpm-on-fat.md#file-dates
[PlatformIO Core]:
  https://docs.platformio.org/en/latest/core/installation/index.html
[z80asm 1.8 from Savannah]:
  https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz
[host tool cache]: ../docs/developer/host-integration.md#build-the-host-tools
[shared library]: z80ctrl.asm
[RomWBW ROM and disk image]:
  ../docs/developer/romwbw-port.md#build-the-rom-and-disk-image
[SjASMPlus]: https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md
[Windows ZIP]: https://github.com/z00m128/sjasmplus/releases/latest

[AltairZ80 boot guide]: ../docs/guides/altairz80-disk-images.md#boot-an-altairz80-image
