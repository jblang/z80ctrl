# z80ctrl developer guide

Use this guide to find the code behind a monitor command or Z80 request,
build the firmware and guest programs, and check a change on the host or
a Rev 6 board. Run shell commands from the repository root.

See the [style guide](style-guide.md) for conventions on writing
documentation, C, and Z80 assembly.

- [Source map](#source-map) and [handlers and matching tests](#handlers-and-matching-tests)
- [Build Rev 6](#build-rev-6) and [run the host tests](#run-the-host-tests)
- [Build the host tools](#build-the-host-tools)
- [Run the host integration tests](#run-the-host-integration-tests) and [verify a guest release](#verify-a-guest-release)
- [Build the guest programs](#build-the-guest-programs)
- [Edit the Z80 disassembler](disassembler.md)
- [Validate on hardware](#validate-on-hardware) and [run the guest test suites](#guest-test-suites)
- [Generate the firmware reference](#generate-the-firmware-reference) and [check documentation changes](#check-documentation-changes)
- [GitHub Actions and Pages](#github-actions-and-pages)

## Source map

The [Rev 6 schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf) shows the GPIO connections, /WAIT signal, and bus ownership wiring.

| Location | Responsibility |
| --- | --- |
| [firmware/src](../../firmware/src) | Startup, command dispatch, file and memory operations, and CP/M and RomWBW loaders. |
| [firmware/include](../../firmware/include) | Shared monitor declarations and limits. |
| [lib/bus](../../firmware/lib/bus) | Board signal definitions, clock and bus handoff, memory transfers, debugger, and port routing. |
| [lib/emulation](../../firmware/lib/emulation) | ACIA and z80ctrl ports, DMA, Altair floppy, block images, FAT handles, standalone BDOS, and CP/NET. |
| [lib/avr](../../firmware/lib/avr) | GPIO, UART, SPI, and timer backends for the ATmega1284P and AVR128DB64. |
| [lib/peripherals](../../firmware/lib/peripherals) and [lib/iox](../../firmware/lib/iox) | SD card, chip selects, RTC, video, sound, flash, and MCP23S17. |
| [lib/fatfs](../../firmware/lib/fatfs) | Bundled FatFs, its configuration, and the disk I/O adapter. |
| [lib/util](../../firmware/lib/util) | Terminal helpers, FatFs wrappers, Intel HEX, X/Ymodem, ZMODEM, disassembler, and string parsing. |

## Handlers and matching tests

| Change | Start in the source | Host mocks |
| --- | --- | --- |
| Startup and command dispatch | [Startup](../../firmware/src/z80ctrl.c), [CLI](../../firmware/src/cli.c), [command table](../../firmware/src/cli_commands.h) | [Dispatch and guest launch](../../firmware/test/cli_mock_test.c) |
| Bus handoff, port mapping, and guest exit | [Bus control](../../firmware/lib/bus/bus.c), [run loop](../../firmware/lib/bus/z80.c), [I/O dispatcher](../../firmware/lib/bus/io.h) | [Reset timing](../../firmware/test/bus_reset_mock_test.c), [I/O map and run loop](../../firmware/test/io_mock_test.c) |
| DMA mailbox handling and byte I/O | [DMA](../../firmware/lib/emulation/dma.h), [z80ctrl ports](../../firmware/lib/emulation/control.c), [ACIA](../../firmware/lib/emulation/acia.h) | [DMA](../../firmware/test/dma_mock_test.c), [z80ctrl ports](../../firmware/test/control_mock_test.c), [ACIA](../../firmware/test/acia_mock_test.c) |
| IOX GPIO and SPI | [GPIO](../../firmware/lib/emulation/control.c), [SPI DMA](../../firmware/lib/emulation/dma.c), [MCP23S17 driver](../../firmware/lib/iox/mcp23s17.c) | [Expander and SPI bus](../../firmware/test/iox_mock.c), [DMA requests](../../firmware/test/dma_mock_test.c) |
| Memory transfers and file loading | [Memory](../../firmware/lib/bus/memory.c), [streams](../../firmware/lib/bus/memstream.c), [monitor file commands](../../firmware/src/file.c) | [Memory and file transfers](../../firmware/test/memory_transfer_mock_test.c) |
| Mounted images and floppy sectors | [Disk-image table](../../firmware/lib/emulation/diskimg.h), [floppy controller](../../firmware/lib/emulation/floppy.c), [SIMH boot code](../../guest/assets/SIMHBOOT.BIN) | [Floppy and disk images](../../firmware/test/floppy_mock_test.c), [block DMA](../../firmware/test/dma_mock_test.c) |
| FAT handles, BDOS, and CP/NET | [FAT](../../firmware/lib/emulation/fat.h), [BDOS](../../firmware/lib/emulation/bdos.c), [CP/NET](../../firmware/lib/emulation/cpnet.c), [shared file mapping](../../firmware/lib/emulation/cpmfs.c), [FCB handling](../../firmware/lib/emulation/fcb.c) | [FAT](../../firmware/test/fat_mock_test.c), [BDOS](../../firmware/test/bdos_mock_test.c), [CP/M files](../../firmware/test/cpmfs_mock_test.c), [CP/NET](../../firmware/test/cpnet_mock_test.c) |
| Serial, SPI, timer, and GPIO drivers | [AVR interfaces and pin routing](../../firmware/lib/avr/README.md), [chip selects](../../firmware/lib/peripherals/chipsel.c) | [UART](../../firmware/test/avr_uart_mock_test.c), [SPI](../../firmware/test/avr_spi_mock_test.c), [timer](../../firmware/test/avr_timer_mock_test.c), [header checks](../../firmware/test/avr) |
| Transfer formats and parsing | [Intel HEX](../../firmware/lib/util/ihex.c), [X/Ymodem](../../firmware/lib/util/xmodem.c), [ZMODEM](../../firmware/lib/util/zmodem.c), [disassembler](../../firmware/lib/util/disasm.c), [strings](../../firmware/lib/util/strutil.c) | [HEX](../../firmware/test/ihex_mock_test.c), [X/Ymodem](../../firmware/test/xmodem_mock_test.c), [ZMODEM](../../firmware/test/zmodem_mock_test.c), [disassembly](../../firmware/test/disasm_mock_test.c), [strings](../../firmware/test/strutil_mock_test.c) |
| RTC and video | [RTC drivers](../../firmware/lib/peripherals), [TMS9918A](../../firmware/lib/peripherals/tms9918.c) | [DS1302](../../firmware/test/rtc_ds1302_mock_test.c), [DS1306](../../firmware/test/rtc_ds1306_mock_test.c), [multicolor names](../../firmware/test/tms_multicolor_mock_test.c) |
| ZSDOS and CP/NET clock calls | [Guest clock adapter](../../firmware/lib/emulation/cpmclock.c) | [Clock calls](../../firmware/test/cpmclock_mock_test.c) |

For the path from /WAIT through I/O dispatch to DMA execution, see the
**Z80 bus and memory** and **Emulated devices** groups in the
[generated firmware reference](#generate-the-firmware-reference).
When changing a guest service, check its [wire layout and status codes](../reference/dma-and-byte-io.md)
and the [assembly calling conventions](../reference/guest-assembly.md).

### Monitor and memory helpers

Each row in [cli_commands.h](../../firmware/src/cli_commands.h) supplies the
strings, handler and operand counts for one command. The dispatcher generates
three tables in the same order in AVR flash. Keep a feature guard around the
whole row. An empty help string hides an alias even in compact help builds.
Check argument limits and aliases in the dispatch mock with the feature
enabled and disabled.

- Use [parse_uint](../../firmware/lib/util/strutil.h) for a bounded number
  and its `_err` variant when the monitor should print the diagnostic.
  `filename_with_suffix` checks the destination size before writing.
- [ffw_write_exact](../../firmware/lib/util/ffwrap.h) reports a short write
  as `FR_DENIED` even when FatFs returns success. Use `ffw_write` to print
  the error as well. A partial write can leave bytes in the file.
- Hold the bus for the whole [memory transfer](../../firmware/lib/bus/memory.h).
  `mem_read16` and `mem_write16` use the current mapping and wrap through
  address zero. Check a service's buffer limits before calling them.
  The banked routines add `base_addr` and leave the last 64 KiB window
  selected. Use a `_P` writer for data in AVR program memory.

### Follow a CP/M file copy

Standalone ZSDOS and RomWBW's SNIOS use the same
[BDOS handler](../../firmware/lib/emulation/bdos.c). On RomWBW, NDOS routes
local drives to the system BDOS. A mapped drive goes through SNIOS, which
submits one [50h request](../reference/dma-and-byte-io.md#shared-bdos-service-0x50)
per 128-byte record. A local disk copy can issue block DMA without issuing
any mapped record requests.

Both clients share [two FAT file slots and one directory cursor](../../firmware/lib/emulation/cpmfs.c).
The slots keep the source and destination open while a copy alternates
reads and writes. The record handler stages one record on the AVR stack
and normally writes back only changed FCB fields. Metadata calls avoid
that record buffer.

The [warm copy test](../../firmware/test/cpmfs_mock_test.c) copies 130
records across a 16 KiB boundary, alternating reads and writes. After opening both files,
the loop should add no opens, directory reads, metadata lookups or syncs.
The test closes and reopens the copy and checks the data. For board
timings, use the same card, clock and payload and include the final close.

## Build Rev 6

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
and build the firmware.

```sh
pio run -e rev6
```

You can build from the [repository root](../../platformio.ini) or the
[`firmware/` directory](../../firmware/platformio.ini). Both projects load
the same [AVR settings](../../firmware/avr.ini) and
[host settings](../../firmware/host.ini). The Rev 6 environment selects
the ATmega1284P at 20 MHz, `BANK_PORT=0x78`, and the optional peripherals.
The build writes `firmware/.pio/build/rev6/firmware.hex` and prints the flash
and static RAM footprint.

### Select firmware features

The stock `rev6` image enables all guest services and uses ZMODEM for
serial file transfers. X/YMODEM and developer diagnostics default off.
To customize the build,
uncomment the desired flags under `[common]` in
[`firmware/avr.ini`](../../firmware/avr.ini). This section
also sets the firmware upload and serial monitor defaults. Board revision
and I/O expander wiring stay under `[env:rev6]`. Build or upload with the
usual `rev6` command.

| Override | Effect on the build |
| --- | --- |
| `FEAT_BDOS_FAT=0` | Removes standalone COM launch and AVR BDOS, including CP/NET and its CP/M 3 extensions. |
| `FEAT_CPNET_FAT=0` | Removes FAT directory exports, including their CP/M 3 extensions. Standalone BDOS keeps drive A and the utility path. |
| `FEAT_CPNET_FAT_CPM3=0` | Removes exact-length operations, truncation, and full-directory searches on exports. Record-sized transfers, ordinary searches, and network time still work. |
| `FEAT_SIMH_FLOPPY=0` | Removes the Altair/SIMH disk controller and `boot`. The four ACIA pairs remain available. |
| `FEAT_ROMWBW=0` | Removes the RomWBW launcher, numbered image discovery, and 512-byte block DMA. |
| `FEAT_BDOS_FAT_WILDCARD_MUTATIONS=0` | Restricts rename and attribute updates to exact filenames. Wildcard listing and deletion still work. |
| `FEAT_BDOS_FAT_SUBMIT_SCAN=0` | Skips the submit-file scan after standalone drive reset. A successful reset returns zero. |
| `FEAT_BDOS_FAT_CLOCK_SET=0` | Disables ZSDOS clock setting. Clock reads and the monitor date command still work. |
| `FEAT_BDOS_FAT_FILE_STAMP_WRITE=0` | Disables modification-time writes through ZSDOS function 103. Directory timestamps remain readable. |
| `FEAT_BDOS_FAT_PATH=0` | Removes the monitor utility path and support-file fallback. Local COM and FAT drive lookups still work. |
| `FEAT_BDOS_FAT_INITIAL_USER=0` | Removes `cpmuser`. Standalone programs start as user zero and can change users through BDOS. |
| `FEAT_DISASM=0` | Removes `disasm`. Opcode watches print the fetched address and byte. Breakpoints and stepping still work. |
| `FEAT_XYMODEM=1` | Adds `rx` for XMODEM or YMODEM reception and `sx` for XMODEM transmission. |
| `FEAT_ZMODEM=0` | Removes `sz`, `rz`, and automatic ZMODEM reception. |
| `FEAT_INTEL_HEX=0` | Removes Intel HEX input at the prompt, `loadhex` and `savehex`. Binary load and save remain available. |
| `FEAT_HELP_DESCRIPTIONS=0` | Shows command names and arguments in `help`. Hidden aliases stay hidden. |
| `FEAT_TMS9918=0` | Removes AVR video detection, initialization, port observers and TMS monitor commands. |
| `DEBUG_BDOS=1` | Adds the `bdosdbg` monitor command. Requires `FEAT_BDOS_FAT`. |

In the [flag definitions](../../firmware/lib/emulation/emulation_config.h),
`FEAT_CPNET_FAT` defaults to `FEAT_BDOS_FAT` and
`FEAT_CPNET_FAT_CPM3` defaults to `FEAT_CPNET_FAT`. Explicitly enabling
either child with its parent disabled causes a build error. The six
`FEAT_BDOS_FAT_*` options also default to the BDOS setting.

Altair and RomWBW can be selected independently. Disabling both removes
the image slots and the `mount` and `unmount` commands. Native FAT file
access and the primary serial console are available in every combination.

For a one-off build in a POSIX shell, pass the flags on the command line.
This example keeps RomWBW disk images and native FAT while dropping Altair,
standalone BDOS, and CP/NET.

```sh
PLATFORMIO_BUILD_FLAGS="-DFEAT_SIMH_FLOPPY=0 -DFEAT_BDOS_FAT=0" pio run -e rev6
```

To upload that selection, add `-t upload --upload-port PORT` to the same
command. A plain `pio run -e rev6` builds with the settings saved in the
configuration file.

In a build with `DEBUG_BDOS=1`, tracing starts off. At the monitor,
`bdosdbg on` starts tracing standalone and exported-drive file requests,
and `bdosdbg off` stops it.

When changing a flag, compare stock, the single override and combinations
that share the affected code. Use the same toolchain and board settings.
Record linked flash and static SRAM in bytes and check which handlers,
strings and buffers disappeared. Account for stack use separately. Exercise
discovery and a real request with the same packaged guests in both builds.
Check that a disabled operation fails before changing any files.

## Run the host tests

PlatformIO builds the C tests with the native compiler on Linux or macOS.
On Windows use `host-win` to get PlatformIO's MinGW toolchain. The host
tests and Rev 6 build work without RomWBW or the host tool downloads.

```sh
pio run -e host -t check
```

Use `-t sanitize` for a separate ASan and UBSan build on supported hosts.
This target fails if the compiler lacks sanitizer support. Both targets
rerun the tests on every invocation. AVR header checks require Clang with
AVR support and the AVR headers installed by the Rev 6 build. If Clang
doesn't recognize a device such as AVR128DB64, the peripheral checks
skip just that device and print a warning. Linux CI sets
`Z80CTRL_REQUIRE_AVR_HEADERS=1` to require both devices. You can set the
same variable locally.

Build Rev 6 first so PlatformIO installs the AVR headers. To use a
toolchain installed elsewhere, set `AVR_INCLUDE_DIR` to the directory
containing `avr/io.h`. To run only the GPIO and peripheral syntax checks
and require both devices, run `pio run -e host -t avr-headers`. When
you combine `check` and `sanitize`, they share one set of header checks.

## Build the host tools

PlatformIO builds the tools on demand. The `guest` target needs z80asm.
Integration tests need GNU mtools to create and inspect the disposable FAT
images. Tests of a prebuilt card or the monitor alone skip z80asm.
To prepare both tools in advance, run this command from the repository
root. Use `host-win` on Windows.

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

## Run the host integration tests

Initialize RomWBW for its ZSDOS license when staging a fresh card. Use
`host-win` on Windows. On Linux and macOS install a C compiler. PlatformIO
builds the C harness and host tools, stages the guests and runs the Python
scenarios on disposable images.

```sh
git submodule update --init guest/RomWBW
pio run -e host -t integration
```

Use `-t integration-all` to [build RomWBW](romwbw.md#build-the-rom-and-disk-image)
and include the boot and CP/NET tests. Set `Z80CTRL_CARD` to test a
prebuilt card without rebuilding or replacing any of its files.
Set `Z80CTRL_SUITE`, `Z80CTRL_SEED` or `Z80CTRL_KEEP=1` for the
[group, seed and retained files](host-integration.md#choose-what-to-run).

The default run checks monitor commands, the
[disassembler fixture](disassembler.md#check-the-assembler-listing), six guest examples
and all five [guest suites](#guest-test-suites). It also transfers data
between ACIA files through a monitor-assigned port and checks that DSKTEST
leaves a short floppy intact. Select `monitor`, `disasm` or `guests` to
run one group alone.

To exercise the packaged ROM and combo disk, first
[build RomWBW](romwbw.md#build-the-rom-and-disk-image). Run these checks
against the staged files under `guest/build/sd-card/romwbw/`.

```sh
Z80CTRL_SUITE=romwbw Z80CTRL_SEED=42 Z80CTRL_KEEP=1 pio run -e host -t integration
```

The runner compares a bare boot with boots after `ls`, a pending **Ctrl+]**
and a different starting bank selection. The `aux` case restores the
original capture's halt byte (19h) and injects it on UART1 during the
HBIOS banner. Check `uart-aux.trace` for the guest read on
port 13h and the later deliberate UART0 halt at the menu.
The runner also boots CP/M 2.2 and banked
CP/M 3, sends **Ctrl+]** at each `A>` prompt and relaunches RomWBW in the same
RAM. Separate cases read a shared file through each system's CP/NET client.
The seed selects the delay after each prompt and the alternate bank
register value. Repeat the same seed and package to replay the inputs.

To check all groups against an existing [staged SD card](../../guest/README.md#get-the-guest-binaries),
pass its root directory. The runner copies the inputs to disposable images.

```sh
Z80CTRL_CARD=guest/build/sd-card pio run -e host -t integration-all
```

With `Z80CTRL_KEEP=1`, the runner prints the directory containing each image,
console log and trace. A guest that exceeds 100 million Z80 cycles reports
its PC, recent fetches and bank selections, and the last observed port,
DMA mailbox and console byte. The model services bus requests and UART
transmit interrupts immediately. Check interrupt timing and physical bus
signals [on the board](#validate-on-hardware).

The [host adapter](../../firmware/test/integration/board.c) uses Andre
Weissflog's [Z80 core](../../firmware/test/integration/chips/z80.h), vendored
with its zlib license from [chips revision 7ef8776](https://github.com/floooh/chips/blob/7ef8776f637a6424ac615da64de6b968b06de791/chips/z80.h).

### Verify a guest release

Start with a fresh recursive checkout of the release revision. Check that
the RomWBW pin can be fetched and matches the revision in the extracted
card's `romwbw/source.txt`. Compare the following files with the build
outputs before booting a writable copy.

| In the ZIP under `sd_card/` | Compare with |
| --- | --- |
| `zsdos.bin` | `guest/build/platformio/zsdos.bin` |
| `ZSDOS/SOURCE/ZSDOS.ASM` and `LICENSE.TXT` | `guest/zsdos.asm` and `guest/RomWBW/Source/ZSDOS/license.txt` |
| `romwbw/romwbw.rom` and `hd0.img` | `RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img` in `guest/RomWBW/Binary/` |

For a [requester change](romwbw.md#build-the-rom-and-disk-image), rebuild
incrementally after changing SNIOS. Compare user 0's `SNIOS.SPR` on slice 0
and `NDOS3.COM` on slice 3 with the rebuilt clients and the matching
[user 4 libraries](cpnet.md#build-or-locate-the-client-archives). Test the
[extracted package](host-integration.md#test-a-package-before-copying-it-to-a-card)
with `integration-all`. The two share cases read a file through the clients
installed on the disk.

## Build the guest programs

Build the guests with the [pinned assembler](#build-the-host-tools).
Use `host-win` on Windows. This target works without RomWBW.

```sh
pio run -e host -t guest
```

To check the assembly dialect, install SjASMPlus on your path and run
`pio run -e host -t guest-compare`. This builds the same sources with the
pinned z80asm and your copy of SjASMPlus, then compares all 13 binaries
byte for byte. See the [guest guide](../../guest/README.md#build-the-guest-software)
for the output directories and SD card layout.

## Validate on hardware

Follow the [firmware installation guide](firmware-installation.md#build-and-upload-on-rev-6)
to upload the build before running board checks. Use a disposable FAT32 card
or a backup copy of your card. Keep a pristine copy of every disk image
used in a write test. Use `unmount` before removing an image used by the
firmware. Open the monitor at 115200 baud and check that `dir` lists the
card. Choose the checks below for the code you changed. For DMA and guest
services, also run the [guest test suites](#guest-test-suites).

### Disk writes across a reboot

1. At the monitor, run `boot CPMTEST.DSK` with a
   writable copy of a known-good SIMH CP/M image.
2. In CP/M, run `PIP CHECK.TXT=SOURCE.TXT`, using an existing text file
   as the source. Wait for the CP/M prompt, then press **Ctrl+]**.
3. At the monitor, run `unmount 0` and boot the same image again. In
   CP/M, `TYPE CHECK.TXT` should show the original contents.
4. With a second writable image mounted as drive B, repeat the copy
   with `PIP B:CHECK.TXT=A:SOURCE.TXT`. Unmount and remount unit 1
   before verifying the copy on B.

### Bank boundary and guest launch

With banked RAM fitted, use a scratch area spanning addresses `0FFFD` to
`10003`. Run these commands at the monitor.

```text
z80ctrl:/>base 0
z80ctrl:/>poke fffd 55
z80ctrl:/>poke 10003 66
z80ctrl:/>fill fffe 10002 aa
z80ctrl:/>dump fffd 10003
...
z80ctrl:/>
```

Expect `55 AA AA AA AA AA 66`. The five fill bytes cross the bank
boundary and the bytes on either side retain their original values.

On the 512 KiB companion board, check the first opcode after reset.
Use scratch RAM at `20000h` and `30000h` with the default HALT break
enabled and signal watches off.

```text
z80ctrl:/>base 20000
z80ctrl:/>poke 0 3e 4b d3 01 76
z80ctrl:/>poke 10000 76
z80ctrl:/>run 0
Kz80ctrl:/>base 0
z80ctrl:/>
```

The first program prints `K` and halts. The second `poke` leaves a
different bank selected with a HALT at address zero. If the monitor
restores the base bank too late, the first fetch gets that HALT and
the prompt returns without the `K`.

For a standalone BDOS change, use the matching `zsdos.bin` and follow the
[direct CP/M launch check](#direct-cpm-launch). Also launch a known
`.COM` that takes a filename and confirm it can use that argument to
read and write a disposable file.

### Serial file transfers

After each transfer, check that the monitor prompt reappears without
pressing Enter. In particular, watch for a missing prompt when Minicom
returns to the terminal after `sz` or `rx`.

For ZMODEM, [set up Minicom](monitor.md#send-from-minicom-with-zmodem)
with `sz -vv -b -w 1024` at 115200 baud. With an empty monitor prompt,
send a batch containing an empty file, a 1,024-byte file and a 65,539-byte
binary file with all 256 byte values. Verify the exact lengths and contents
on the disposable card. Change the source files and send them again to
check that the originals stay intact.

Use an empty Minicom download directory and [send the three files
back](monitor.md#send-to-minicom-with-zmodem) with one `sz` command.
Check that Minicom starts receiving automatically and compare the
downloads byte for byte with the originals. The sender reuses one
1 KiB stack buffer for metadata and file data. It waits for an
acknowledgment after each block and honors smaller receiver windows.

The receiver advertises a 1 KiB window and full duplex so `sz` honors
`-w`. It uses two 1 KiB buffers on the stack. Before acknowledging a
full window, it directs UART 0 input into the spare buffer. During the
write the interrupt handler decodes escapes and checks CRCs. Foreground
code takes back the decoder when FatFs returns. Only verified data
goes to the file. If a write fails after an acknowledgment, the receiver
cancels the batch and tries to remove the incomplete file.

For the following checks, [enable `FEAT_XYMODEM=1`](#select-firmware-features)
and use a terminal with XMODEM and YMODEM support. At the monitor, run
`rx RX128.BIN` and send a 33,792-byte file in XMODEM 128-byte mode.
Repeat with `rx RX1K.BIN` and a 263,168-byte file in XMODEM-1K mode.
These sizes force packet numbers through 255, 0, and 1. Send each file
back with `sx RX128.BIN` or `sx RX1K.BIN` and use XMODEM receive
on the host. Save the returned files under new names and compare them
byte for byte with the originals. Both sizes are multiples of 1,024,
so padding cannot account for a difference.

For a YMODEM batch, run `rx` without a filename and send `YMDATA.BIN`
(1,024 bytes) and `EMPTY.BIN` (zero bytes). Check both names with `dir`.
Send each back with `sx` and XMODEM receive. Compare the data file
with the original and confirm that the returned empty file is zero bytes.

### RTC, video, and bus timing

- With a DS1302 fitted, set the clock with `date yy mm dd wd hh mm ss`.
  Read it twice with `date` a few seconds apart. Check the fields and
  that the seconds advance. A retention check also requires a battery.
- With a TMS9918A fitted, temporarily change the startup call in
  [z80ctrl.c](../../firmware/src/z80ctrl.c) to `tms_init(TMS_MULTICOLOR)`
  and upload that build. Run `tmsdump 3800 3aff`. Expect six groups of
  four identical 32-byte rows. The first group repeats `00`–`1f` and
  the last repeats `a0`–`bf`. Restore the normal startup call and firmware.
- On a Rev 6 with a 20 MHz AVR, set `clkdiv 10` and check for a 2 MHz
  Z80 clock during execution. With a scope or logic analyzer, watch the signals shown on the
  [Rev 6 schematic](../../hardware/classic/z80ctrl_schematic_REV6.pdf). Probe
  `/BUSREQ`, `/BUSACK`, and the memory strobes during a monitor memory
  operation. The Z80 should release the bus before the AVR asserts a
  memory strobe.

## Guest test suites

### Set up the board

Load the firmware you want to validate on your z80ctrl board. The suites
expect the port `07h` DMA interface and [default port assignments](../reference/guest-assembly.md#console-and-byte-io).
Run `break halt on` and `break reset off` to stop on HALT alone.
Leave the default attachments in place. Use UART0 as the console,
UART1 for ACIA1, and leave ACIA2 and ACIA3 detached.

Copy the [SD-card files](../../guest/README.md#get-the-guest-binaries) from
the Rev 6 package to the card. This puts `z8ctest.prg`, `bdostest.com`,
`cpntest.prg`, `aciatest.prg`, `dsktest.prg`, and `cpmtest.com` in `/TESTS`. If you
[build locally](#build-the-guest-programs), copy those files from the
assembler's output directory to `/TESTS` and `zsdos.bin` to the card root.
On the disposable card, prepare two empty directories and assign their
server drives at the monitor. The transcript assumes server drives A: and
B: are available.

```text
z80ctrl:/>mkdir /_BDOSTST
z80ctrl:/>mkdir /_CPNTST
z80ctrl:/>share B /_BDOSTST
z80ctrl:/>share A /_CPNTST
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>z8ctest
...
z80ctrl:/TESTS>bdostest
...
z80ctrl:/TESTS>cpntest
...
z80ctrl:/TESTS>aciatest
...
z80ctrl:/TESTS>dsktest
...
z80ctrl:/TESTS>
```

### What the suites check

#### z8ctest — DMA and board services

The [z8ctest suite](../../guest/z8ctest.asm) covers the DMA probe, mailbox relocation and restoration, system information, clock divider changes,
monitor argument retrieval and buffer limits, and the 50 Hz timer through
both DMA and byte I/O. File tests
exercise read, write, seek, metadata, rename, and directory listing. The suite
also checks RTC reads, NVRAM capacity and a byte round trip across DMA
and z80ctrl ports, and 512-byte disk image metadata. The IOX check
rejects GPIO chip 0, checks reserved selectors and verifies that an SPI
DMA request to an even chip fails without changing the buffer or GPIOSEL.

The host harness also runs `z8ctest spi-mock`. Use this argument only in
the simulator. It checks the three-byte ADC reply at the slow clock and
a 256-byte read at the fast clock, both on SPI1 at address 1.
Use the [hardware procedure](../hardware/io-expander.md#check-one-spi-transaction)
for an actual ADC.

The mailbox check skips on firmware without `SET_MB`. The RTC check skips without RTC firmware support.

To run the block-read check, create this 1,024-byte image on your computer
and copy it to the test directory on the SD card.

```sh
python3 -c 'with open("BLKTEST.IMG", "xb") as f: f.write(bytes(512) + bytes(range(256)) + bytes(reversed(range(256))))'
```

Choose a free unit (4 in this example). The test compares all 512 bytes of
block 1, then checks that reading block 2 returns a range error. It only reads
the image. Running `z8ctest` without `block <unit>` skips this check.

```text
z80ctrl:/TESTS>mount 4 BLKTEST.IMG
z80ctrl:/TESTS>z8ctest block 4
...
Summary: 11 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 4
z80ctrl:/TESTS>
```

#### bdostest — FAT-backed BDOS calls

The [bdostest suite](../../guest/bdostest.asm) uses CALL 5 to verify drive
and allocation information, sequential and random 128-byte records,
zero-filled gaps, wildcard searches, shared file access across user
numbers, rename, attributes, deletion, and write protection. It also
checks that function 102 preserves the DMA buffer, function 103 accepts a
leap-day modification stamp, and an invalid date leaves that stamp intact
in the next directory search.
Export the empty `/_BDOSTST` directory read/write as server drive B:. The suite
selects return-to-caller error handling so it can exercise write protection
and continue with the other checks.

#### cpntest — exported-drive DMA

Export the empty `/_CPNTST` directory read/write as server drive A. The
guest verifies the service revision and the export with a marker, then creates
a file, writes a record, reopens it, verifies all 128 bytes and EOF, and
removes it. The last line reports `CPNTEST PASS` or `CPNTEST FAIL`.
[Guest test](../../guest/cpntest.asm)

BDOSTEST and CPNTEST check their mapped directory before writing test files
and leave both exports mounted. Use `netunmount B` and `netunmount A` at the
monitor when finished. After an interrupted run, inspect any leftover files
before reusing a fixture. Z8CTEST creates and cleans up its own `/_Z8CTST`.

#### aciatest — ACIA and UART

The [aciatest suite](../../guest/aciatest.asm) checks the default routes,
the ACIA0 and ACIA1 status ports, reset followed by polling, explicit initialization,
and UART1 baud changes and restoration. Look for `[ACIA0 TX OK]`.
If the pair check fails, the suite stops before loopback or baud changes.
The default run gives two passes and one skip. A custom UART1 baud
rate without a RomWBW code causes the baud-change check to skip too.

To run all three checks, disconnect other UART1 equipment, connect UART1
TX to UART1 RX, and run `aciatest loopback`. The loopback check sends a
byte, tests the receive IRQ flag, pauses and resumes RX with RTS, then
verifies the byte.

#### dsktest — Altair 88-DISK

With `FEAT_SIMH_FLOPPY=0`, `dsktest` reports that the controller is unavailable and exits
before accessing its ports.

The eight checks in [dsktest](../../guest/dsktest.asm) cover unmounted and mounted status, drive selection, head
movement, sector wraparound, and sector writes and restoration. One write
test verifies that moving the head flushes a pending sector. Running
`dsktest` without an argument skips the three write checks. If no `.dsk`
is mounted, only the unmounted-unit check runs. That check skips if all
eight units are mounted.

For write checks, use a disposable, writable `.dsk` image. From your test
directory, copy an existing Altair/SIMH image with
`cp /DISKS/SIMH/CPM2.DSK DSKTST.DSK`, if available. You can also make a blank
77-track image on your computer and copy it to the test directory.

```sh
python3 -c 'with open("DSKTST.DSK", "xb") as f: f.write(bytes(77 * 32 * 137))'
```

Check the image size before mounting it. The blank image above is 337,568
bytes. A writable image must already contain all 5,206 bytes through track 1,
sector 5. You can check a file on your computer with
`python3 -c 'import os; print(os.path.getsize("DSKTST.DSK"))'`.
The monitor's `mount` can create an empty file if the name is mistyped.

Choose a free numeric drive from 0–7. Give `mount` the drive and filename,
then give `dsktest` the same drive number. `mount` accepts a filename relative
to the current directory or an absolute path from the SD card root. Use
`share` to export an SD directory to CP/NET.

```text
z80ctrl:/TESTS>mount 0 DSKTST.DSK
z80ctrl:/TESTS>dsktest 0
...
Summary: 8 passed, 0 failed, 0 skipped
z80ctrl:/TESTS>unmount 0
z80ctrl:/TESTS>
```

The suite verifies the size and write permissions of the mounted image
before writing. If it cannot verify them, it prints `No writes performed`
and returns to the monitor. This check requires firmware with the
`z8c_floppy_info` service. The suite saves each affected sector and reads
it back after restoration.
Use a disposable image because an interrupted write can leave test data
behind.

### Direct CP/M launch

Use `cpmtest.com` from `/TESTS` and `zsdos.bin` from the card root. To
set the files up from a local build, follow the [standalone COM guide](cpm-on-fat.md#run-a-standalone-com-program).
The monitor checks the program's directory for `zsdos.bin` before the root.

```text
z80ctrl:/>cd /TESTS
z80ctrl:/TESTS>cpmtest
CP/M BDOS is ready.

z80ctrl:/TESTS>
```

The [test program](../../guest/cpmtest.asm) loads at `0100h`, checks the
drive login vector, and prints through the [BDOS runtime](../../guest/zsdos.asm)
at CP/M's `CALL 0005h` entry point.

### Interpret the results

A full `z8ctest block <unit>` run reports `Summary: 11 passed, 0 failed, 0 skipped`.
With the same setup, plain `z8ctest` reports 10 passes and one skip. Check
a skip against the prerequisites above. For `FAIL: <name> (XX)`, look up the
test's `nm_*` label and routine in its source. `XX` is a hexadecimal status
or a test-specific tag. For example, `fat_file_io (08)` during setup signals
an existing scratch directory. If a floppy write check reports `E5`, the
suite could not verify restoration. Keep the image for inspection.

## Edit the Z80 disassembler

Use the [disassembler guide](disassembler.md) to trace an instruction,
edit the opcode map and check the monitor listing and debugger.
The [Rev 6 measurements](../reference/disassembler-size.md) cover flash,
stack use and the alternatives tested during optimization.

## Generate the firmware reference

From the repository root, run `doxygen firmware/Doxyfile` with Doxygen
1.18.0 and open `firmware/.doxygen/html/index.html`. The reference uses the
stock Rev 6 preprocessor configuration and writes the symbol index to
`firmware/.doxygen/xml/index.xml`. Start with **Monitor** to follow a
command from startup to its handler, or **Z80 bus and memory** to follow
a /WAIT request into **Emulated devices**. File pages link to the source.

### Audit conditional code

From the repository root, run the [Doxygen audit](../audit_doxygen.py)
with Doxygen 1.18.0 and GCC on your PATH. Use `host-win` in place of
`host` on Windows for all documentation targets.

```sh
pio run -e host -t audit-doxygen
```

Each run prints a new directory under `firmware/.doxygen/audit-*/`. The subdirectories
contain HTML, XML, a preprocessor trace in `preprocessor.log`, and any Doxygen
warnings in `warnings.log`. Open the stock home page to follow repository
guide links, which are relative to the default HTML output directory.

| Audit directory | Configuration and checks |
| --- | --- |
| `rev6` | Stock ATmega1284P build with DS1302. Checks the Rev 5/6 WAIT expression, classic SPI, generated UART, timer and ACIA handlers, SD write and ioctl, and ZMODEM commands. Checks the five groups, source links, and search index. |
| `rev4` | Classic Rev 3/4 WAIT expression and I/O expander paths for SD card detection and power. |
| `avr128db64` | AVR library and chip select files only. Checks SPI0, GPIO latch access, chip selects, and the UART and timer interrupt vectors. |
| `ds1306` | Rev 6 with DS1306 in place of DS1302. Checks the RTC implementation linked from the declarations, the `date` command, and RTC DMA. |
| `optional` | Rev 6 with `BANK_BASE`, `BENCHMARK`, `SST_FLASH`, `DEBUG_BDOS` and `FEAT_XYMODEM`. Checks the four-bank implementation, optional commands, 1 KiB XMODEM transmit and flash write. |
| `minimal` | Rev 6 with banking, RTC, video, sound, MSX keyboard and both Altair emulation and AVR BDOS (including CP/NET) disabled. Checks the absence of gated command entries and implementation bodies. |
| `host` | Host versions of the atomic and program-memory headers, with `__AVR__` undefined. |

The five full-firmware profiles compare the ordered debugger, port device
and Intel HEX result enum values against the source and check their
descriptions in HTML. GCC preprocesses the port map with the same profile's
defines. Every profile checks its input-file inventory and reports warnings.

## Check documentation changes

Run `pio run -e host -t check-links` from the repository root. This check
also runs before `pages`. For a standalone check with only Python and Git,
run `python3 docs/check_links.py`. Both commands check relative links,
images and heading fragments in Markdown files and extensionless READMEs.
Check external links separately.
Verify changed examples with the equipment and inputs they specify.

## GitHub Actions and Pages

The [Firmware and docs workflow](../../.github/workflows/ci.yml) runs on
pushes and pull requests to `platformio`. It compares the checkout with
the last successful push to that branch, so a failed or superseded run
cannot hide changes. The first run and changes to the main workflow or
its [selection logic](../../.github/ci/changes.py) run the full suite.

The workflow runs independent jobs in parallel. Linux builds the Rev 6
firmware, stages the guest files and builds RomWBW separately. The package
job combines those outputs, extracts the ZIP and runs integration tests
against the packaged clients. Windows and macOS each build and boot RomWBW
using their own tools. The macOS RomWBW job uses a path without spaces
because the upstream Makefiles expand some paths without quotes. The other
cross-platform checks use a checkout with spaces in its path.

| Changed input | Work selected |
| --- | --- |
| Markdown guide | Check links and build the site, including the firmware reference. |
| Doxygen configuration | Audit the firmware profiles and build the site. |
| Firmware source or [AVR build flags](../../firmware/avr.ini) | Build Rev 6, run host and integration checks, audit and build the docs, and test the ZIP with existing guest and RomWBW artifacts. |
| Unit test such as `dma_mock_test.c` or [test variants](../../firmware/test/host_cases.py) | Run host checks on all three platforms and Linux sanitizers. |
| Guest assembly | Compare all 13 binaries with SjASMPlus, stage the guests, run native checks and test the updated ZIP. |
| Integration harness or its [sources and flags](../../firmware/test/integration/build.py) | Run the affected native tests and retest the existing ZIP. |

Keep AVR flags in `firmware/avr.ini`. Changes to either `platformio.ini`
or the [host configuration](../../firmware/host.ini) affect all host
targets, including guest assembly and RomWBW builds.

The [planner](../../.github/ci/plan.py) reuses artifacts from successful
`platformio` pushes only when their inputs still match. It rebuilds missing
or expired dependencies as needed. When adding build inputs, update the
selection rules and run `python3 -B -m unittest discover -s .github/ci`.

Set **Settings → Pages → Build and deployment → Source** to **GitHub Actions**
in the repository. Under **Settings → Environments → github-pages**, allow
`platformio` under **Deployment branches and tags**. When the site or
[Rev 6 package](../../README.md#latest-development-build) changes, Pages
assembly starts as soon as the documentation and tested ZIP are available.
A guide edit keeps the tested ZIP, and a guest assembly edit keeps the
existing site.

Publication waits for assembly and the selected Linux checks, including
host tests, guest binary comparison and the Doxygen audit. Windows and
macOS checks run independently. A failure on either platform still fails
the workflow but does not block publication. Pull requests never deploy.

The site uses MkDocs NG with the Sumi theme. To preview it, put Doxygen
1.18.0 on your PATH and install the [documentation dependencies](../requirements.txt)
in the Python environment that runs PlatformIO. Use Python 3.11.5 or newer.
Replace `python` below with the Python executable listed by `pio system info`.

```sh
python -m pip install -r docs/requirements.txt
pio run -e host -t pages
python -m http.server 8000 --bind 127.0.0.1 --directory firmware/.pio/build/host/pages
```

On Windows, use `host-win` in both the build command and the server path.
Open [the local preview](http://127.0.0.1:8000/) to use search. Press Ctrl+C
to stop the server. A successful rebuild replaces the preview. Only the
deployment workflow adds the Rev 6 ZIP and publishes the site.

The [Pages build](../build_pages.py) stages tracked Markdown, extensionless
READMEs, assets and a fresh Doxygen reference. It runs MkDocs NG in strict
mode and points source links to the Git revision being built. Edit
[`docs/mkdocs.yml`](../mkdocs.yml) to add a page to the menus. Search
also indexes Markdown pages outside the menus.
