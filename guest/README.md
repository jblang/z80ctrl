# z80ctrl guest software

Start with the [native programming guide](../docs/guides/native-programming.md)
to write a program that runs from the monitor. The examples use
[`z80ctrl.asm`](z80ctrl.asm) to call the board's services.

- [Guest assembly library reference](../docs/reference/guest-assembly.md)
- [Guest test suites](../docs/guides/developer.md#guest-test-suites)
- [Run CP/M programs directly from the SD card](../docs/guides/cpm-on-fat.md)

## Get the guest binaries

Extract the Rev 6 package on your computer. Copy everything inside
`sd_card/` to the root of your FAT32 SD card. The root contains `zsdos.bin`, the TMS9918A
font `FONT.BIN` and the SIMH bootstrap `SIMHBOOT.BIN`. The font has 256
eight-byte glyphs. The firmware rereads it each time it initializes text
or tile mode. Sample programs are in `/examples` and tests in `/tests`.
The `/romwbw` directory contains `romwbw.rom` and `hd0.img` for the
[RomWBW companion board setup](../docs/guides/romwbw.md). Use the
`firmware/firmware.hex` file from the same ZIP when updating the board.
[Download the latest Rev 6 package](https://jblang.github.io/z80ctrl/downloads/z80ctrl-rev6.zip)

The standalone runtime adapts the ZSDOS 1.1 console and record routines from RomWBW revision `be6c515459f5074bfda0ee293c3d31397cb5db44`. The SD-card package includes the corresponding assembly source and GPL license under `/ZSDOS/SOURCE`. [Upstream source and notices](https://github.com/jblang/RomWBW/blob/be6c515459f5074bfda0ee293c3d31397cb5db44/Source/ZSDOS/zsdos.z80)

The runtime supplies the RTC date and time, shows FAT modification times
in ZXD, and supports preserving modification times with COPY and LBREXT. [Standalone compatibility](../docs/guides/cpm-on-fat.md#users-utilities-and-dates)

## Build the guest software

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html).
Run the commands below from the repository root. The first build fetches
[z80asm 1.8 from Savannah](https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz)
and verifies its SHA-256 checksum. PlatformIO builds the assembler from
source. See the [host tool cache](../docs/guides/developer.md#build-the-host-tools)
for offline builds.

On Windows, run the following command in PowerShell. PlatformIO supplies
MinGW. You can build the programs without MSYS2, Make or a separate
assembler installation.

```powershell
pio run -e host-win -t guest
```

On Linux or macOS, install GCC or Clang and run

```sh
pio run -e host -t guest
```

Both builds assemble the 13 programs into `guest/build/platformio/`.
Use `-t z80asm` to build just the assembler. Its executable goes under
`firmware/.pio/build/host/z80asm/` or `firmware/.pio/build/host-win/z80asm/`.
The programs and [shared library](z80ctrl.asm) use the same source syntax
with z80asm and SjASMPlus.

### Stage an SD card

Staging also needs RomWBW for the ZSDOS license. Use `host-win` in place
of `host` on Windows.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t sd-card
```

Copy the contents of `guest/build/sd-card/` to the root of your card.
Set `Z80CTRL_SD_CARD_DIR` to stage elsewhere. The
[RomWBW ROM and disk image](../docs/guides/romwbw.md#build-the-rom-and-disk-image)
are built separately.

### Check compatibility with SjASMPlus

To check the same sources with another assembler, install
[SjASMPlus](https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md)
on your path. On Windows you can use the
[Windows ZIP](https://github.com/z00m128/sjasmplus/releases/latest)
and substitute `host-win` for `host`.

```sh
pio run -e host -t guest-compare
```

The check compares the 13 z80asm binaries with fresh SjASMPlus output
in a temporary directory. It reports the first mismatch and leaves the
staged SD card untouched.
