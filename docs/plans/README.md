# Open plans

Suggested order after reviewing `828a0df` on 2026-12-12. Group the first
three checks into one Rev 6 session so the board, clock and disposable
card stay the same. Collect
the file-copy baseline before changing FatFs or compiler settings.

| Order | Plan | Status and next step |
| ---: | --- | --- |
| 1 | [Disassembler](../guides/disassembler.md#check-indexed-cb-stepping-on-rev-6) | Decoder and host review complete. Check stepping and opcode watches after indexed CB instructions on Rev 6. Recheck the [earlier disassembler gains](../reference/disassembler-size.md) by comparing the old and new decoders with `-mcall-prologues` and linker relaxation both enabled, then both disabled. |
| 2 | [RomWBW boot](romwbw-boot-hang.md#next-rev-6-capture) | Early bank selection fixed the silent launch. Capture both UARTs and DTR during repeated boots to investigate the separate unsolicited halt-key exits. |
| 3 | [Guest service board tests](guest-service-board-tests.md#where-to-resume) | Both requesters passed copy tests on the earlier disk. Repeat the debugger check and fill the gaps in persistence, timing and peripheral coverage on the current build. |
| 4 | [FatFs upgrade](fatfs-upgrade.md) | The tree still uses R0.15 patch 1. Identify local changes and extend the retry and timestamp tests before importing R0.16 and its patches in isolation. |
| 5 | [Feature flags](firmware-feature-flags.md) | Compare stock and reduced builds on the same workload. Measure stack use and throughput before deciding on more flags or compiler changes. [Review large local buffers](firmware-feature-flags.md#review-large-local-buffers-on-rev-6) for further flash savings. |
| 6 | [Interactive host console](guest-service-integration-testing.md) | Automated integration is in place. Try live keyboard input and terminal recovery on a disposable image while preserving unattended test limits. |
| 7 | [MWAIT debugger](mwait-debugging.md) | Verify the existing debugger first. Scope memory waits and bus handoffs on Rev 6 with the onboard clock before adding monitor controls or external clock support. |
| 8 | [System port pair](system-port-pair.md) | Deferred. Identify a workload that needs port 07h freed before changing discovery and every bundled DMA client. |
| 9 | [IOX hardware](iox-interface.md) | Deferred until the expander is available. Verify select levels through reset with devices disconnected, then exercise GPIO, SPI and both RTC drivers. |
| 10 | [Front panel](front-panel-proposal.md) | Reconcile the controls with the layout and budget IOX pins. Save the input and STEP prototype for when the expander is available. |

The console work can proceed without a board. A failure
in a hardware check need only hold up work that depends on that result.
