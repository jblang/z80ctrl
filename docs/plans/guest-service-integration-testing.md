# Guest service integration testing on the host and board

A file opened by a guest crosses the Z80 loader, the I/O dispatcher, the
firmware service and FatFs. The host integration tests exercise those paths
on disposable media. The Rev 6 board run uses the same guest programs and
fixtures to check bank switching, UART timing, RTC, video RAM and SD writes
on real hardware. The existing host regression suite remains the fast check
for individual firmware components. [Host regression suite](../guides/developer.md#run-the-host-tests)

## Host implementation and verification

PlatformIO builds one host executable for the [integration runner](../../firmware/test/run_integration.py)
to use in monitor, guest and RomWBW cases. The two original test
groups below passed with GCC and with Clang 22 under ASan and UBSan. A clean
source tree built the guests with z80asm. The staged package also passed,
including the two negative controls. A looping PRG exhausted its cycle
budget and reported the expected repeated fetch at 0100h.
[Run the host integration tests](../guides/developer.md#run-the-host-integration-tests)

The monitor cases use the firmware command table and dispatch. Both
integration groups share the [sector adapter](../../firmware/test/fat_image.h)
with the CP/NET image test. The [board model](../../firmware/test/integration/board.c)
uses the pinned chips core, production run loop, memory transfers and port
dispatcher. The [UART model](../../firmware/test/integration/uart.c) calls
the production receive and transmit interrupt handlers.

[CI](../guides/developer.md#github-actions-and-pages) now tests the
extracted package on Linux and builds and boots RomWBW on Windows and macOS.
The next host goal is an [interactive console](#interactive-host-console).
The [Rev 6 boot investigation](romwbw-boot-hang.md) remains open.

On the current firmware, `haltsig halt` also labels a guest HALT as a reset
because the [signal diagnostic](../../firmware/lib/bus/z80.c) tests the
masked-out RESET bit. The example and suite checks use the stock combined
mask. The RomWBW cases use the recorded HALT-only setting.

## Interactive host console

Let a developer use the monitor, run guest programs and boot RomWBW by
hand in one terminal session without a board. Keep RAM, bank state and the
mounted FAT image across commands so a developer can investigate what
happens on a second launch in the same session.

Today the [host executable](../../firmware/test/integration/main.c) sends
commands straight to `cli_dispatch`. The board model matches output prompts
and injects timed replies. A [boot experiment](romwbw-boot-hang.md#silent-relaunch)
also passed scripted commands through UART0 and the firmware's cooked
terminal input. All eight trials reached the menu, including variations
with CR, LF, CRLF and a delayed LF. Live keyboard input is still missing.

### Proposed implementation

- Add a PlatformIO target such as `pio run -e host -t interactive`
  (`host-win` on Windows). Reuse the existing executable and
  [image fixtures](../../firmware/test/integration/fixtures.py). Check that
  the child process can use the terminal directly on each platform.
- Seed a disposable writable FAT image from the staged card or the
  extracted `sd_card` selected by `Z80CTRL_CARD`. Leave the source files
  untouched. Allow an explicit choice to keep and reopen a session image.
- Use the [firmware terminal](../../firmware/lib/util/term.c) for line
  editing and the [monitor](../../firmware/src/cli.c) for command dispatch.
  Handle EOF explicitly since `cli_loop` repeats on EOF.
  Flush prompts even when they have no trailing newline.
- While the Z80 runs, poll the keyboard without blocking emulation. Feed
  bytes through `host_uart_rx(0, byte)` and the production receive interrupt.
  Let the guest handle echo and Ctrl+C. Set `haltkey ^Y` as the boot tests
  do. Pressing the configured halt key should return to the monitor once,
  leaving the next command line clean. Choose a separate shortcut to exit
  the host process.
- Disable scripted replies, the 100 million cycle budget and the runner's
  90-second timeout only for interactive sessions. Restore terminal settings
  and flush and close the image on exit, EOF or error.

### Verify a session

1. At `z80ctrl:/>`, edit and run `ls`, launch a bundled guest and return
   to the prompt. Check that characters echo once and the guest keeps
   running while the keyboard is idle.
2. Run `romwbw` with the packaged card, select `1.0` for CP/M 2.2 and run
   `DIR`. Press Ctrl+Y, run `ls`, then launch `romwbw` again and select
   `1.3` for banked CP/M 3. Check that both boots accept manual input.
3. Verify that a file written in the session survives reopening a saved
   image. Check terminal recovery on normal exit and after an error.
4. Repeat on Linux, macOS and Windows. Confirm that `integration` and
   `integration-all` still run unattended with their original limits.
   Document the verified launch, exit and image options in the
   [host integration guide](../guides/host-integration.md).

If a relaunch fails, capture the input sequence and timing, RAM seed,
bank mapping and first instruction fetch for a [scripted replay](../guides/host-integration.md#replay-a-boot).
Reset timing and UART noise still need confirmation on the Rev 6 board.

## Original host test cases

| Proposed runner under `firmware/test/` | Production code exercised | What to check |
| --- | --- | --- |
| Monitor with a FAT image | Monitor handlers and bundled FatFs backed by a temporary image | Console output and resulting files, directories and image mounts |
| Z80 with the same FAT backend | Guest loaders, port dispatch, file services and disk controllers | Guest output, return to the monitor and bytes written to the image |

### Monitor commands on a FAT image

Rebuild the monitor runner from the cases below. Its original temporary
directory was deleted. The tracked CP/NET image test already mounts the
bundled FatFs and backs sector reads and writes with a host file. Reuse
that backend and the existing host compiler setup when bringing up the
production monitor handlers. [CP/NET image test](../../firmware/test/cpnet_fat_image_test.c)

Use mtools to create and seed a fresh FAT image for
each scenario (`mformat`, `mmd`, `mcopy`) and inspect it independently
afterwards (`mtype`). Call the handlers with monitor-style arguments. The
CLI mock already exercises command lookup and argument counts.

Start in `/TESTS`. List the root and nested directories, copy and move
files into the root, then delete a root file and verify its namesake in
`/TESTS` survives. Exercise absolute wildcards, a trailing slash on
`rmdir /EMPTY/`, and rejection of file, root and wildcard directory
operands. Mount an image by absolute path. Pass an existing file and a
missing path to `share` and check the distinct diagnostics.

### Assembled guests on an emulated Z80

Build the guest programs with `pio run -e host -t guest`. Load them through the
firmware's PRG and COM loaders, supply guest RAM, route port accesses through
`iorq_dispatch` and return control on HALT. Set an instruction or cycle
budget per invocation. On timeout, report the last program counter and the
captured output. [Guest build](../../guest/README.md#build-the-guest-software)

Prefer a permissively licensed emulator for the permanent runner. A first
candidate is the zlib-licensed `chips/z80.h`. Its cycle interface exposes
memory, I/O and HALT signals and gives the simulated timer a clock. Try
`greet.prg` through the production loader and one guest port operation
before choosing and pinning a revision. [Z80 header and license](https://github.com/floooh/chips/blob/master/chips/z80.h)

The prototype used Ian Collier's GPL-2.0-or-later xz80 core from ZXCC,
patched to return on HALT. It remains an option for local testing. Private
compilation, linking and execution carry no obligation to publish the
harness. Publishing copied or modified emulator source triggers the GPL's
source-distribution terms. Sharing a linked executable, including as a CI
download, also brings corresponding-source obligations for the combined
program. The AVR firmware builds independently of this host-only dependency.
[ZXCC license, sections 0–3](https://github.com/jblang/RomWBW/blob/63e655c268066c95edfd38fc4c713f67d316aa43/Tools/unix/zxcc/COPYING)

Reuse the FAT backend for native DMA, BDOS, CP/NET and disk images. Model
UART queues at the AVR boundary so the production channel and ACIA code
handles aliasing, status and receive flush. Give the RTC, NVRAM and I/O
expander deterministic state. Drive the timer from simulated time, ideally
CPU cycles. The prototype ticked every few I/O operations, which made
elapsed time depend on how often a guest polled.

Exercise `greet`, `args`, `cat`, `ticks`, `clock` and `cpmtest` through
their normal loaders. Generate the two-block read fixture and disposable
floppy for the suites. Check individual results, the summary or pass marker,
and the return to the monitor. Compare the floppy with its original after
the sector restoration test. Include an absent serial alias and a short
floppy to verify that the runner catches failures and preserves the image.

| Stock guest-services suite | Expected with all fixtures |
| --- | --- |
| `z8ctest block 4` | 15 passes |
| `bdostest.com` | 13 passes |
| `cpntest.prg` | Final line reads `CPNTEST PASS` |
| `dsktest 0` | 8 passes |
| `aciatest loopback` | 10 passes with TX connected to RX |

The packet requester on the earlier local `platformio` tip has a different
CP/NET suite. Match expectations to the firmware and packaged guest under
test. [Guest test guide](../guides/developer.md#guest-test-suites)

### Make the host runs repeatable

Provide one opt-in command to run either suite or both. Check dependencies
there and reuse the host suite's compiler and sanitizer selection. Run
from a clean checkout with generated files in a temporary directory. Print
the case, expected result and captured output on failure, with an option to
retain the image and log. Exercise both runners locally, run the existing
host suite and build the stock firmware before adding a CI job.

Two later experiments in this working copy may save some reconstruction
work. `guest/build/path-check.EvmK50/full.c` exercises the file-backed
disk and program search path. `guest/build/fixed-dma-emulator/smoke.c`
connects the guest loaders to emulated I/O. Both are ignored build files.
The permanent runners should build from a clean checkout.

The intermittent RomWBW startup failure is a first use case for banked
emulation and UART input replay. [Boot failure investigation](romwbw-boot-hang.md)

## Stage one stock build for the board

1. Record the firmware commit, RomWBW submodule commit, board revision and
   RAM mapper. Build with `pio run -e rev6`, package the guests with
   `pio run -e host -t sd-card` and build the matching ROM and combo disk with
   `pio run -e host -t romwbw`. Record flash and static SRAM. Compare the guest
   binaries from both assemblers and check the packaged ROM, disk and
   source revision against the submodule build.
2. Stage the package and checklist fixtures on the computer. Keep pristine
   copies of the combo disk, bootable SIMH disk, sector-test floppy and
   extent payload. Preserve the extent file's known modification time.
   Include the runtime, font, SIMH bootstrap, application tools and archive
   used by the tests. [Guest suite setup](../guides/developer.md#guest-test-suites) · [CP/M utilities and dates](../guides/cpm-on-fat.md#users-utilities-and-dates)
3. Power down the board before moving the card. On the computer confirm
   the mount point, volume ID and free space. Inspect existing filenames,
   including the root assets, test directories and numbered RomWBW images.
   An existing disk image can contain guest work even if its name and size
   match a packaged image.
4. On a populated card, back up the previous ROM and combo image together,
   then install the matching build as `/ROMWBW/ROMWBW.ROM` and
   `/ROMWBW/HD0.IMG`. Keep a pristine host copy of the image for comparison.
   Use fresh paths for test outputs. Verify copied files by
   SHA-256, check the extent timestamp and the FAT read-only attribute on
   the discovery image, sync the filesystem and unmount it before removal.

| Card path used for this layout | Purpose |
| --- | --- |
| `/ZSDOS.BIN`, `/FONT.BIN`, `/SIMHBOOT.BIN` | Stock assets at the paths used by the firmware |
| `/GSVTEST` | Current guest suites, block fixture, disposable SIMH and sector-test images |
| `/EXAMPLES`, `/TOOLS`, `/WORK`, `/SHARE` | Native examples, CP/M utilities, working files and exported FAT fixtures |
| `/_BDOSTST`, `/_CPNTST` | Empty writable exports for the bundled suites. The native suite creates its own `/_Z8CTST` |
| `/ROMWBW/ROMWBW.ROM`, `/ROMWBW/HD0.IMG` | Default ROM and writable combo disk used for testing and normal boots |
| `/ROMWBW/HD7.IMG` | Read-only test image for numbered-drive discovery when slot 7 is free |

## Flash and verify on the board

Insert the verified card, then power on. Release the serial port from any
open monitor, upload the same Rev 6 build and check the programmer's flash
verification. Open one monitor session at 115200 baud and capture the
transcript. Substitute the board's serial port for `PORT`.

```sh
pio run -e rev6 -t upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

Follow the hardware checklist with `/GSVTEST` as the test directory for
this layout. Run `bdostest.com` explicitly if a legacy PRG shares its
basename. Start with bare `romwbw`. Check the ROM banner and boot the
slice on the HBIOS unit listed as `Z8CDSK0:`. After the discovery tests,
move any test-only numbered disks to the backup directory while the card
is offline. [SD card installation](../guides/romwbw.md#prepare-the-sd-card)

Record each pass, failure or equipment-dependent skip. After the disk
writes finish, unmount the guest images, power down and return the card
to the computer. Compare the restored floppy and both CP/M copy results
with the saved originals. Keep the transcript, revision IDs and hashes
together. [Hardware validation guide](../guides/developer.md#validate-on-hardware)
