# Loose ends

**Open · 2026-12-16.** Start with the indexed CB check on a stock Rev 6.
If you have a logic analyzer, capture both UARTs during the same session.

## Original plan

At `e2bfc10` the [decoder review](complete/disassembler-review.md),
[RomWBW reset fix](complete/romwbw-boot-hang.md) and
[build options](complete/firmware-feature-flags.md) each had independent
follow-ups. Record the revision and result of each check here. Keep the
[stock and reduced builds](guest-service-board-tests.md#compare-stock-and-reduced-builds-on-rev-6)
together so they use the same card, clock and guests.

## Indexed CB stepping

The [simulated debugger](complete/disassembler-size.md#verification) reached
the next NOP in all 131,072 cases. On Rev 6, follow the
[indexed CB procedure](../hardware-validation.md#check-indexed-cb-stepping-on-rev-6)
in scratch RAM. Save the opcode watch output. The first stop should show
`bit 0, (ix+5)` at 0000h and one step should stop at `nop` at 0004h.
The [compiler comparison](firmware-optimization.md#avr-compiler-and-linker-settings)
covers the separate size question.

## RomWBW halt-key exits

Two Rev 6 launches returned to the monitor during the boot banner while
the host was still waiting for the menu. The [serial logs] cover UART0
only. Injecting the halt byte on UART1 reproduced the exit on the host,
and restricting the halt key to UART0 fixed that case. What triggered
the two exits on the board is still unknown.

1. On [disposable media], record the output of `assign`, `attach` and
   `break key`. The original run used Ctrl+Y. The current default is
   Ctrl+]. Enable `watch halt on` and `watch reset on` after each AVR reset
   so a HALT or RESET signal can be distinguished from a key stop.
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

After the board comparison, decide whether to pursue either option.
Record the reason for keeping or dropping each one. Neither is a
[supported switch](../../guides/firmware-installation.md#select-firmware-features).

- **`FEAT_BDOS_FAT_FULL_DIRECTORY` (default on).** The [standalone
  prototype](complete/firmware-feature-flags.md#cpm-options) saved 130 bytes
  of static SRAM by moving a 128-byte result to the stack. Check peak
  stack use, Search Next, extent limits and whether ZXD can still read
  modification stamps before offering the reduced mode.
- **`DEBUG_BENCHMARK` (default off).** The legacy
  [`BENCHMARK` command](../../../firmware/src/benchmark.c) still calls the
  retired timer API and fails to build when enabled. It would need a
  timer update and a check of its readings on the board.

[serial logs]: complete/romwbw-boot-hang.md#evidence-to-preserve
[disposable media]: ../hardware-validation.md
[silent boot failure]: complete/romwbw-boot-hang.md#first-opcode-fetch
