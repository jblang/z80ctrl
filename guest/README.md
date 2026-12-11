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

You'll need GNU Make and either z80asm or SjASMPlus. Use the setup for
your host.

- **Debian or Ubuntu.** Install Make and z80asm.

  ```sh
  sudo apt install make z80asm
  ```

  - [Debian z80asm package](https://packages.debian.org/sid/z80asm)
  - [Ubuntu z80asm package](https://packages.ubuntu.com/jammy/z80asm)

- **macOS.** Install [GNU Make](https://formulae.brew.sh/formula/make)
  and [z80asm](https://formulae.brew.sh/formula/z80asm) with Homebrew.

  ```sh
  brew install make z80asm
  ```

  Use `gmake` in place of `make` below.

- **Windows.** Install [Make](https://packages.msys2.org/packages/make)
  from an MSYS2 shell.

  ```sh
  pacman -S make
  ```

  Download the [SjASMPlus Windows ZIP](https://github.com/z00m128/sjasmplus/releases/latest)
  and put `sjasmplus.exe` on your `PATH`.

From the repository root, run the command for your assembler. For
z80asm, use this command.

```sh
make -C guest ASSEMBLER=z80asm
```

For SjASMPlus, use this command.

```sh
make -C guest ASSEMBLER=sjasmplus
```

Both commands build the native examples and tests, the CP/M tests
`bdostest.com` and `cpmtest.com`, and the standalone runtime `zsdos.bin` assembled from
[zsdos.asm](zsdos.asm). The output goes to
`guest/build/z80asm/` or `guest/build/sjasmplus/`, respectively.

To prepare the SD card layout locally, build the `sd-card` target with
your assembler. Copy the contents of `guest/build/sd-card/` to the card.

```sh
make -C guest ASSEMBLER=z80asm sd-card
```

- [Build the RomWBW files for the same SD card](../docs/guides/romwbw.md#build-the-rom-and-disk-image)
- [SjASMPlus installation](https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md)
