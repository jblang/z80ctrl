# Unexpected halt-key exits during RomWBW boot

Two Rev 6 launches returned to the monitor during the boot banner while
the host was still waiting for the menu. The [serial logs] cover UART0
only. Injecting the halt byte on UART1 reproduced the exit on the host,
and restricting the halt key to UART0 fixed that case. What triggered
the two exits on the board is still unknown.

## Next Rev 6 capture

1. On [disposable media], record the output of `assign`, `attach` and
   `break key`. The original run used Ctrl+Y. The current default is
   Ctrl+]. Enable `watch halt on` and `watch reset on` after each AVR reset
   so a HALT or RESET signal can be distinguished from a key stop.
2. Capture UART0 RX/TX, UART1 RX and DTR together. Send the configured
   halt byte on each input separately, then repeat the boots. Keep
   separate counts for direct relaunches, DTR resets and power cycles.
3. If a launch returns to the monitor unexpectedly, save the trace and
   identify what last set the halt latch. For a UART receive interrupt,
   record the channel and status before the handler reads UDR.

The separate [silent boot failure] was fixed by selecting the starting
RAM bank before the first opcode fetch. All 28 launches with the fix
reached the menu, including seven after CP/M 3.

[serial logs]: complete/romwbw-boot-hang.md#evidence-to-preserve
[disposable media]: ../hardware-validation.md
[silent boot failure]: complete/romwbw-boot-hang.md#first-opcode-fetch
