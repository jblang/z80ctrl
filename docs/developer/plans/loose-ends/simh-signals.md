# SIMH clock and interrupt signals

**Open · 2026-12-21.** Capture the Z80 clock and interrupt acknowledge cycles
on Rev 6. The [loop timings and interrupt probes] passed on the board, but they
don't measure the signals.

1. Connect a logic analyzer and follow the [SIMH hardware checks]. Record the
   board revision, firmware, AVR frequency and initial clock divider. Check 2,
   4 and 10 MHz on the clock pin and that the divider is restored on exit.
2. Capture /INT, /M1, /IORQ, /WAIT and the data bus for periodic and software
   requests, and match them with the [interrupt probes]. Expect FFh for the
   periodic request and the requested byte for each software interrupt. The AVR
   must release the bus before the next cycle and never treat an acknowledge as
   an ordinary port access.
3. Record the traces and any limits with simultaneous requests, DI and EI, HALT
   wakeup and bank changes.

[interrupt probes]: ../../../../firmware/test/rev6/simh.py
[loop timings and interrupt probes]: ../complete/firmware/simh-pseudo-device.md#verification
[SIMH hardware checks]: ../../hardware-validation.md#simh-pseudo-device
