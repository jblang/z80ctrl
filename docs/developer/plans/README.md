# Open plans

This index is for anyone looking for work in progress and its next step. To
start, update or finish a plan, follow the [plan guide]. Finished work is under
[completed plans].

Use the same board, clock and disposable card to compare builds, and repeat the
stock measurements before changing FatFs, feature switches or compiler
settings. The [automated Rev 6 checks] have the original copy times.

## Loose ends

These are independent checks and follow-ups from completed work, one per file.
Most need hardware or an operating system that wasn't available at the time.

| Follow-up | Next step |
| --- | --- |
| [Slow RomWBW slice 0 copies](loose-ends/romwbw-slice-0-copies.md) | Run the smoke test five times on current firmware with the same card and compare the copy times. |
| [Disable RomWBW RTCIO writes](loose-ends/romwbw-rtcio-disable.md) | Track RomWBW #745 for the preferred config flag, then guard the listed `RTCIO` accesses upstream and drop local workarounds. |
| [SIMH writes to a full card](loose-ends/simh-full-card.md) | Fill a disposable card and check that a failed export doesn't hang the guest or damage other files. |
| [SIMH peak stack use](loose-ends/simh-stack.md) | Measure free SRAM while attaching a file and during 128-byte hard disk writes. |
| [HDSK without FEh](loose-ends/hdsk-without-feh.md) | Build with `FEAT_SIMH_PSEUDO=0` and check a hard disk copy, floppy access and 512-byte transfers. |
| [SIMH clock signals](loose-ends/simh-signals.md) | Measure the Z80 clock pin at 2, 4 and 10 MHz with a logic analyzer. |
| [IOX hardware validation](loose-ends/iox-hardware-validation.md) | With an expander and a logic analyzer, check the header selects through reset before connecting peripherals. |
| [Four-window mapper](loose-ends/four-window-mapper.md) | With a four-window module, check the first `debug 0` stop and boot the alternate RomWBW ROM. |
| [NMOS Z80 debugger timing](loose-ends/nmos-debugger-timing.md) | With an NMOS Z80, check that `FEAT_DEBUG_SLOW_CPU=1` misses no read or write. |
| [USBasp bootloader](loose-ends/usbasp-bootloader.md) | Program the bootloader on a blank ATmega1284P and upload the monitor. |
| [Windows host checks](loose-ends/windows-host-checks.md) | On Windows, run the `host-win` suites, the interactive console and the CP/M 3 disk builder. |
| [Assembly illustrations](loose-ends/assembly-illustrations.md) | Export one picture of the Rev 6 SD breakout step from KiCad and review it before making the rest. |

## Firmware features

| Plan | Next step |
| --- | --- |
| [Control interface](firmware-features/control-interface.md) | Run the Revision 2 release checks (reproducible package, upgrade/rollback, Doxygen audit) and remaining equipment checks. |
| [Memory-wait debugging](firmware-features/mwait-debugging.md) | Capture bus handoffs with memory waits on Rev 6 before adding the `mwait` command. |

## Hardware designs

| Plan | Next step |
| --- | --- |
| [Front panel](hardware-designs/front-panel-proposal.md) | Settle the R/D control and serial LEDs, then count the expander pins. |
| [Next-generation board](hardware-designs/nextgen-design.md) | When an AVR128DB64 board is available, check the PCB and WAIT logic. |

[automated Rev 6 checks]: complete/builds-tests-and-documentation/automated-rev6-validation.md#rev-6-results
[completed plans]: complete/README.md
[plan guide]: ../plan-guide.md
