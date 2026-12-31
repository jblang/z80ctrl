# SIMH clock signals

**Open · 2026-12-26.** Capture the Z80 clock pin on Rev 6. SIMH periodic and
software interrupt commands (`15h–18h`, `21h`) were removed in the Revision 2
cleanup, so only CPU speed control remains in scope. The [loop timings] passed
on the board, but they don't measure the clock pin directly.

1. Connect a logic analyzer and follow the [SIMH hardware checks]. Record the
   board revision, firmware, AVR frequency and initial clock divider. Check 2,
   4 and 10 MHz on the clock pin and that the divider is restored on exit.

[loop timings]: ../complete/firmware/simh-pseudo-device.md#verification
[SIMH hardware checks]: ../../hardware-validation.md#simh-pseudo-device
