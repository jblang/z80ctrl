# z80ctrl guest software

This directory contains the Z80 assembly library, examples, test programs,
and standalone CP/M runtime.

- [Native z80ctrl programming](../docs/guides/native-programming.md)
- [Guest assembly library reference](../docs/reference/guest-assembly.md)
- [Guest test suites](../docs/guides/developer.md#guest-test-suites)
- [Run CP/M programs directly from the SD card](../docs/guides/cpm-on-fat.md)

## Build the guest software

Install GNU Make and either z80asm or SjASMPlus.

- On Debian or Ubuntu, run `sudo apt install make z80asm`.
  - [Debian z80asm package](https://packages.debian.org/sid/z80asm)
  - [Ubuntu z80asm package](https://packages.ubuntu.com/jammy/z80asm)
- On macOS, run `brew install make z80asm` and use `gmake` for the build commands below.
  - [Homebrew GNU Make formula](https://formulae.brew.sh/formula/make)
  - [Homebrew z80asm formula](https://formulae.brew.sh/formula/z80asm)
- On Windows, run `pacman -S make` in an MSYS2 shell. Download the SjASMPlus Windows ZIP and put `sjasmplus.exe` on your `PATH`.
  - [MSYS2 Make package](https://packages.msys2.org/packages/make)
  - [SjASMPlus releases](https://github.com/z00m128/sjasmplus/releases/latest)

From the repository root, choose the command for your assembler.

```sh
make -C guest ASSEMBLER=z80asm
make -C guest ASSEMBLER=sjasmplus
```

Both commands build the example and test `.prg` files, `cpmhello.com`,
and the standalone CP/M runtime, `bdos.bin`. The output goes to
`guest/build/z80asm/` or `guest/build/sjasmplus/`, respectively.

- [SjASMPlus installation](https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md)
