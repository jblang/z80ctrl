# Host integration tests

Run the monitor, guest programs and RomWBW without a z80ctrl board.
The test runner supplies the commands and keystrokes. Follow the session
in the console log from the monitor prompt to a file listing in CP/M.

Start with the [monitor alone](#try-the-monitor-first), [build and run the
guests](#run-the-monitor-and-guests-with-platformio) or [test an extracted
release](#test-a-package-before-copying-it-to-a-card).

## How the host runs a guest

The [monitor, port dispatcher and file services] are compiled from the
checkout running the test. The runner executes guest programs on an
emulated Z80, using binaries from the locally staged card or an extracted
package.

```mermaid
flowchart TD
    accTitle: How the integration runner executes a guest and stores its writes
    subgraph runner["Host test executable"]
        monitor["Monitor"] -->|Loads and runs| cpu["Guest on emulated Z80"]
        cpu -->|Port I/O via board.c| io["Firmware device handlers"]
        monitor -->|Loads files| fs["FatFs"]
        io -->|File requests| fs
    end
    fs <-->|Sector I/O| image["Disposable FAT image for one case"]
    card["Staged or packaged guest files"] -->|Copied with mtools| image
```

The [file-backed disk adapter] sends reads and writes to the case's
`.img` file. For a RomWBW boot, `/ROMWBW/HD0.IMG` is a file *inside*
that FAT volume. Each case starts fresh. A relaunch within one case
keeps the guest RAM and disk contents from the first boot.

The [host adapter](../../firmware/test/integration/board.c) uses Andre
Weissflog's [Z80 core](../../firmware/test/integration/chips/z80.h), vendored
with its zlib license from [chips revision 7ef8776](https://github.com/floooh/chips/blob/7ef8776f637a6424ac615da64de6b968b06de791/chips/z80.h).

The model services bus requests and UART transmit interrupts immediately.
Use the [hardware checks](hardware-validation.md) for electrical signals,
interrupt timing and real SD media.

## Run the monitor and guests with PlatformIO

Start at the repository root. On Linux or macOS install GCC or Clang.
On Windows use `host-win` in place of `host` for PlatformIO's MinGW toolchain.
PlatformIO [builds z80asm and GNU mtools](#build-the-host-tools)
from verified release archives. Staging the guests also needs the ZSDOS
license from RomWBW.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t integration
```

This runs the monitor, disassembler and guest tests.
To build and boot RomWBW as well, install the
[RomWBW prerequisites](romwbw-port.md#build-the-rom-and-disk-image) and run
`pio run -e host -t integration-all`. This replaces the locally staged
ROM and disk image.

To run these checks on files from a release ZIP, use the
[package test](#test-a-package-before-copying-it-to-a-card).

## Try the monitor first

The monitor test needs no assembler or SD card files. With PlatformIO
on Linux or macOS, run

```sh
Z80CTRL_SUITE=monitor Z80CTRL_KEEP=1 pio run -e host -t integration
```

In PowerShell, set the same options for the Windows target.

```powershell
$env:Z80CTRL_SUITE = 'monitor'
$env:Z80CTRL_KEEP = '1'
pio run -e host-win -t integration
Remove-Item Env:Z80CTRL_SUITE, Env:Z80CTRL_KEEP
```

When you see `Integration checks passed.`, look for the directory
name after `Retained`. Open `monitor.log` there and you can follow
the monitor as it changes to `/TESTS`, lists that directory and the
root, then copies, moves and deletes files. Some commands use bad
paths on purpose so you can see the error messages.

The runner also uses mtools to look inside `monitor.img` afterward.
For example, there are two files called `SAME.TXT`, one in the root
and one in `/TESTS`. When the monitor deletes `/SAME.TXT`, the copy
in `/TESTS` should still be there.

## Choose what to run

| Group | What it checks | Files needed |
| --- | --- | --- |
| `monitor` | File commands, image mounts and directory shares | The runner creates the files |
| `disasm` | Monitor listing of the [instruction fixture](#check-the-assembler-listing) | The runner assembles the fixture with z80asm |
| `guests` | Native examples, a standalone CP/M program and the [guest suites](guest-tests.md) | Fresh build or staged guest binaries |
| `both` (default) | Monitor, disassembler and guests | Same as `guests` |
| `romwbw` | Boot menu, CP/M 2.2 and banked CP/M 3, relaunches and CP/NET reads | Staged ROM and combo disk |
| `all` | All four groups | Guest binaries, ROM and combo disk |

With PlatformIO, set `Z80CTRL_SUITE` to a group name, `Z80CTRL_SEED` to
a replay seed and `Z80CTRL_KEEP=1` to retain the images, logs and traces.
The default group is `both` for `integration` and `all` for `integration-all`.
With `Z80CTRL_CARD` set, `both` and `all` skip the disassembler fixture
so package tests need no assembler.

For example, run just the guest programs on Linux or macOS with

```sh
Z80CTRL_SUITE=guests pio run -e host -t integration
```

`acia-files` reads from a relocated ACIA2 into ACIA3 after a conflicting
move fails. `acia-conflict` and `acia-guard` check port reservations and
file protection. `zsdos-serial` runs `cpmtest.com serial` with redirected
files to check IOBYTE routing and buffered input across console switches.
The short-floppy case checks that DSKTEST refuses the image and leaves
its bytes unchanged.

### Check the assembler listing

Run just the disassembler scenario without building the guest programs.

```sh
Z80CTRL_SUITE=disasm pio run -e host -t integration
```

The [integration test](../../firmware/test/integration/disasm.py)
assembles [z80ops.asm](../../firmware/test/fixtures/z80ops.asm) with
the pinned z80asm, copies the binary onto a disposable FAT image and
runs `loadbin` and `disasm`. It checks the address, bytes, ASCII and
instruction text on each line. Expect 694 matching instructions with
the current fixture. The two bytes at `NN` are data.

When extending the fixture, keep the symbols `N`, `NN`, `IND` and `DIS`.
The test reads their values from the assembler's symbol file. For
`$+DIS` it subtracts two to measure from the end of JR or DJNZ.
It also normalizes case, spacing and the spelling of RST 0 and 8.

## Test a package before copying it to a card

Set `Z80CTRL_CARD` to the directory containing `examples/`, `tests/`,
`zsdos.bin` and `romwbw/`. PlatformIO builds the harness and mtools.
The runner copies the supplied guest files to a disposable FAT image for
each case.

For a [locally staged card](../../guest/README.md#build-the-guest-software)
with [RomWBW built](romwbw-port.md#build-the-rom-and-disk-image), run

```sh
Z80CTRL_CARD=guest/build/sd-card Z80CTRL_KEEP=1 pio run -e host -t integration-all
```

For an [extracted Rev 6 package](../../guest/README.md#get-the-guest-binaries),
substitute the path to its `sd_card` directory. For example, in PowerShell

```powershell
$env:Z80CTRL_CARD = 'C:\z80ctrl package\sd_card'
pio run -e host-win -t integration-all
Remove-Item Env:Z80CTRL_CARD
```

## Replay a boot

The RomWBW group defaults to `guest/build/sd-card/romwbw/romwbw.rom` and
`hd0.img` in the same directory. Set `Z80CTRL_CARD` to use another card.
Use `integration` for a replay so the staged disk stays intact.

```sh
Z80CTRL_SUITE=romwbw Z80CTRL_SEED=42 Z80CTRL_KEEP=1 pio run -e host -t integration
```

The `bare` case checks that **Ctrl+]** returns to the monitor quietly by
default. The other cases enable `watch halt on` and verify that the
key still returns quietly. The harness checks the UART0 halt latch on
each return. Compare `bare.log` with `ls.log` to see the effect of listing
the directory before boot. In `cpm3.log`, look for the boot menu, the
selection `1.3`, the CP/M prompt and a second boot menu. The runner sends
**Ctrl+]** to leave CP/M and again to stop the second boot.

The `acia` boot checks all four RomWBW serial units. `sparse` moves ACIA1
and attaches ACIA3, leaving HBIOS units 0 and 1 on `10h` and `16h`.

In the `aux` case, the runner sends the halt byte from the original
capture (19h) on UART1 during the HBIOS banner. In `uart-aux.trace`
you can see the guest read port 13h and, later, the deliberate halt on
UART0 at the menu.

The `share22` and `share3` cases check the CP/NET clients on the combo
disk. Each case shares a temporary `/SHARE` directory as drive C on the
server, boots CP/M and starts `CPNETLDR` or `NDOS3`. In the log, look for
`NETWORK K:=C:[0]` followed by `TYPE K:HELLO.TXT`. The runner checks for
the complete line `Hello from the SD card.` read from the shared file.

In `cpm3.trace`, check both `at reset` lines for `banks=10 vector=c3 6c 05`
with the dev.24 RAM ROM. The Rev 6 adapter checks the mapping at reset
because the board can fetch the opcode at zero before the AVR gets
the bus back. The [nonzero base check](hardware-validation.md#bank-boundary-and-guest-launch)
runs as `reset-bank` in the guest group.

`RX=1d` is **Ctrl+]** in hexadecimal. A value of `watch=1`
indicates a pending halt request. Check that the next `first fetch` has
`watch=0`. The seed controls the delay after prompts and the alternate
starting bank in the `banks` case. Use the same seed, binaries and source
revision to repeat a run. The default seed is 0.

## Investigate a failure

- Rerun the failing group with `Z80CTRL_KEEP=1`. Otherwise the runner removes
  its temporary directory even on failure. Allow extra space for the
  RomWBW group, which makes twelve 64 MiB disk images.
- Read the case's `.log` for console output and `.trace` for diagnostics.
  The `.img` file contains the filesystem after the run. A successful
  monitor test can have an empty trace.
- At 100 million guest cycles the runner reports the PC, recent instruction fetches,
  bank selections and the last observed port, DMA mailbox and console byte.
  A separate 90-second limit applies to each host process. A host timeout may leave a partial log.

## Build the host tools

Which host tools you'll need depends on what you're running. To
assemble the guest programs you need z80asm. To run the integration
tests you need GNU mtools, which the tests use to put files on their
disposable FAT images and read them back afterward. If you're testing
a prebuilt card or just the monitor, you can skip the assembler.

PlatformIO builds each tool the first time it's needed. To build both
ahead of time, run this from the repository root, using `host-win` on
Windows.

```sh
pio run -e host -t z80asm -t mtools
```

The first build downloads the official
[z80asm 1.8](https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz)
and [GNU mtools 4.0.50](https://ftp.gnu.org/gnu/mtools/mtools-4.0.50.tar.gz)
source archives as needed. The [build script](../../firmware/scripts/host_tools.py)
checks each archive against its pinned SHA-256 digest before use. Linux
and macOS use the release's `configure` script to detect C library features.
Windows uses the [MinGW configuration](../../firmware/scripts/mingw/config.h)
and needs no Unix shell. SCons compiles both tools on all three hosts.

For offline use, keep the two `.tar.gz` files in `firmware/.pio/downloads/`
or copy them there with their original names. Install the PlatformIO
platforms and compilers before going offline. Cleaning a build leaves
the download cache intact. If a checksum fails, remove just the named
archive and retry with network access.

[monitor, port dispatcher and file services]: ../../firmware/test/integration/build.py
[file-backed disk adapter]: ../../firmware/test/fat_image.h
