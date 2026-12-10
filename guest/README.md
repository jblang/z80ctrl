# z80ctrl guest software

Start with the [native programming guide](../docs/guides/native-programming.md)
to write a program that runs from the monitor. The examples use
[`z80ctrl.asm`](z80ctrl.asm) to call the board's services.

- [Guest assembly library reference](../docs/reference/guest-assembly.md)
- [Guest test suites](../docs/guides/developer.md#guest-test-suites)
- [Run CP/M programs directly from the SD card](../docs/guides/cpm-on-fat.md)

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

Both commands build the example and test `.prg` files, `cpmhello.com`,
and the standalone CP/M runtime, `bdos.bin`. The output goes to
`guest/build/z80asm/` or `guest/build/sjasmplus/`, respectively.

- [SjASMPlus installation](https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md)
