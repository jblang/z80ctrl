# Open plans

See [completed plans](complete/README.md) for earlier
implementations, measurements and test results.

The [next-generation board design](nextgen-design.md) describes the
AVR128DB64 board. Its PCB still needs testing on hardware.

The order below comes from the December 12 review of `828a0df`.
You can do the first three checks in one Rev 6 session with the same
board, clock and disposable card. Time the file copy then, while you
still have the original FatFs and compiler settings to compare against.

| Order | Plan | Status and next step |
| ---: | --- | --- |
| 1 | [Disassembler](../hardware-validation.md#check-indexed-cb-stepping-on-rev-6) | Decoder and host review complete. Check stepping and opcode watches after indexed CB instructions on Rev 6. See the [compiler comparison](firmware-optimization.md#avr-compiler-and-linker-settings) for the decoder size follow-up. |
| 2 | [RomWBW halt-key exits](romwbw-boot-hang.md) | Capture both UARTs and DTR during repeated boots to identify what triggered the unexpected returns to the monitor. |
| 3 | [Guest service board tests](guest-service-board-tests.md#where-to-resume) | Both requesters passed copy tests on the earlier disk. Repeat the debugger check and fill the gaps in persistence, timing and peripheral coverage on the current build. |
| 4 | [FatFs upgrade](fatfs-upgrade.md) | The tree still uses R0.15 patch 1. Identify local changes and extend the retry and timestamp tests before importing R0.16 and its patches in isolation. |
| 5 | [Firmware feature flags](firmware-feature-flags.md) | Repeat the stock and reduced builds on Rev 6 before deciding on additional switches. Earlier [size comparisons](firmware-feature-flags.md#rev-6-size) are recorded in the plan. |
| 6 | [Firmware optimization](firmware-optimization.md) | Measure peak stack use during ZMODEM reception on Rev 6. Review large local buffers and check how compiler settings affect flash and record I/O speed. |
| 7 | [Interactive host console](guest-service-integration-testing.md) | Automated integration is in place. Try live keyboard input and terminal recovery on a disposable image while preserving unattended test limits. |
| 8 | [MWAIT debugger](mwait-debugging.md) | Verify the existing debugger first. Scope memory waits and bus handoffs on Rev 6 with the onboard clock before adding monitor controls or external clock support. |
| 9 | [System port pair](system-port-pair.md) | Deferred. Identify a workload that needs port 07h freed before changing discovery and every bundled DMA client. |
| 10 | [IOX hardware](iox-interface.md) | Deferred until the expander is available. Verify select levels through reset with devices disconnected, then exercise GPIO, SPI and both RTC drivers. |
| 11 | [Front panel](front-panel-proposal.md) | Reconcile the controls with the layout and budget IOX pins. Save the input and STEP prototype for when the expander is available. |
| 12 | [SIMH pseudo-device](simh-pseudo-device.md) | Leave FEh unmapped by default. Use `attach 1 rw none` and `assign fe simh` to test a CP/M 2.2 round trip with `R.COM` and `W.COM`. Protect physical UART routes. Add simple commands next. Defer banking, interrupts and URL fetching. Revisit [HDSK](simh-pseudo-device.md#after-banking--optional-hdsk-port) after banking. |

The console work can proceed without a board. A failure
in a hardware check need only hold up work that depends on that result.
