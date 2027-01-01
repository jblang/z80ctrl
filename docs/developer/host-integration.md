# Host integration tests

This page is for anyone checking a change to the firmware or guest programs
before trying it on a board. The integration tests run scripted sessions on the
monitor and device handlers from your checkout, with an emulated Z80, 512 KiB
of banked RAM and a FAT disk image. To type at the monitor yourself, see [Run
the monitor on your computer].

If you're starting with a fresh checkout, [install the development tools]
first. Run PlatformIO from the repository root. Use `host` with Clang or GCC
on macOS and Linux, or `host-win` with PlatformIO's MinGW on Windows.
PlatformIO builds the [host tools] on demand.

## Run the integration tests

The default suite assembles the guests and stages a card. That step needs the
ZSDOS license from the RomWBW submodule.

```sh
git submodule update --init guest/RomWBW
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
| `guests` | [Guest programs], the [guest suites], the [packaged AltairZ80 disks] and the [standalone SD card distribution][sd-dist] | Guest binaries, catalog files and `SIMH/` |
| `benchmark` | [Time FGETFREE requests], SYSINFO dispatch, port I/O and memory transfers | Z8CTEST with `bench` and `benchio` |
| `romwbw` | [Boots and relaunches], CP/M 2.2, banked CP/M 3 and CP/NET reads | RomWBW ROM and combo disk |
| `both` | `monitor`, `disasm` and `guests` | Same as `guests` |
| `all` | `both` and `romwbw` | Guest binaries, ROM and combo disk |

| Environment variable | Purpose |
| --- | --- |
| `Z80CTRL_SUITE` | Select one suite group (default `both` for `integration`, `all` for `integration-all`). |
| `Z80CTRL_CARD` | Path to an extracted or locally staged `sd_card` directory; skips `disasm` in `both` and `all`. |
| `Z80CTRL_SEED` | Seed controlling RomWBW prompt delay and alternate bank selection (default `0`). |
| `Z80CTRL_KEEP` | Set to `1` to retain temporary images, logs and traces after the run. |
| `Z80CTRL_BOOT_IDLE` | Seconds to wait at the first boot menu in PTY terminal tests (default `0.2`). |

Interactive sessions also accept `Z80CTRL_IMAGE` to reopen a saved disk image
(see [Run the monitor on your computer]).

On macOS and Linux the [terminal tests] also drive the interactive
launcher through a pseudoterminal. The `monitor` group checks editing,
guest control keys, saved images and terminal recovery. The `both` group
adds GREET's debugger stops and ACIA trace. The `all` group boots both
CP/M versions in that session.

## What each suite checks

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

### Check the packaged AltairZ80 disks

`CPM2.DSK` and `APP.DSK` from Peter Schorn’s [CP/M 2.2 archive] are stored
unchanged in `guest/assets/` with uppercase names. The staging target
copies them to `SIMH/` alongside `CPM3.DSK`. The unwanted `128SSSD.IMD`
and `APPLEIICPM.DSK` images and the committed `I.DSK` have been removed.
Staging atomically creates `SIMH/I.DSK`, `SIMH/J.DSK`, `SIMH/K.DSK` and
`SIMH/L.DSK` as empty 8 MiB `E5h`-filled hard disks and preserves existing
files on re-staging, so use a fresh staging directory for a release.

The [packaged AltairZ80 disks] integration case verifies that
`128SSSD.IMD`, `APPLEIICPM.DSK` and `HD.DSK` are absent, checks that
`I.DSK`–`L.DSK` are empty 8 MiB `E5h`-filled images, and boots disposable
copies of both system disks. Under CP/M 2.2 it lists `J.DSK` as drive J:
and runs `FAC.COM` from `APP.DSK`. Under CP/M 3 it checks that drive I: is
empty, then copies a file to `I.DSK` and back through the SIMH reader and
writer and compares the bytes.

### Check the standalone SD card distribution

The [standalone SD card distribution][sd-dist] suite copies `zsdos.bin`,
`AUTOEXEC.Z8C`, `TOOLS/`, `DEV/` and `DOCS/` onto a disposable
16 MiB FAT image and drives the interactive runner over a raw PTY. It
verifies the `ZDE`/`ASM`/`LOAD` edit-assemble-run milestone (checking saved
source, generated artifacts and unchanged tool digests), core `/TOOLS/`
utilities and `/DEV/` compilers.

### Replay a boot

Use the `romwbw` group with `integration` to boot the ROMs and disk
already in `guest/build/sd-card/romwbw/`. Set `Z80CTRL_CARD` to use
another card. Allow space for **23** 64 MiB images (about 1.5 GiB: one
template, `old-rom`, 16 main scenarios, four `bad-*` requester cases and
`simh-rom`).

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
| `old-rom` | Rejects a ROM lacking the `Z8CI\x02` revision-2 marker before altering manual or automatic mounts. |
| `bare` and `ls` | Both return quietly on the halt key. The second lists the directory before booting and enables `watch halt on`. |
| `pending` and `banks` | Boot with a halt request already queued or with a different initial bank selection. |
| `mounts` | Preserves manual `A:` floppy and `I:` Altair HDSK mounts, enforces the RomWBW mount lock across pause/resume without reset, then releases on explicit `reset` and boots `Z8CDSK7:`. |
| `debug-halt` | Confirms a debugger `HALT` stops execution and releases the RomWBW mount lock. |
| `acia` and `sparse` | With all four ACIAs attached or just ACIA0 and ACIA3, HBIOS starts one SSER console on ACIA0. `sparse` also mounts a read-only `HD7.IMG` and verifies `Z8CDSK7: ... LBA,R/O` registers across empty slots `1–6`. |
| `uart-aux` | In `uart-aux.trace` the runner queues 19h on UART1. Boot continues until the halt key arrives on UART0. |
| `clock` | On CP/M 2.2, `TIMER` checks ticks and seconds before and after `TIMER /Z`. `CPUSPD H` leaves the speed at 10 MHz. |
| `zsdos-clock` | Verifies ZSDOS detects the ticking RTC via `Z8CRTC` and installs the RomWBW HBIOS clock driver. |
| `cpm22` and `cpm3` | The runner boots slice `1.0` or `1.3` and relaunches RomWBW. |
| `share22` and `share3` | The CP/NET client on each disk reads the same file from the server. |
| `iowait-00-3f` | Exercises `Z8CDSK0:`, `Z8CRTC`, timer and CP/NET under the narrow `J4 = 00h–3Fh` wait range. |
| `bad-count-{22,3}` and `bad-revision-{22,3}` | Verifies both installed CP/NET requesters reject malformed SYSINFO count or revision replies without sending BDOS commands. |
| `simh-rom` | Verifies `simh.rom` (`SBC_simh_z80ctrl`) boots `HDSK0:0` into CP/M 2.2 over a raw PTY. |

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

When a scripted guest reaches the cycle limit, the trace shows the PC, recent
instruction fetches and bank selections. It also reports the last port access,
received control command and console byte if the guest used those services.

## How the host runs a guest

The [host build] compiles the monitor, port dispatcher and file services
into one executable. The [host adapter] pairs them with Renaldas Zioma's
[RZ80 model] (emulating the Z80 and 512 KiB of banked RAM) while the
[disk adapter] maps FatFs sector reads and writes to a host FAT image.

```mermaid
---
title: Host test runner layers from firmware to FAT image
---
block-beta
    columns 3

    block:fw:3
        columns 3
        fw_title["Real firmware (compiled for host)"]:3
        mon["Monitor"]
        io["Port dispatcher & device handlers"]
        fs["FatFs"]
    end

    block:shim:3
        columns 3
        shim_title["Host shims"]:3
        board["board.c + RZ80 (Z80 & 512 KiB RAM)"]
        periph["Mock UART, timer & RTC"]
        disk["fat_image.h (sector adapter)"]
    end

    block:host:3
        columns 3
        host_title["Host storage & tools"]:3
        card["Staged or supplied sd_card/"]
        space
        img["Host FAT disk image"]
    end

    card -- "mtools" --> img
    disk <--> img
```

Use mtools to inspect files the monitor, native guests and standalone
CP/M programs write directly to that volume. When RomWBW boots a slice
of `/ROMWBW/HD0.IMG`, the files on the CP/M boot drive are inside that
disk image. A [CP/NET drive] maps to an exported FAT directory.

The [host adapter] clocks the [RZ80 model] one edge at a time. The
[emulator build] uses the five C files and header under the [MIT license].
The PWM clock used by `run` and the software clock used by `debug` and
`step` drive the same Z80 pins.

The [firmware bus driver] pulses /RESET and waits for /BUSACK before
taking control of RAM. During port I/O the adapter asserts /WAIT until
the firmware requests the bus. It checks that the Z80 holds the address
and strobes through the wait. On startup the runner takes an exclusive
file lock (`flock` on POSIX, `_SH_DENYWR` on Windows) on the FAT image
and closes open files, mounts and any RomWBW session on `quit` or EOF.

| File | Responsibility |
| --- | --- |
| [run_integration.py](../../firmware/test/run_integration.py) | Suite CLI, disposable temp workdir, 90-second subprocess timeout, and `--keep` retention. |
| [build.py](../../firmware/test/integration/build.py) | Host executable source list and preprocessor defines (`Z80CTRL_HOST`). |
| [main.c](../../firmware/test/integration/main.c), [board.c](../../firmware/test/integration/board.c), [console.c](../../firmware/test/integration/console.c), [uart.c](../../firmware/test/integration/uart.c), [ihex.c](../../firmware/test/integration/ihex.c), [rz80.c](../../firmware/test/integration/rz80.c), [fat_image.h](../../firmware/test/fat_image.h) | C host harness, RZ80 glue, simulated UART/timer/RTC, and FAT image sector adapter. |
| [fixtures.py](../../firmware/test/integration/fixtures.py), [monitor.py](../../firmware/test/integration/monitor.py), [disasm.py](../../firmware/test/integration/disasm.py), [guests.py](../../firmware/test/integration/guests.py), [simh.py](../../firmware/test/integration/simh.py), [sd_dist.py](../../firmware/test/integration/sd_dist.py), [romwbw.py](../../firmware/test/integration/romwbw.py), [interactive.py](../../firmware/test/integration/interactive.py), [test_interactive.py](../../firmware/test/integration/test_interactive.py), [test_terminal.py](../../firmware/test/integration/test_terminal.py) | mtools helpers and Python test suites. |

### Simulated peripherals

While the Z80 runs, the host polls the keyboard on opcode fetches so
the halt key leaves port reads and writes intact.

| Device | Host behavior |
| --- | --- |
| [UARTs] | Transmit interrupts run immediately. UART0 uses the terminal in a live session. UART1 loops each transmitted byte back to its receiver. |
| Timer and RTC | The system timer advances with PWM cycles. Each session starts with the same RTC value, even when you reopen a saved image. The RTC changes only when set. |

See [Hardware Validation] for clock progression, interrupt timing,
UART wiring, SPI signals and physical SD media. The [host build] enables
`FEAT_RTC=1` (with `FEAT_RTC_DS1302=0`), reserves SPI1 on IOX1
(`IOX_SPI_MASKS=0x10,0,0,0,0,0,0`), and omits TMS9918 video
(`FEAT_TMS9918=0`), SN76489 sound (`FEAT_SN76489=0`), MSX keyboard
(`FEAT_MSX_KEY=0`), and X/Y/ZMODEM (`FEAT_XYMODEM=0`, `FEAT_ZMODEM=0`).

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

[Run the monitor on your computer]: host-monitor.md
[install the development tools]: README.md#set-up-a-fresh-checkout
[host tools]: #build-the-host-tools
[test runner]: ../../firmware/test/run_integration.py
[RomWBW build prerequisites]: romwbw-port.md#build-the-rom-and-disk-image
[replay a boot]: #replay-a-boot
[locally staged card]: guest-build.md#stage-an-sd-card
[images, logs and traces]: #investigate-a-failure
[Monitor and file commands]: #check-monitor-and-file-operations
[monitor tests]: ../../firmware/test/integration/monitor.py
[console tests]: ../../firmware/test/integration/test_interactive.py
[Comparison with the assembler listing]: #check-the-assembler-listing
[Guest programs]: #check-the-guest-programs
[guest suites]: guest-tests.md
[Time FGETFREE requests]: measuring-performance.md#time-fgetfree-requests
[Boots and relaunches]: #replay-a-boot
[terminal tests]: ../../firmware/test/integration/test_terminal.py
[disassembler test]: ../../firmware/test/integration/disasm.py
[z80ops.asm]: ../../firmware/test/fixtures/z80ops.asm
[guest tests]: ../../firmware/test/integration/guests.py
[CP/M 2.2 archive]: https://schorn.ch/cpm/zip/cpm2.zip
[packaged AltairZ80 disks]: ../../firmware/test/integration/simh.py
[sd-dist]: ../../firmware/test/integration/sd_dist.py
[selected bank]: hardware-validation.md#bank-isolation-and-guest-launch
[boot tests]: ../../firmware/test/integration/romwbw.py
[host build]: ../../firmware/test/integration/build.py
[disk adapter]: ../../firmware/test/fat_image.h
[CP/NET drive]: ../guides/cpnet.md#share-sd-card-files-with-cpnet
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
