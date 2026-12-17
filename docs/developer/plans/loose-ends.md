# Loose ends

**Open · 2026-12-17.** Run the native console checks on macOS and Windows.
For the remaining board checks, choose the equipment you have available.
Record the revision, configuration and result with each check.

## macOS and Windows

The existing PlatformIO tests ran on macOS. The new console and Intel
HEX tests still need a native run there. The MinGW cross-build linked
on Linux. Windows has yet to run the tests or the live console.

Run `check`, `integration` and the [packaged integration suite] on each
system. Use `host` on macOS and `host-win` on Windows. Record the OS,
terminal and revision. The redirected input tests cover EOF at the
prompt and during guest execution. On macOS the pseudoterminal tests
also check terminal recovery after an interrupt and a failed mount.

Check the [interactive target] directly on each system. Set `Z80CTRL_CARD`
to the extracted Rev 6 `sd_card` directory and `Z80CTRL_IMAGE` to a new
file outside that directory.

1. Edit `ls` with Backspace and check for a single echo. Follow the
   [debugger procedure] using `loadbin 1000 /EXAMPLES/GREET.PRG 2`.
2. Create a HEX fixture from GREET with `savehex 1000 100f IN.HEX`.
   Clear those bytes with `fill 1000 100f 0`, run `loadhex IN.HEX` and
   `savehex 1000 100f OUT.HEX`. Compare the records with `type IN.HEX`
   and `type OUT.HEX`. Both files should contain the same data and EOF
   records.
3. Pause at the RomWBW menu. Boot `1.0`, run `DIR` and check that
   Ctrl+C reaches CP/M. Press Ctrl+], run `ls`, boot `1.3` and run
   `DIR` again. Try a custom halt key. Each halt should leave one
   clean prompt.
4. Check that `quit` restores the terminal. Reopen the saved image and
   read back `OUT.HEX`. Quit, unset `Z80CTRL_IMAGE` and start a temporary
   session. The HEX files should be absent and the source card unchanged.
   On Windows, also check terminal recovery after interrupting the
   runner and after a failed mount.

If a live boot fails, keep the transcript, keystrokes, timing and the
card or saved image used to reproduce it. Try the corresponding
[scripted boot] with the same ROM and disk. Record the seed printed by
the runner and keep the trace showing the bank mapping and first fetch.
Only scripted boots provide those diagnostics.

[interactive target]: ../host-integration.md#start-the-monitor
[debugger procedure]: ../../guides/monitor.md#debugging
[packaged integration suite]: ../host-integration.md#test-a-package-before-copying-it-to-a-card
[scripted boot]: ../host-integration.md#replay-a-boot

## Rev 6 follow-ups from completed plans

### Automated board checks

- **Firmware upload.** The [runner tests] simulated the upload. On the
  next planned Rev 6 firmware update, use the [board runner] with
  `run --upload` on a prepared card. Check `upload.log` for AVRDUDE
  verification. The runner should reopen UART0, confirm the card marker
  and finish the smoke test and cleanup without intervention.
- **Missing prompt after Z8CTEST.** In one [Rev 6 run], all 11 checks
  passed but the monitor prompt didn't return within 15 seconds. If it
  happens again, save `uart.log`, `events.log` and `report.json`. Capture
  HALT and UART0 before reopening the port, since reopening it can reset
  the board. Check for leftover mounts and files before repeating the test.

### Guest files and disk discovery

Use a separate disposable card with the full guest distribution. The
[smoke test card](../hardware-validation.md#test-files) has a smaller
set of programs. Record both revisions, the card image and the UART log.

- **Editor save and rename.** Open an existing scratch file in a
  [standalone CP/M editor](../../guides/cpm-on-fat.md#program-compatibility).
  Change a line, save over the file, rename it and exit to the monitor.
  After a cold restart, check the new name and edited contents. Remount
  the card on the computer and verify them again. The monitor's rename
  test and BDOSTEST don't exercise an editor's temporary file sequence.
- **CP/M 2.2 status display (low priority).** Extract `CPNETSTS.COM`
  from the [user 4 library](../romwbw-port.md#cpnet-client-archives)
  `CPN12Z8C.LBR` into user 0 on slice 0. [Map K to export C](../../guides/romwbw.md#start-cpnet-and-map-the-drive)
  and check that CPNETSTS shows K as the sole remote drive. The
  [earlier status check](complete/builds-tests-and-documentation/guest-service-board-tests.md#hardware-run-on-2026-12-11)
  used CP/M 3.
- **Offline image rename (low priority).** With only `HD0.IMG` and a
  read-only `HD7.IMG` in the [numbered slots](../../reference/monitor-commands.md#romwbw-disk-images),
  confirm slot 7 is read-only. Unmount the images and power down. On the
  computer, rename `HD7.IMG` to `HD5.IMG`, preserving the FAT read-only
  attribute. On the next cold boot, start RomWBW and check that slot 5
  is read-only and slot 7 is empty. The [DMA mock](../../../firmware/test/dma_mock_test.c)
  already tests the slot change.

### Installation and peripherals

- **USBasp.** The [installation review] checked the bootloader command
  with a dry run. On a factory-new ATmega1284P, follow the [first-time
  installation procedure]. Verify the bootloader by uploading the
  monitor through UART0 and checking the startup banner.
- **RTC, serial ports and video.** With the hardware fitted, check
  [battery retention], [wired UART1 loopback] and [font loading].
  The [IOX checks] cover the expander loopback and SPI headers.
- **Sound and video cards.** The [RomWBW board runs] skipped expansion
  jumper checks, `TUNE` in timer mode and `VGMPLAY` with `hbios_tmr`.
  Record the cards, jumper settings and playback results when available.
- **TMS9918A multicolor mode.** The [host test] checked all 768 entries.
  To verify the table on a physical VDP, use a temporary build with
  `tms_init(TMS_MULTICOLOR)` in [z80ctrl.c]. At `base 0`, run
  `tmsdump 3800 3aff`. Expect six groups of four identical 32-byte rows.
  The first group repeats `00`–`1f` and the last repeats `a0`–`bf`.
  Restore the stock firmware afterwards.

### Clock and bus timing

The [firmware review] accepted the host timer and I/O tests without
physical timing measurements. On a Rev 6 with a 20 MHz AVR, note the
current divider, set `clkdiv 10` and check for a 2 MHz Z80 clock during
execution. With a scope or logic analyzer, probe `/BUSREQ`, `/BUSACK`
and the memory strobes shown on the [Rev 6 schematic]. During a monitor
memory operation, the Z80 should release the bus before the AVR asserts
a memory strobe. Restore the original divider.

### Disassembler and file service measurements

The [decoder comparison] counted stack bytes through entry to `printf_P`.
Measure peak stack use and elapsed time on the board for a fixed listing.
Record the address range, input bytes, baud rate and output destination.
The [mapped file service] also stages a record on the AVR stack. Measure
peak use during a [mapped PIP copy], including the final close. Use the
[stack measurement method] and keep the card and clock fixed.

### Measure peak stack use during ZMODEM reception

The [ZMODEM receiver] keeps two 1 KiB windows on the AVR stack. Neither
shows up in the build's static SRAM total. How much room is left when
FatFs writes one window to the card while the UART interrupt fills the
other?

1. On a diagnostic build, mark unused SRAM at the idle monitor prompt
   and check the stack high-water mark after each run. Keep the active
   stack and heap intact. Account for heap growth and the measurement
   code itself. Report results after the transfer so UART0 stays quiet.
2. Use a disposable card and [set up Minicom] at 115200 baud with
   `sz -vv -b -w 1024` and flow control off. Measure the idle prompt, a
   normal upload and a canceled upload separately. Use a 65,539-byte
   binary containing all 256 byte values and a fresh name for each
   upload. Confirm that both windows fill and that the UART interrupt
   runs during an SD write.
3. Record peak stack use and the smallest observed gap between the stack
   and heap in bytes for each case. Compare the completed upload byte
   for byte with the original. Verify that cancellation leaves no partial
   file and that the prompt returns after both transfers.

## IOX hardware validation

The [z80ctrl port reference](../../reference/dma-and-byte-io.md#z80ctrl-selectors)
covers the RTC at `00h–0Ah`, timer at `10h–14h` and GPIO at `20h–26h`.
[SPI DMA](../../reference/dma-and-byte-io.md#iox-spi-transfer-0x26) selects
the chip and header for each transaction. The onboard MCP23S17 at address 0
stays private. The [upgrade notes](../../reference/dma-and-byte-io.md#upgrading-iox-programs)
cover retired DMA commands and the new GPIO layout. Use disposable media
and follow [Hardware Validation].

- Check discovery and [A0–A1 loopback](../../guides/native-programming.md#accessing-the-io-expander)
  from the installed card. Check direction, output preload and pull-ups
  at addresses 1, 2, 4 and 7. Confirm an invalid selection after a valid
  one leaves the pins alone. At addresses 2 and 4, verify that SPI DMA
  returns `RANGE` and leaves the header selects inactive.
- With the peripherals disconnected, follow the
  [select checks](../../hardware/io-expander.md#reserve-populated-spi-headers)
  for both J11 positions where the backplane supports D15 reset.
  Capture power-up and an AVR reset mid-transfer. With J11 tied to VCC,
  check how long a retained low GPB output can select a header.
  Verify selects stay inactive through SD and RTC traffic.
- Check [one MCP3008 exchange](../hardware-validation.md#check-one-spi-transaction)
  with timer interrupts enabled. Verify slow and fast clocks with a logic
  analyzer using a device rated for the selected clock. Include a fast
  request after a failed SD initialization.
- Check [RTC port access](../../reference/dma-and-byte-io.md#rtc-port-access)
  with each RTC driver and verify the timer works without an RTC.

The [driver](../../../firmware/lib/iox/mcp23s17.c) writes zero to physical
`05h` before any read. This clears BANK in bank 1 and disables GPINTENB
in bank 0. After enabling hardware addressing through addresses 0 and 4,
it raises the reserved latches before configuring the remaining pins.

- [MCP23S17 register maps and IOCON, Table 3-1 and section 3.5.6](https://ww1.microchip.com/downloads/aemDocuments/documents/APID/ProductDocuments/DataSheets/MCP23017-Data-Sheet-DS20001952.pdf)
- [Rev A addressing erratum for A2 high](https://ww1.microchip.com/downloads/en/DeviceDoc/80311a.pdf)

## Four-window mapper

The Rev 6 debugger stopped at the first opcode on the stock mapper.
The host models only that mapper. The `BANK_BASE` sources compiled with
AVR GCC, but the firmware has to take the bus after reset to set the
banks on a [four-window module]. Check whether that handoff clocks the
Z80 past the first instruction.

1. Build Rev 6 with `BANK_PORT` omitted and `BANK_BASE` set to the first
   mapper port (`0x78` for ports 78h–7Ch). Record the build and port.
2. Note the current base. Select a 64 KiB window of scratch RAM with
   `base`. Write two NOPs and a HALT with `poke 0 00 00 76` and verify
   the bytes with `dump 0 2`.
3. Clear address breakpoints and watches with `break off` and `watch off`.
   Set `break opfetch` and `watch opfetch 0 2`. Run `debug 0`, then `step`.
   Expect stops at 0000h and 0001h. A first stop at 0001h means the
   debugger missed the first NOP. Record both stops and the disassembly,
   including any mismatch with the bytes in RAM.
4. Clear the test breakpoint and watch and restore the original base.

The [alternate RomWBW ROM] also needs a run on this module. Use the
`MM_Z2` build with matching AVR settings and a disposable copy of the
disk image. Record the device list, disk number and boot results for
CP/M 2.2 and banked CP/M 3.

## Optional Rev 6 debugger traces

The [serial tests](complete/builds-tests-and-documentation/interactive-host-console-and-debugger.md#rev-6-serial-tests)
confirmed the bus sample and the first opcode breakpoint on the stock
mapper. No pending firmware change depends on these captures. If either
result becomes intermittent, use a logic analyzer and record the
firmware revision, mapper and clock divider.

- **Incorrect address or control signals.** Capture the expander setup
  and the SPI read for `bus` after `poke abcd 41` in scratch RAM at base
  zero. Check that the AVR sets BANK=0 and SEQOP=1. The paired read
  should return ABh from GPIOB first, then the control bits from GPIOA.
- **Missed first instruction.** During the [indexed CB check], trace
  CLK, /RESET, /BUSRQ, /BUSACK, /M1, /MREQ, /RD and the address lines.
  With CLK initially high and again with CLK initially low, check for
  three complete clocks while /RESET is low. After reset, the first
  opcode fetch at 0000h should begin before the AVR asserts /BUSRQ.
  On the 512 KiB companion board, repeat at base 20000h. Capture the
  bank select outputs to distinguish physical banks at the same Z80
  address. Compare with the [banked launch] and restore base zero.

## RomWBW halt-key exits

Two Rev 6 launches returned to the monitor during the boot banner while
the host was still waiting for the menu. The [serial logs] cover UART0
only. Injecting the halt byte on UART1 reproduced the exit on the host,
and restricting the halt key to UART0 fixed that case. What triggered
the two exits on the board is still unknown.

1. Use disposable media as described in [Hardware Validation]. Record
   the output of `assign`, `attach` and `break key`. The original run
   used Ctrl+Y. The current default is Ctrl+]. Enable `watch halt on`
   and `watch reset on` after each AVR reset so a HALT or RESET signal
   can be distinguished from a key stop.
2. Capture UART0 RX/TX, UART1 RX and DTR together. Send the configured
   halt byte on each input separately. Only UART0 should stop the Z80.
   Then repeat the boots without sending a halt byte. Keep
   separate counts for direct relaunches, DTR resets and power cycles.
3. If a launch returns to the monitor unexpectedly, save the trace and
   identify what last set the halt latch. For a UART receive interrupt,
   record the channel and status before the handler reads UDR. If the
   exits don't recur, report the trial counts and leave the cause unknown.

The separate [silent boot failure] was fixed by selecting the starting
RAM bank before the first opcode fetch. All 28 launches with the fix
reached the menu, including seven after CP/M 3.

## Two proposed build options

If the directory buffer option is revisited, compare it with stock on
the same board, card and clock using the [reduced build checks].
Neither proposal is a
[supported switch](../../guides/firmware-installation.md#select-firmware-features).

- **`FEAT_BDOS_FAT_FULL_DIRECTORY` (default on).** The [standalone
  prototype](complete/firmware/firmware-feature-flags.md#cpm-options) saved 130 bytes
  of static SRAM by moving a 128-byte result to the stack. Check peak
  stack use, Search Next, extent limits and whether ZXD can still read
  modification stamps before offering the reduced mode.
- **`DEBUG_BENCHMARK` (dropped).** The [diagnostic build](../hardware-validation.md#time-bus-operations)
  uses the existing `BENCHMARK` option. It replaces the obsolete timer
  calls and uses fixed batch sizes for comparisons.

[runner tests]: ../../../firmware/test/test_board.py
[board runner]: ../hardware-validation.md#run-the-checks
[Rev 6 run]: complete/builds-tests-and-documentation/automated-rev6-validation.md#outcome-and-limitations
[installation review]: complete/builds-tests-and-documentation/documentation-overhaul.md#hardware-and-installation
[first-time installation procedure]: ../../guides/firmware-installation.md#first-time-bootloader-programming
[battery retention]: ../hardware-validation.md#rtc-battery-retention
[wired UART1 loopback]: ../hardware-validation.md#uart1-loopback
[font loading]: ../hardware-validation.md#video
[mapped PIP copy]: ../hardware-validation.md#time-a-cpm-file-copy
[IOX checks]: #iox-hardware-validation
[RomWBW board runs]: complete/guest-software-and-storage/romwbw-cpnet.md#earlier-rev-6-and-emulator-runs
[host test]: ../../../firmware/test/tms_multicolor_mock_test.c
[z80ctrl.c]: ../../../firmware/src/z80ctrl.c
[firmware review]: complete/firmware/firmware-code-review.md#rev-6-hardware-checklist
[Rev 6 schematic]: ../../../hardware/rev6/z80ctrl_schematic_REV6.pdf
[decoder comparison]: complete/firmware/disassembler-size.md#memory-reads-and-stack-use
[mapped file service]: complete/guest-software-and-storage/romwbw-fat-drives.md#rev-6-and-z80-size
[stack measurement method]: #measure-peak-stack-use-during-zmodem-reception
[ZMODEM receiver]: ../../../firmware/lib/util/zmodem.c
[set up Minicom]: ../../guides/monitor.md#send-from-minicom-with-zmodem
[four-window module]: ../romwbw-port.md#boot-and-bank-switching
[alternate RomWBW ROM]: ../romwbw-port.md#alternate-rom-for-the-four-window-module
[indexed CB check]: complete/builds-tests-and-documentation/interactive-host-console-and-debugger.md#indexed-cb-stepping
[banked launch]: complete/builds-tests-and-documentation/interactive-host-console-and-debugger.md#bank-selection-at-reset
[reduced build checks]: ../hardware-validation.md#reduced-feature-builds
[serial logs]: complete/firmware/romwbw-boot-hang.md#evidence-to-preserve
[Hardware Validation]: ../hardware-validation.md
[silent boot failure]: complete/firmware/romwbw-boot-hang.md#first-opcode-fetch
