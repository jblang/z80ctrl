# z80ctrl Guest Software

This directory contains Z80 assembly libraries, tests, and examples that target
firmware in this repository. You can run programs straight from the SD card
monitor or boot a CP/M disk image.

- [Write native z80ctrl programs](#write-native-z80ctrl-programs) and look up calls in the [z80ctrl.asm reference](REFERENCE.md).
- [Validate the firmware](#validate-the-firmware) with the [firmware test guide](TESTS.md).

## Write native z80ctrl programs

A native `.PRG` starts with a two-byte little-endian load address. The
monitor loads the bytes after the header at that address and starts
execution there. Your program sets up its own stack and uses
[`z80ctrl.asm`](z80ctrl.asm) to call the board's I/O and SD card services.

### Write a first program

Save this as `guest/greet.asm`. Assembling from `00FEh`
puts the two-byte header immediately before the code at `0100h`. The stack
starts in high RAM, and the program starts before the included library.

```asm
        org     0feh
        dw      0100h

        ld      sp, 0ffffh
        ld      hl, greeting
        call    z8c_con_puts
        halt

        include "z80ctrl.asm"

greeting: db    "Hello from my program!", 0dh, 0ah, 0
```

`z8c_con_puts` prints a zero-terminated string from `HL` to the default
UART0 console. The string ends with CR/LF for the terminal. `HALT` hands
control back to the monitor when halt detection is enabled (`haltsig halt`).

### Build native z80ctrl programs

Install GNU Make and one of the tested assemblers.

- **Debian or Ubuntu:** `sudo apt install make z80asm`. [Debian package](https://packages.debian.org/sid/z80asm) · [Ubuntu package](https://packages.ubuntu.com/jammy/z80asm)
- **macOS:** `brew install make z80asm`. Use `gmake` in the commands below. [GNU Make formula](https://formulae.brew.sh/formula/make) · [z80asm formula](https://formulae.brew.sh/formula/z80asm)
- **Windows:** In an MSYS2 shell, install Make with `pacman -S make`.
  Download the SjASMPlus Windows ZIP and put `sjasmplus.exe` on your
  `PATH`. [MSYS2 Make package](https://packages.msys2.org/packages/make) · [SjASMPlus releases](https://github.com/z00m128/sjasmplus/releases/latest)

From the repository root, run `make -C guest` to build the examples, tests,
and BDOS runtime. Output goes to `guest/build/z80asm/` or
`guest/build/sjasmplus/`, depending on the assembler. To build just the
tutorial program, give Make its output path.

```sh
make -C guest build/z80asm/greet.prg
```

Use `build/sjasmplus/greet.prg` on Windows. If your Linux distribution
packages SjASMPlus, select it with `make -C guest ASSEMBLER=sjasmplus` and
use the same output directory. You can select either assembler with
`ASSEMBLER=z80asm` or `ASSEMBLER=sjasmplus`. Set `ASM=/path/to/executable`
if the selected assembler is outside your `PATH`.
[SjASMPlus installation](https://github.com/z00m128/sjasmplus/blob/master/INSTALL.md)

The ten standard targets were built on Linux with **z80asm 1.8** (the
Savannah assembler) and **SjASMPlus 1.24.1**. Both produced the prebuilt files
byte-for-byte. The sources use ordinary Z80 mnemonics and directives such as
`ORG`, `EQU`, `DB`, `DW`, and quoted `INCLUDE` paths.

Copy `greet.prg` to the SD card and run it from its directory in the
monitor. Use 8.3 filenames on the card. If a built-in command or a `.COM`
file shares the name, enter the full filename `greet.prg`.

```text
z80ctrl:/>greet
Hello from my program!
breaking due to halt signal
```

### Try the examples

Copy the prebuilt `hello.prg`, `cat.prg`, and `ticks.prg` to the SD card, or use the
copies from `make -C guest`.
Run them from the directory containing the programs and a sample text file.

```text
z80ctrl:/>hello world
Hello from z80ctrl!
world
breaking due to halt signal
z80ctrl:/>cat README.TXT
(contents of README.TXT)
breaking due to halt signal
z80ctrl:/>ticks
Ticks: 00000032
breaking due to halt signal
```

- **Read a monitor argument.** `hello` calls `z8c_sys_args` with a buffer in
  `HL` and its capacity in `DE`. On success, `B` gives the argument count
  and `DE` points to the program name. If there is another argument,
  `z8c_arg_next` advances `DE` to it. [hello.asm](hello.asm)
- **Read an SD card file.** `cat` takes a path from the monitor, opens it
  with `FA_READ`, and prints each chunk using the byte count returned in
  `BC`. A successful read of zero bytes marks EOF. The example closes the
  handle on both the normal and error paths and handles Unix LF and DOS CR/LF
  text. [cat.asm](cat.asm)
- **Read the board timer.** `ticks` saves the low word of the tick counter,
  polls until 50 ticks have elapsed, then prints the current 32-bit counter
  in hexadecimal. The displayed value depends on when you run it. [ticks.asm](ticks.asm)

The library reference covers register inputs, return values, mailbox layouts,
and the default I/O ports. [z80ctrl.asm reference](REFERENCE.md)

## Validate the firmware

Use the five prebuilt `*test.prg` programs to check DMA, SD files, channels,
BDOS, CP/NET, floppy I/O, and serial emulation. The test guide gives
the monitor commands, prerequisites, and expected results for each suite.
It also covers `cpmhello.com`, which checks the direct `.COM` launch path
using the `bdos.bin` runtime. [Firmware test guide](TESTS.md)
