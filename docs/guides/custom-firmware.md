# Build custom firmware

Build the firmware yourself when you want to add or leave out features, use
the clock on the I/O expander, or connect SPI peripherals. For the stock
configuration you can [upload the packaged firmware] without installing any
build tools.

Your AVR needs the UART0 bootloader, just as it does for the packaged
firmware.

## Build and upload from source

1. Follow the [source checkout setup] through the PlatformIO installation
    steps. If you want to change which commands and drivers the monitor
    includes, [select the firmware features] before you build.

2. Open a terminal in the repository root and build the monitor. Use `rev6`
    for Rev 6 or `rev4` for Rev 4.

    ```sh
    pio run -e rev6
    ```

    The first build downloads the AVR toolchain. When it finishes, you'll
    find the compiled monitor in `firmware/.pio/build/<env>/firmware.hex`
    (for example, `firmware/.pio/build/rev6/firmware.hex`).

3. Build the matching guests into a fresh staging directory. Choose a new
    path in place of `scratch/card` if that directory already exists. On
    Linux or macOS, use the following command.

    ```sh
    Z80CTRL_SD_CARD_DIR=scratch/card pio run -e host -t sd-card
    ```

    On Windows, use PowerShell.

    ```powershell
    $env:Z80CTRL_SD_CARD_DIR = 'scratch/card'
    pio run -e host-win -t sd-card
    Remove-Item Env:Z80CTRL_SD_CARD_DIR
    ```

    If you plan to boot RomWBW, install the [RomWBW build tools] and add
    `-t romwbw` to the same staging command. Copy the contents of
    `scratch/card/` to the card as described in [Prepare the SD card].

4. [Connect your serial adapter], then upload from the repository root.
    Replace `PORT` with the device name for your adapter (and `rev6` with
    `rev4` for Rev 4).

    ```sh
    pio run -e rev6 -t upload --upload-port PORT
    ```

    PlatformIO builds and sends the monitor using the Arduino upload protocol
    at 115200 baud. When it reports success, [open the serial console].

## Select firmware features

The tables below show the stock settings. To change the selection, find
`build_flags` under `[common]` in [firmware/avr.ini]. Remove the leading
semicolon from the `-D` line for each override you want, then build and upload
as usual. A value of `1` enables a feature and `0` disables it.

### Default-on features (`=0` to disable)

| Override | Effect on the build |
| --- | --- |
| `FEAT_BDOS_FAT=0` | Removes standalone ZSDOS-on-FAT, including COM launch. CP/NET stays enabled. |
| `FEAT_CPNET_FAT=0` | Removes the CP/NET server for CP/M 2.2 and CP/M 3. Standalone programs can still use directories assigned with `share`. |
| `FEAT_NATIVE_FAT=0` | Disables native guest file and directory calls. The monitor can still launch PRG files and access the SD card. |
| `FEAT_SIMH_PSEUDO=0` | Frees FEh and removes SIMH tape commands, file searches, clocks, timers, CPU speed control and interrupts. Native RTC access on `05h/06h` (`14h–15h`) and `clock.prg` stay available when `FEAT_RTC=1`. |
| `FEAT_BLOCK_DISK=0` | Removes native block disk commands (`20h–2Fh`). Native RomWBW ROMs (`RCZ80_z80ctrl*`) require `FEAT_BLOCK_DISK=1`. |
| `FEAT_SIMH_HDSK=0` | Frees port FDh and removes slots I–L (`8`–`11`) and AltairZ80 128-byte HDSK geometry. Native block disk commands (`20h–2Fh`), numbered image discovery (`A:`–`H:`) and `romwbw` stay available when `FEAT_BLOCK_DISK=1`. |
| `FEAT_SIMH_FLOPPY=0` | Removes the Altair 88-DISK controller and `boot`. The four ACIA pairs remain available. |
| `FEAT_FASTSEEK=0` | Saves RAM and flash by omitting FatFs cluster maps. Seeking in floppy and hard disk images can take longer. |
| `FEAT_SEARCH_PATH=0` | Removes the monitor `path` command and search directories for programs, scripts and standalone CP/M support files. Local and explicit paths still work. |
| `FEAT_DIR_SORT=0` | Removes directory sorting (`/o`, `-S`, `-t`, `-r`, `-U`, and default name sort). Wide, detailed, `/a`/`-a`, and `/p`/`-m` paging stay available in FAT order. |
| `FEAT_RECURSIVE=0` | Removes recursive copy (`copy /s`, `cp -r`) and delete (`deltree`, `rm -r`). Single-file copies/deletes and empty-directory `rmdir`/`rd` stay available. |
| `FEAT_SCRIPT_FLOW=0` | Removes `do`, `:label`, `goto`, single-line `if`, and `exit`/`return` from scripts. Positional args, `echo`, `pause`, `defecho`, `echo_on`/`echo_off`, and `rem`/`;` stay available. |
| `FEAT_DISASM=0` | Removes `disasm`. Opcode watches print the fetched address and byte. Breakpoints and stepping still work. |
| `FEAT_ZMODEM=0` | Removes `sz`, `rz`, and automatic ZMODEM reception. |
| `FEAT_INTEL_HEX=0` | Removes Intel HEX input at the prompt, `loadhex` and `savehex`. Binary load and save remain available. |
| `FEAT_HELP_DESCRIPTIONS=0` | Shows command names and arguments in `help` and omits descriptions from `help <command>`. Hidden aliases stay hidden from bare `help`. |
| `FEAT_BANKING=0` | Removes memory bank autodetection, banked transfers and `base`. The build assumes unbanked 64 KiB RAM. |
| `FEAT_TMS9918=0` | Removes AVR video detection, initialization, port observers and TMS monitor commands. |
| `FEAT_SN76489=0` | Removes startup muting and `survey` reporting for the SN76489 sound chip (`SN76489_PORT`, default `0xFF`). |
| `FEAT_MSX_KEY=0` | Removes the emulated MSX keyboard matrix (`MSX_KEY_BASE`, default `0xA9`). |
| `FEAT_RTC=0` | Removes `date` and physical RTC access. ZSDOS clock calls fail. SIMH and CP/NET clock reads return all zeros. |

### Optional features (`=1` to enable)

| Override | Effect on the build |
| --- | --- |
| `FEAT_XYMODEM=1` | Adds `rx` for XMODEM or YMODEM reception and `sx` for XMODEM transmission. |
| `FEAT_FORCE_DELETE=1` | Adds `/y` on `deltree` and `-f` on `rm` to bypass confirmation prompts. Requires `FEAT_RECURSIVE=1`. (`copy /y` and `cp -f` are always enabled.) |
| `FEAT_VOL_LABEL=1` | Enables FatFs volume labels (`FF_USE_LABEL`) and adds `vol` and `label`. |
| `FEAT_RTC_DS1306=1` | Selects the DS1306+ RTC driver on the I/O expander instead of DS1302+. |
| `FEAT_SST_FLASH=1` | Adds `erase` and `flash` for SST39SF0x0 flash. Requires `FEAT_BANKING=1` at build time and an autodetected 512K ROM/RAM card at runtime. |
| `FEAT_DEBUG_SLOW_CPU=1` | Lengthens software-clock debugger pulse and settling delays (`200 ns` high / `250 ns` settle) for slower NMOS Z80 CPUs. Stock builds target 10 MHz CMOS Z80s (`60 ns` high / `150 ns` settle). |
| `FEAT_DEBUG_BDOS=1` | Adds `bdosdbg on` and `bdosdbg off` to trace standalone and exported-drive requests. Tracing starts off. Requires standalone BDOS or CP/NET. |
| `FEAT_BENCHMARK=1` | Adds the `bench` command and hot-path diagnostic counters. |

### Port bases and J4 I/O wait overrides

Multi-port blocks use `*_BASE` macros and single ports use `*_PORT`. Leave
these commented unless your hardware differs from the default layout.

| Override | Default | Purpose |
| --- | --- | --- |
| `CTRL_BASE` | `0x05` | Two-port `z80ctrl` CTRL and DATA block. |
| `DISK_BASE` | `0x08` | Three-port Altair 88-DISK controller block (`FEAT_SIMH_FLOPPY=1`). |
| `ACIA_BASE` | `0x10` | Four emulated 6850 ACIA port pairs (eight consecutive ports). |
| `MSX_KEY_BASE` | `0xA9` | Two-port MSX keyboard matrix (`FEAT_MSX_KEY=1`). |
| `SN76489_PORT` | `0xFF` | Write-only SN76489 sound port (`FEAT_SN76489=1`). |
| `MEM_BANK_BASE` | `0x78` | Banked memory probe base (`FEAT_BANKING=1`; `78h` or `78h–7Ch`). |
| `IOWAIT_RANGE` | `IOWAIT_ALL` | Compile-time J4 wait setting. Rev 5/6 autodetects J4 only when set to `IOWAIT_ALL`; narrower values disable detection and fix the range at build time. |

See [J4 jumper settings] for valid `IOWAIT_RANGE` constants and
[Peripheral survey] for how `survey` reports active and disabled ports.

Standalone ZSDOS and CP/NET default to on independently. Either one
provides `share`, `unshare` and wildcard file operations. ZSDOS includes
submit-file checks and timestamp updates. Setting the clock with ZSDOS
function 99 also requires `FEAT_RTC`. CP/NET includes CP/M 3 operations
such as exact file lengths and full directory searches. [Flag definitions]

The FEh pseudo-device, native block disk commands, FDh hard disk controller
and 88-DISK floppy controller have separate switches. Disable
`FEAT_BLOCK_DISK`, `FEAT_SIMH_HDSK` and `FEAT_SIMH_FLOPPY` to remove `mount`
and `unmount`. The four serial pairs remain available. `FEAT_FASTSEEK` defaults
to on when any disk controller is enabled.

### Try a build with different features

For a one-off build in a POSIX shell, pass the flags on the command line. This
example keeps RomWBW disk images and native FAT while dropping floppy support,
standalone BDOS, and CP/NET.

```sh
PLATFORMIO_BUILD_FLAGS="-DFEAT_SIMH_FLOPPY=0 -DFEAT_BDOS_FAT=0 -DFEAT_CPNET_FAT=0" pio run -e rev6
```

To upload that selection, add `-t upload --upload-port PORT` to the same
command. A plain `pio run -e rev6` builds with the settings saved in the
configuration file.

### Update older build overrides

If your copy of `firmware/avr.ini` has overrides from an earlier version,
make these changes.

- Replace `FEAT_SIMH` with `FEAT_SIMH_PSEUDO` and `FEAT_PATH` or
  `FEAT_BDOS_FAT_PATH` with `FEAT_SEARCH_PATH`.
- If you used `FEAT_BDOS_FAT=0` to disable both CP/M services, also set
  `FEAT_CPNET_FAT=0`. Remove overrides for individual BDOS and CP/NET
  operations.
- Remove `FEAT_ROMWBW` and `FEAT_SIMH_HDSK_ALTAIR`. HDSK includes both
  disk geometries and the `romwbw` command. Use `FEAT_FASTSEEK=0` to
  omit the cluster maps.
- Replace `FEAT_XMODEM_1K=0` with `XMODEM_TX_SIZE=128` for 128-byte
  `sx` packets. The default is 1024 bytes. Reception accepts both sizes.

## Select the RTC driver

The monitor's `date` command needs to know which real-time clock (RTC) to read.
The standard build uses the DS1302+ on the CPU, RAM, and RTC companion board.
If that's the clock you're using, the driver is already selected.

If you use the DS1306+ on the I/O expander, follow these steps.

1. Open `firmware/avr.ini` and find `build_flags` under `[common]`.

2. Uncomment `-DFEAT_RTC_DS1306=1` to switch from the default DS1302+ driver.

3. Build and upload the monitor. Once you have a prompt, type `date` to read
   the clock.

- [PlatformIO build flags]
- [CPU, RAM, and RTC companion board assembly]
- [I/O expander board assembly]

## Reserve SPI chip selects

Leave SPI peripherals disconnected while you configure the I/O expander.
In [firmware/avr.ini], find `build_flags` under `[common]`. For SPI1 on U2
at address 1, remove the leading semicolon from this line.

```ini
-DIOX_SPI_MASKS=0x10,0,0,0,0,0,0
```

The seven entries correspond to expander addresses 1 through 7. Set the
entry for U2 to `0x10` for SPI1, `0x20` for SPI2, `0x40` for SPI3 or `0x80`
for SPI4. Combine the bits for multiple headers. Leave the entries for U3
and all even addresses at zero. An even address with a nonzero mask still
reserves the pins but cannot use SPI.

[Build and upload the monitor], then [check the idle chip selects]
before attaching any peripherals.

[source checkout setup]: ../developer/README.md#set-up-a-fresh-checkout
[Connect your serial adapter]:
  firmware-installation.md#connect-the-serial-adapter
[Prepare the SD card]: sd-card.md#prepare-a-new-card
[RomWBW build tools]: ../developer/romwbw-port.md#build-the-rom-and-disk-image
[select the firmware features]: #select-firmware-features
[open the serial console]: firmware-installation.md#open-the-serial-console
[firmware/avr.ini]: ../../firmware/avr.ini
[J4 jumper settings]: ../reference/classic-jumpers.md#j4-io-wait-address
[Peripheral survey]: ../reference/monitor-commands.md#peripheral-survey
[Flag definitions]: ../../firmware/lib/emulation/emulation_config.h
[PlatformIO build flags]: ../../firmware/avr.ini
[CPU, RAM, and RTC companion board assembly]: ../hardware/cpu-ram-rtc.md
[I/O expander board assembly]: ../hardware/io-expander.md
[Build and upload the monitor]: #build-and-upload-from-source
[upload the packaged firmware]: firmware-installation.md
[check the idle chip selects]:
  ../hardware/io-expander.md#reserve-populated-spi-headers
