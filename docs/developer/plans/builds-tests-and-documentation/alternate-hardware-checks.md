# Alternate hardware checks

**Open · 2026-12-31.** Consolidates all untested hardware, jumper, and
peripheral checks in swap-minimizing order: start with stock Rev 6 +
CPU/RAM/RTC on the bench (J4 narrow range and RTC retention), add IOX
and video/sound cards without pulling the CPU/RAM/RTC board, then swap memory
boards (four-window module, unbanked 64K RAM), then swap to the NMOS Z80,
and finish with the independent USBasp bootloader check.

**Priority 1 (High importance / Medium effort).**

Supersedes `iox-hardware-validation.md`, `four-window-mapper.md`,
`nmos-debugger-timing.md` and `usbasp-bootloader.md`.

## Swap matrix

| Order / Section | Swap / hardware needed | Firmware |
| --- | --- | --- |
| 1. [J4 narrow I/O wait and RTC retention](#j4-narrow-io-wait-and-rtc-retention) | Stock Rev 6 + CPU/RAM/RTC (0 swaps — move J4 jumper only) | Stock `rev6` |
| 2. [I/O expander and peripherals](#io-expander-and-peripherals) | Additive: plug in IOX + MCP3008 + DS1306 + UART1 jumper | Stock `rev6` (+ `IOX_SPI_MASKS`, `FEAT_RTC_DS1306=1`, `FEAT_RTC=0`), then restore stock |
| 3. [Video and sound cards](#video-and-sound-cards) | Additive: plug in TMS9918A VDP and/or SN76489 PSG | Stock `rev6` (+ optional `TMS_MULTICOLOR` check) |
| 4. [Four-window mapper](#four-window-mapper) | Swap CPU/RAM/RTC → CPU card + 512K ROM/RAM (`MM_Z2`) module | Stock `rev6` (+ optional `FEAT_SST_FLASH=1`) |
| 5. [Unbanked 64K RAM](#unbanked-64k-ram) | Swap 512K ROM/RAM → unbanked 64K RAM (CPU card stays in) | Stock `rev6` |
| 6. [NMOS Z80 debugger timing](#nmos-z80-debugger-timing) | Swap CMOS Z80 → NMOS Z80 (2.5–4 MHz) | `FEAT_DEBUG_SLOW_CPU=1`, then stock `rev6` |
| 7. [USBasp bootloader](#usbasp-bootloader) | USBasp + blank/spare ATmega1284P | `classic-bootloader`, then `rev6` or `rev4` |

## J4 narrow I/O wait and RTC retention

These checks run on the existing Rev 6 + CPU/RAM/RTC setup before plugging in
or swapping any boards.

1. **J4 narrow I/O wait and autodetection** (host-mocked only in `d6fdab0` /
   [IORQ optimization]):
   - Move J4 to `00h–3Fh`. Run `survey` and confirm `I/O wait: 00-3F` with
     `hdsk`, `simh` and `msxkey` shown disabled while `05-06 z80ctrl`,
     `08-0A floppy` and `10-17 acia0..3` remain enabled.
   - Run `Z8CTEST.PRG`, `BDOSTEST.COM`, and `romwbw` (`RCZ80_z80ctrl_ram`,
     verifying `Z8CDSK0:`, `Z8CRTC`, `Z8CTMR` and CP/NET `NETWORK K:=C:[0]`
     all work without `FDh`/`FEh`).
   - Briefly remove the J4 jumper and confirm `survey` reports
     `I/O wait: none`. Restore J4 to `00h–FFh` (`11–12`).
2. **RTC battery retention (passive across swaps).** Record `date` and local
   PC time before powering off for board swaps. After powering back on, read
   `date` **before** running `run_board.py` and verify the elapsed time
   matches ([RTC battery retention]).

## I/O expander and peripherals

With an SPI I/O expander board connected, check the header selects through
power-up and reset with peripherals disconnected. Then check GPIO loopback,
UART1 loopback, reserved pins, an MCP3008 ADC and both RTC drivers. Record the
firmware revision, expander addresses, jumper settings and results.

Follow [Hardware Validation] and use disposable media. See the
[GPIO commands] and [timer commands]. The onboard MCP23S17 at address 0 is
private to the firmware.

1. **Selects.** With peripherals disconnected, follow the [select checks] for
   both J11 positions if the backplane supports D15 reset. Verify with a
   multimeter or LED that reserved chip-select pins stay inactive (high)
   after power-up, after reset and during SD and RTC traffic.
2. **GPIO and UART1 loopback.** Check discovery and the [A0–A1 loopback] from
   the installed card, then direction, output preload and pull-ups at addresses
   1, 2, 4 and 7. An invalid selection made after a valid one must leave the
   pins alone. Reserved selects must stay inactive. While jumper wires are out,
   also run the [UART1 wired loopback] test with `ACIATEST`.
3. **ADC.** With U2 at address 1 and `IOX_SPI_MASKS` reserving SPI1, send
   `01 80 00` slowly as described in the [control interface follow-ups].
   Expect readings near `0` at ground and `1023` at Vref. Recheck GPIO, SD and
   RTC afterward.
4. **Clock.** Check native (`clock.prg`, `13h`/`17h`) and SIMH (`07h–0Ah`)
   [clock reads] with each RTC driver (`DS1302+` and `DS1306+`), and the timer
   without an RTC (`FEAT_RTC=0`).
5. Restore stock `rev6` firmware before removing the IOX board.

The order of the [driver]'s startup writes matters. It writes zero to physical
register 05h before any read. That clears BANK if the chip was left in bank 1,
or disables GPINTENB in bank 0. It then enables hardware addressing through
addresses 0 and 4 and raises the reserved latches before configuring other
pins. See the [MCP23S17 datasheet], Table 3-1 and section 3.5.6, and the [Rev A
erratum] about addresses with A2 high.

## Video and sound cards

Run while the CPU/RAM/RTC board is still installed, then remove video and
sound cards before swapping memory boards.

1. **TMS9918A VDP** (autodetection from `d6fdab0`, out-of-line `tms_save_reg`
   from `8631492`, multicolor table from the [firmware code review]):
   - Plug in the VDP with `/FONT.BIN` on the card, cold boot and confirm
     `survey` lists `BE-BF tms9918`.
   - Follow the [video checks]: verify `tmsdump 208 20f` matches glyph `A`
     (`38 44 44 44 7C 44 44 00`), check an edited-font load and a
     missing/short font diagnostic, and verify `tms_save_reg` shadowing from
     Z80 writes to `BEh`/`BFh` (or RomWBW with `TMSENABLE=TRUE`).
   - *Optional:* to verify the 768-entry `tms_multicolor_name` table from the
     [firmware code review], build with `tms_init(TMS_MULTICOLOR)` in
     `src/z80ctrl.c` and confirm `tmsdump 3800 3aff` shows six groups of four
     identical 32-byte rows (`00`–`1f` through `a0`–`bf`). Restore stock
     `rev6` afterward.
2. **SN76489 PSG.** Confirm `survey` lists `FF sn76489` and that
   `reset` silences an active tone via `sn76489_mute()`.

## Four-window mapper

With a [four-window module] fitted (`MEM_512K_ROM_RAM`, ports `78h–7Ch`),
check that `debug 0` stops on the first opcode after reset and that the
[alternate RomWBW ROM] boots. Record the build, mapper port and results.

The Rev 6 debugger stops correctly with the stock two-window mapper, which is
the only one the host models. On this module, taking the bus after reset to set
the banks might clock the Z80 past its first instruction.

1. Build stock Rev 6, which detects the module at ports `78h–7Ch`. `survey`
   should report `Memory: 512K ROM/RAM (banked)` and `78-7C 512k rom/ram`.
2. Note the current base and select 64 KiB of scratch RAM with `base`. Write
   two NOPs and a HALT with `poke 0 00 00 76` and check them with `dump 0 2`.
3. Clear breakpoints and watches with `break off` and `watch off`. Set
   `break opfetch` and `watch opfetch 0 2`. Run `debug 0`, then `step`. Expect
   stops at `0000h` and `0001h`. A first stop at `0001h` means the debugger
   missed the first NOP. Record both stops and the disassembly.
4. Test launching a native `.PRG` using noncontiguous pages (folded from the
   [control interface follow-ups]) with a non-zero monitor `base`. Verify
   launches do not depend on `base`.
5. Clear the breakpoint and watch and restore the base.
6. Build and boot CP/M 2.2 and banked CP/M 3 with the `MM_Z2` ROM
   (`RCZ80_z80ctrl.rom`, 512 KiB) and a disposable copy of the disk image.
   Record the device list and disk number.
7. If an SST39SF0x0 flash chip is fitted, optionally rebuild with
   `FEAT_SST_FLASH=1` and check `erase` and `flash`.

## Unbanked 64K RAM

Tests `MEM_64K` autodetection and `mem_limit()` bounds added in `d6fdab0`
(untested on physical hardware).

1. Swap the four-window module for an unbanked 64 KiB RAM board (keeping the
   CPU card installed).
2. Confirm `survey` reports `Memory: 64K RAM (unbanked)` and that `base`
   rejects banked offsets above 64 KiB.
3. Run `cpmtest`, `bdostest` and an AltairZ80 CP/M 2.2 boot
   (`boot /SIMH/CPM2.DSK`), and confirm `romwbw` declines cleanly without a
   banked RAM board.

## NMOS Z80 debugger timing

Test the software-clock debugger with a physical NMOS Z80 on Rev 6, using
firmware built with `FEAT_DEBUG_SLOW_CPU=1`. Record the CPU part number and
speed grade, the firmware revision and the results.

Stock firmware is timed for a 10 MHz CMOS Z80. The slow-CPU option gives 2.5–4
MHz NMOS parts more time. The same delays passed Rev 6 runs with the CMOS CPU
in `ed6ad48`. The current build was checked only by disassembly, and no NMOS
Z80 has been tried.

| Setting | Clock high | Settling time | AVR cycles per T-state |
| --- | ---: | ---: | ---: |
| Stock | 60 ns | 150 ns | 13 at 20 MHz |
| `FEAT_DEBUG_SLOW_CPU=1` | 200 ns | 250 ns | 17 at 20 MHz, 19 at 24 MHz |

1. Fit the NMOS Z80. Set a safe `clkdiv` before any check with the hardware
   clock (for example, `clkdiv 5` for 4 MHz or `clkdiv 8` for 2.5 MHz).
   **Do not run `run_board.py run`**, which requires `clkdiv=2` (10 MHz).
2. Build and upload the firmware:

   ```sh
   PLATFORMIO_BUILD_FLAGS="-DFEAT_DEBUG_SLOW_CPU=1" pio run -e rev6 -t upload
   ```

3. Run manual debugger checks on `GREET.PRG`, plus `step 4096` with the
   `opfetch`, `memrd` and `miss` cases and the 1,024-byte `narrow-memwr` loop
   from the [debugger trials]. Every `/RD` and `/WR` edge must be seen, with
   exact stop addresses and RAM contents.
4. Optionally repeat with stock firmware to see whether the shorter times miss
   edges on this part.
5. Refit the CMOS CPU, restore `clkdiv 2` and restore stock firmware.

See [Select firmware features] for the option and the [debugger optimization]
for the CMOS results.

## USBasp bootloader

Program the bootloader on a factory-new or spare ATmega1284P (or spare Rev 4 /
Rev 6 board) with a USBasp, then upload the monitor over UART0. Only a dry run
has been done.

1. Check the [J3 wiring table] against the board and programmer before
   connecting power, if the programmer has a 10-pin connector.
2. Follow the [first-time installation procedure], which uses the
   `classic-bootloader` environment in [avr.ini].
3. Upload the stock `rev6` (or `rev4`) monitor over UART0 and check the startup
   banner.
4. Record the firmware revision, AVRDUDE output and result.

The [installation review] checked the fuses and upload command.

[A0–A1 loopback]: ../../../guides/native-programming.md#accessing-the-io-expander
[alternate RomWBW ROM]: ../../romwbw-port.md#alternate-rom-for-the-four-window-module
[avr.ini]: ../../../../firmware/avr.ini
[clock reads]: ../../../guides/native-programming.md#reading-the-real-time-clock
[control interface follow-ups]: ../complete/firmware/control-interface.md#hardware-still-needed
[debugger optimization]: ../complete/firmware/debugger-optimization.md#outcome
[debugger trials]: ../complete/firmware/debugger-optimization.md#debugger-trials
[driver]: ../../../../firmware/lib/iox/mcp23s17.c
[firmware code review]: ../complete/firmware/firmware-code-review.md#limits
[first-time installation procedure]: ../../../guides/firmware-installation.md#first-time-bootloader-programming
[four-window module]: ../../romwbw-port.md#boot-and-bank-switching
[GPIO commands]: ../../../reference/control-interface.md#external-expanders
[Hardware Validation]: ../../hardware-validation.md
[installation review]: ../complete/builds-tests-and-documentation/documentation-overhaul.md#hardware-and-installation
[IORQ optimization]: ../complete/firmware/iorq-optimization.md#limits
[J3 wiring table]: ../../../guides/firmware-installation.md#wire-a-10-pin-usbasp-to-j3
[MCP23S17 datasheet]: https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf
[Rev A erratum]: https://ww1.microchip.com/downloads/en/DeviceDoc/80311a.pdf
[RTC battery retention]: ../../hardware-validation.md#rtc-battery-retention
[select checks]: ../../../hardware/io-expander.md#reserve-populated-spi-headers
[Select firmware features]: ../../../guides/custom-firmware.md#select-firmware-features
[timer commands]: ../../../reference/control-interface.md#timer-and-rtc-commands-10h17h
[UART1 wired loopback]: ../../guest-tests.md#aciatest--acia-and-uart
[video checks]: ../../hardware-validation.md#video
