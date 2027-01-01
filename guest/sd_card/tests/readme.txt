/TESTS/ - Board and firmware test programs
==========================================

Automated and interactive verification programs run from the z80ctrl
monitor prompt. See the guest test suites guide before running write
checks (use disposable media and shares).

Quick start
-----------
At the monitor prompt, check that a CP/M program can call the ZSDOS
runtime on the card.

  /TESTS/CPMTEST.COM

You should see "CP/M BDOS is ready." and the monitor prompt again.
If the program fails to load, use "dir /ZSDOS.BIN" to check that the
runtime is in the root directory.

The other programs check BDOS, DMA/control interface, ACIA, CP/NET, and
disk controllers; use disposable media before running write checks.

Files
-----
ACIATEST.PRG  Checks ACIA0/ACIA1 status, init, and optional UART1 loopback.
BDOSTEST.COM  Verifies FAT-backed BDOS calls via CALL 0005h.
CPMTEST.COM   Minimal CP/M loader smoke test (prints "CP/M BDOS is ready.").
CPNTEST.PRG   Verifies CP/NET exported-drive DMA service.
DSKTEST.PRG   Checks Altair 88-DISK controller status and optional writes.
README.TXT    This file.
Z8CTEST.PRG   Exercises DMA, control interface, RTC, timer, FAT, and HDSK.

More information
----------------
Guest test suites guide:
  https://jblang.github.io/z80ctrl/docs/developer/guest-tests.html
