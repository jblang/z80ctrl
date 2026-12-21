# SIMH clock and interrupt signals

**Open · 2026-12-21.** Capture the Z80 clock and interrupt acknowledge
cycles on Rev 6. [Loop timings and IM 1/IM 2 probes](../complete/firmware/simh-pseudo-device.md#verification)
passed on the board. Those checks do not measure the electrical signals.

1. Use a logic analyzer with the [SIMH hardware checks](../../hardware-validation.md#simh-pseudo-device).
   Record the board revision, firmware, AVR frequency and initial divider.
   Verify 2, 4 and 10 MHz on the clock pin and restoration of the monitor
   divider on exit.
2. Capture /INT, /M1, /IORQ, /WAIT and the data bus for periodic and
   software requests. Correlate the captures with the [interrupt probes](../../../../firmware/test/rev6/simh.py).
   Verify FFh for the periodic request and the requested byte for each
   software interrupt. Check that the AVR releases the bus before the
   next cycle and keeps ordinary port accesses separate from acknowledge.
3. Record the traces and any limits observed with simultaneous requests,
   DI/EI, HALT wakeup and bank changes.
