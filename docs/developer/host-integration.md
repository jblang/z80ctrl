# Run and test z80ctrl on your computer

The host targets compile the monitor and device handlers from your checkout.
The interactive monitor and the [integration tests] use the same executable,
with an emulated Z80, 512 KiB of banked RAM and a FAT disk image.

If you're starting with a fresh checkout, [install the development tools]
first. Run PlatformIO from the repository root. Use `host` with Clang or GCC
on macOS and Linux, or `host-win` with PlatformIO's MinGW on Windows.
PlatformIO builds the [host tools] on demand.

## Start the monitor

```sh
git submodule update --init guest/RomWBW
pio run -e host -t interactive
```

The `interactive` target assembles the guests and stages them in
`guest/build/sd-card/`. Staging requires the RomWBW submodule for the
ZSDOS license. To boot RomWBW, [build the ROM and disk image] separately
or supply the `sd_card` directory from the [Rev 6 package].

The [launcher] runs the monitor in the current terminal. The monitor
executes `/AUTOEXEC.Z8C` at startup if present. Live sessions have no
cycle or time limit.

At the `z80ctrl:/>` prompt, change to the directory containing the sample
programs and run the greeting example. Enter `quit` to leave the monitor.

```text
z80ctrl:/>cd /examples
z80ctrl:/EXAMPLES>greet
Hello from my program!
z80ctrl:/EXAMPLES>quit
```

- At the prompt, **Ctrl+C** cancels the current line. During a listing
  such as `dump`, the host leaves the key queued until the next prompt.
- While the Z80 runs, **Ctrl+C** goes to the guest. **Ctrl+]** or the
  configured halt key returns to the monitor.
- At the monitor prompt, `quit` closes the image and exits. The launcher
  restores the terminal settings.

See the [monitor command reference] for program loading, debugging and
file operations.

### Select the card and image

The launcher copies the source directory into a writable 128 MiB FAT image.
Writes leave the source directory untouched. By default the launcher
discards the image on exit.

| Variable | Effect |
| --- | --- |
| `Z80CTRL_CARD` | Use an existing directory as the card root and skip guest assembly and staging. |
| `Z80CTRL_IMAGE` | Create or reopen a persistent image at this path outside the source directory. |

```sh
Z80CTRL_CARD=sd_card Z80CTRL_IMAGE=session.img pio run -e host -t interactive
```

An existing image takes precedence over `Z80CTRL_CARD`. Reopening it
preserves disk contents and starts the Z80 with fresh RAM. Only one
monitor can open an image at a time. Use `quit` to release it or choose
a different image for each session.

After rebuilding guests or switching cards, omit `Z80CTRL_IMAGE` or
choose a new filename to pick up the changed files.

## Run the integration tests

The default suite stages the same guests as `interactive`. On a fresh
checkout, [initialize the RomWBW submodule] first.

```sh
pio run -e host -t integration
```

The [test runner] supplies commands and keystrokes and checks console
output and disk contents. It uses disposable images independently of
`Z80CTRL_IMAGE`.

To include RomWBW, install the [RomWBW build prerequisites] and run
`pio run -e host -t integration-all`. This replaces the staged ROM and
disk. To use existing binaries, supply a card or [replay a boot].

### Test a package before copying it to a card

Point `Z80CTRL_CARD` at the extracted `sd_card` directory or a
[locally staged card] containing `examples/`, `tests/`, `zsdos.bin`
and the `SIMH/` and `romwbw/` directories. The suite runs the supplied
guest binaries, the AltairZ80 CP/M 2.2 and CP/M 3 disks and the CP/NET
clients against the monitor built from the checkout.

```sh
Z80CTRL_CARD=sd_card pio run -e host -t integration-all
```

On Windows, use PowerShell.

```powershell
$env:Z80CTRL_CARD = 'sd_card'
pio run -e host-win -t integration-all
Remove-Item Env:Z80CTRL_CARD
```

### Choose what to run

Set `Z80CTRL_SUITE` to select a group and `Z80CTRL_KEEP=1` to retain its
[images, logs and traces]. The default group is `both` for `integration`
and `all` for `integration-all`.

```sh
Z80CTRL_SUITE=monitor Z80CTRL_KEEP=1 pio run -e host -t integration
```

| Group | What it runs | Files needed |
| --- | --- | --- |
| `monitor` | [Monitor and file commands], image mounts, directory shares, debugger and console input | The runner creates the files |
| `disasm` | [Comparison with the assembler listing] | The runner assembles the instruction fixture |
| `guests` | [Guest programs], the [guest suites] and the [packaged AltairZ80 disks] | Guest binaries and the `SIMH/` directory |
| `benchmark` | [Time FGETFREE requests], SYSINFO dispatch, port I/O and memory transfers | Z8CTEST with `bench` and `benchio` |
| `romwbw` | [Boots and relaunches], CP/M 2.2, banked CP/M 3 and CP/NET reads | RomWBW ROM and combo disk |
| `both` | `monitor`, `disasm` and `guests` | Same as `guests` |
| `all` | `both` and `romwbw` | Guest binaries, ROM and combo disk |

With `Z80CTRL_CARD` set, `both` and `all` skip `disasm` so you can test
the supplied binaries without building z80asm.

On macOS and Linux the [terminal tests] also drive the interactive
launcher through a pseudoterminal. The `monitor` group checks editing,
guest control keys, saved images and terminal recovery. The `both` group
adds GREET's debugger stops and ACIA trace. The `all` group boots both
CP/M versions in that session. Set `Z80CTRL_BOOT_IDLE` to the number of
seconds to wait at the first boot menu. The default is 0.2 seconds.

<a id="time-sys_info-requests"></a>

### Time FGETFREE requests

```sh
Z80CTRL_SUITE=benchmark pio run -e host -t integration
```

The runner checks that `bench micro` cleans up its scratch file when
the disk image is missing and preserves an existing file with the
same name. It then flips one bit in CTRL count read 2,048 and sets an error status in
`FGETFREE` reply 2,048. Both guests must stop at the bad reply
and `bench report` must reject the incomplete batch. The runner then
times three fresh batches of 4,096 requests. Each batch must also
pass the [port and memory checks](hardware-validation.md#time-bus-operations)
and 4,096 SYSINFO command/count round trips. Each guest must stop on HALT.
The runner checks every operation count and prints the mean and range
in nanoseconds per operation, including the timer overhead. The `timer`
row gives the shortest of 64 empty measurements.

The separate loop timing in microseconds per request starts at the
first CTRL write for `FGETFREE` and ends
when the AVR releases /BUSRQ for the last reply. This includes emulation
and guest checks between requests. Loading the program and printing the
result happen outside the interval. Compare runs on the same host.
Run [the same guest on hardware] to check the board separately.

Use this build to [rehearse bus, file and debugger timings](hardware-validation.md#time-debugger-operations-and-sequential-records)
with the two CP/M slices. The rehearsal needs the staged card and
the system disk used by the board tests.

### Check monitor and file operations

The [monitor tests] check command output and use mtools to verify the
resulting FAT image independently of FatFs. The [console tests] cover
startup scripts, Intel HEX round trips, debugger stops, guest input and
EOF. The `monitor` group needs no assembler or staged card.

### Check the assembler listing

The [disassembler test] assembles [z80ops.asm], copies the binary onto
a FAT image and runs `loadbin` and `disasm`. It checks the address, bytes,
ASCII and instruction text on each line. Expect 694 matching instructions.
The two bytes at `NN` are data.

When extending the fixture, keep the symbols `N`, `NN`, `IND` and `DIS`.
The test reads their values from the assembler's symbol file. For
`$+DIS` it subtracts two to measure from the end of JR or DJNZ.
It also normalizes case, spacing and the spelling of RST 0 and 8.

### Check the guest programs

The [guest tests] check instruction boundaries, memory and port watches,
DMA handoffs, timer interrupts, external RESET and NMI, and waking a
halted Z80. The following cases isolate device and filesystem failures.

| Case | What to look for |
| --- | --- |
| `reset-bank` | The program starts from the [selected bank] after reset. |
| `z80ctrl-ports` | Exercises fixed `z80ctrl` and ACIA ports, including detached ACIA pass-through. |
| `acia-redirect` | `aciatest loopback` rejects a redirected ACIA1 output and leaves the file empty. |
| `acia-files` | Data read from ACIA2 goes to ACIA3. |
| `acia-conflict` and `acia-guard` | Open serial files stay protected against conflicts and deletion. |
| `zsdos-serial` | `cpmtest.com serial` checks IOBYTE routing and buffered input across console switches. |
| `dsktest-block` | `dsktest` refuses a 512-byte block image and leaves it unchanged. |
| `dsktest-short-floppy` and `dsktest-empty-floppy` | `mount` rejects short and empty disk images and leaves their bytes unchanged. |

## Regenerate the packaged CP/M 3 disk

The SD-card staging target copies the verified `guest/assets/CPM3.DSK`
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

## Check the packaged AltairZ80 disks

The five images from Peter Schorn’s [CP/M 2.2 archive] are stored
unchanged in `guest/assets/` with uppercase names. The staging target
copies them to `SIMH/` alongside `CPM3.DSK`. The Apple II and ImageDisk
examples require disk formats that z80ctrl cannot mount. Staging also
creates `SIMH/HD.DSK` as an empty 8 MiB hard disk. It preserves an
existing hard disk, so use a fresh staging directory for a release.

The [packaged AltairZ80 disks] integration case boots disposable copies
of both system disks. Under CP/M 2.2 it lists `I.DSK` as drive J: and
runs `FAC.COM` from `APP.DSK`. Under CP/M 3 it checks that drive I: is
empty, then copies a file to `HD.DSK` and back through the SIMH reader
and writer and compares the bytes.

## Replay a boot

Use the `romwbw` group with `integration` to boot the ROM and disk
already in `guest/build/sd-card/romwbw/`. Set `Z80CTRL_CARD` to use
another card. Allow space for twelve 64 MiB images.

```sh
Z80CTRL_SUITE=romwbw Z80CTRL_SEED=42 Z80CTRL_KEEP=1 pio run -e host -t integration
```

The seed controls the delay after prompts and the initial bank selection
in the `banks` case. The default seed is 0. Use the same seed, guest
binaries and source revision to repeat a run.

The [boot tests] record the console transcript and bus diagnostics
separately. In `cpm3.log`, the two boot menus bracket a CP/M 3 session.
Both boots use the same RAM and disk.

In `cpm3.trace`, each `at reset` line should match the bank selection
(`banks=10`) and three-byte vector on the following `first fetch` line.
`RX=1d` is the default halt key. A pending halt request (`watch=1`) can
still be visible at the first fetch before the run loop clears it.

| Cases | What to compare |
| --- | --- |
| `bare` and `ls` | Both return quietly on the halt key. The second lists the directory before booting and enables `watch halt on`. |
| `pending` and `banks` | Boot with a halt request already queued or with a different initial bank selection. |
| `incompatible` | The monitor refuses to start RomWBW with a 128-byte hard disk in B: and preserves the manual mount. |
| `acia` and `sparse` | With all four ACIAs attached or just ACIA0 and ACIA3, HBIOS starts one SSER console on ACIA0. |
| `uart-aux` | In `uart-aux.trace` the runner queues 19h on UART1. Boot continues until the halt key arrives on UART0. |
| `clock` | On CP/M 2.2, `TIMER` checks ticks and seconds before and after `TIMER /Z`. `CPUSPD H` leaves the speed at 10 MHz. |
| `cpm22` and `cpm3` | The runner boots slice `1.0` or `1.3` and relaunches RomWBW. |
| `share22` and `share3` | The CP/NET client on each disk reads the same file from the server. |

For each CP/NET case the runner creates `/SHARE/HELLO.TXT` on the
disposable image and exports `/SHARE` as drive C. The guest runs
`CPNETLDR` or `NDOS3`, maps `K:` with `NETWORK K:=C:[0]` and reads
`K:HELLO.TXT`.

## Investigate a failure

Rerun the failing group with `Z80CTRL_KEEP=1`. Otherwise the runner
removes its temporary directory even on failure. In the directory
printed after `Retained`, open the failing case's `.log` first. A timeout
can leave a partial log.

| How the test runs | Limits | Where to look |
| --- | --- | --- |
| Scripted monitor commands and guest runs | 90 seconds per process, 100 million guest cycles per reset | Each case has a `.trace` and a FAT image (`.img`). A monitor trace can be empty. |
| [Console tests] with redirected input | 90 seconds per process, no cycle limit | Each case has a `.trace`. Cases from `console` through `guest-eof` rename the same image as they run. |
| [Terminal tests] using a pseudoterminal | 30 seconds per expected response, 10 seconds for the launcher to exit | The `.log` includes diagnostics. The main session and reopen test share `session.img`. |

When a scripted guest reaches the cycle limit, the trace shows the PC,
recent instruction fetches and bank selections. It also reports the last
port access, received control command and console byte if the guest used those services.

## How the host runs a guest

The [host build] compiles the monitor, port dispatcher and file services
into one executable. The [disk adapter] sends FatFs sector reads and
writes to the host's FAT image.

Use mtools to inspect files the monitor, native guests and standalone
CP/M programs write directly to that volume. When RomWBW boots a slice
of `/ROMWBW/HD0.IMG`, the files on the CP/M boot drive are inside that
disk image. A [CP/NET drive] maps to an exported FAT directory.

```mermaid
flowchart TD
    accTitle: How the host runs a guest and stores its writes
    subgraph runner["Host executable"]
        monitor["Monitor"] -->|Loads and runs| cpu["Guest on emulated Z80"]
        cpu -->|Port I/O via board.c| io["Firmware device handlers"]
        monitor -->|Loads files| fs["FatFs"]
        io -->|File and disk image access| fs
    end
    fs <-->|Sector I/O| image["FAT disk image"]
    card["Staged or supplied files"] -->|Copied with mtools| image
```

The [host adapter] clocks Renaldas Zioma's [RZ80 model] one edge at a
time. The [emulator build] uses the five C files and header under the
[MIT license]. The PWM clock used by `run` and the software clock used by
`debug` and `step` drive the same Z80 pins.

The [firmware bus driver] pulses /RESET and waits for /BUSACK before
taking control of RAM. During port I/O the adapter asserts /WAIT until
the firmware requests the bus. It checks that the Z80 holds the address
and strobes through the wait.

### Simulated peripherals

While the Z80 runs, the host polls the keyboard on opcode fetches so
the halt key leaves port reads and writes intact.

| Device | Host behavior |
| --- | --- |
| [UARTs] | Transmit interrupts run immediately. UART0 uses the terminal in a live session. UART1 loops each transmitted byte back to its receiver. |
| Timer and RTC | The system timer advances with PWM cycles. Each session starts with the same RTC value, even when you reopen a saved image. The RTC changes only when set. |

See [Hardware Validation] for clock progression, interrupt timing,
UART wiring, SPI signals and physical SD media. The host build omits
TMS9918 video and XMODEM, YMODEM and ZMODEM transfers.

## Build the host tools

PlatformIO builds z80asm when it needs to assemble a guest or compare
the disassembler listing. It builds GNU mtools to create and inspect
FAT images. To build both ahead of time, run

```sh
pio run -e host -t z80asm -t mtools
```

The [build script] downloads [z80asm 1.8] and [GNU mtools 4.0.50] as
needed and checks each archive against its pinned SHA-256 digest.
Linux and macOS use the release's `configure` script to detect C library
features. Windows uses the [MinGW configuration] and needs no Unix shell.
SCons compiles both tools on all three hosts.

For offline use, keep the two `.tar.gz` files in `firmware/.pio/downloads/`
or copy them there with their original names. Install the PlatformIO
platforms and compilers before going offline. Cleaning a build leaves
the download cache intact. If a checksum fails, remove just the named
archive and retry with network access.

[integration tests]: #run-the-integration-tests
[install the development tools]: README.md#set-up-a-fresh-checkout
[host tools]: #build-the-host-tools
[launcher]: ../../firmware/test/integration/interactive.py
[monitor command reference]: ../reference/monitor-commands.md
[Rev 6 package]: ../../README.md#latest-development-build
[build the ROM and disk image]: romwbw-port.md#build-the-rom-and-disk-image
[initialize the RomWBW submodule]: #start-the-monitor
[test runner]: ../../firmware/test/run_integration.py
[RomWBW build prerequisites]: romwbw-port.md#build-the-rom-and-disk-image
[replay a boot]: #replay-a-boot
[locally staged card]: ../../guest/README.md#stage-an-sd-card
[images, logs and traces]: #investigate-a-failure
[Monitor and file commands]: #check-monitor-and-file-operations
[monitor tests]: ../../firmware/test/integration/monitor.py
[console tests]: ../../firmware/test/integration/test_interactive.py
[Comparison with the assembler listing]: #check-the-assembler-listing
[Guest programs]: #check-the-guest-programs
[guest suites]: guest-tests.md
[Time FGETFREE requests]: #time-fgetfree-requests
[the same guest on hardware]: guest-tests.md#benchmark-sys_info
[Boots and relaunches]: #replay-a-boot
[terminal tests]: ../../firmware/test/integration/test_terminal.py
[disassembler test]: ../../firmware/test/integration/disasm.py
[z80ops.asm]: ../../firmware/test/fixtures/z80ops.asm
[guest tests]: ../../firmware/test/integration/guests.py
[CP/M 2.2 archive]: https://schorn.ch/cpm/zip/cpm2.zip
[CP/M 3 archive]: https://schorn.ch/cpm/zip/cpm3.zip
[disk builder]: ../../firmware/scripts/cpm3_image.py
[packaged AltairZ80 disks]: ../../firmware/test/integration/simh.py
[selected bank]: hardware-validation.md#bank-isolation-and-guest-launch
[boot tests]: ../../firmware/test/integration/romwbw.py
[host build]: ../../firmware/test/integration/build.py
[disk adapter]: ../../firmware/test/fat_image.h
[CP/NET drive]: ../guides/romwbw.md#share-sd-card-files-with-cpnet
[host adapter]: ../../firmware/test/integration/board.c
[RZ80 model]: https://github.com/rejunity/z80-from-schematics/tree/bfdb6a9c683ab60f23de313b066ca19a5a142295/cmodel
[emulator build]: ../../firmware/test/integration/rz80.c
[MIT license]: ../../firmware/test/integration/rz80/LICENSE.txt
[firmware bus driver]: ../../firmware/lib/bus/bus.c
[UARTs]: ../../firmware/test/integration/uart.c
[Hardware Validation]: hardware-validation.md
[build script]: ../../firmware/scripts/host_tools.py
[z80asm 1.8]: https://download.savannah.nongnu.org/releases/z80asm/z80asm-1.8.tar.gz
[GNU mtools 4.0.50]: https://ftp.gnu.org/gnu/mtools/mtools-4.0.50.tar.gz
[MinGW configuration]: ../../firmware/scripts/mingw/config.h
