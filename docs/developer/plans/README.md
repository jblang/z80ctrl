# Open plans

This index is for anyone looking for work in progress and its next step.
To start, update or finish a plan, follow the [plan guide](../plan-guide.md).
See [completed plans](complete/README.md) for earlier implementations,
measurements and test results.

The [automated Rev 6 checks](complete/builds-tests-and-documentation/automated-rev6-validation.md#rev-6-results)
include stock copy times for both CP/NET requesters. Use the same board,
clock and disposable card to compare builds. Repeat the stock measurements
before changing FatFs, feature switches or compiler settings.

## Loose ends

`loose-ends/` holds independent checks and follow-ups from completed work,
with one file per item. Most need hardware or an operating system
that wasn't available for the original work.

| Follow-up | Next step |
| --- | --- |
| [Windows host checks](loose-ends/windows-host-checks.md) | Run the full `host-win` suites, the live interactive console check and the CP/M 3 disk builder on a Windows machine. |
| [IOX hardware validation](loose-ends/iox-hardware-validation.md) | With an expander and a logic analyzer, check header selects through reset with peripherals disconnected. Then test GPIO, reserved pin states, an MCP3008 ADC and both RTC drivers. |
| [USBasp bootloader](loose-ends/usbasp-bootloader.md) | Verify first-time USBasp bootloader programming on a blank ATmega1284P and upload the monitor over UART0. |
| [Four-window mapper](loose-ends/four-window-mapper.md) | With a four-window memory module fitted, verify `mem_detect()` reports `512K ROM/RAM (banked)`, `debug 0` stops on the first opcode after reset, and the `MM_Z2` alternate RomWBW ROM boots. |
| [NMOS Z80 debugger timing](loose-ends/nmos-debugger-timing.md) | With a physical NMOS Z80 fitted on Rev 6, verify `FEAT_DEBUG_SLOW_CPU=1` (`200 ns` high / `250 ns` settle) misses no `/RD` or `/WR` edges. |
| [HDSK without FEh](loose-ends/hdsk-without-feh.md) | Verify a CP/M 2.2 hard disk copy, floppy access and 512-byte HDSK transfers on Rev 6 with `FEAT_SIMH_PSEUDO=0`. |
| [SIMH clock and interrupt signals](loose-ends/simh-signals.md) | With a logic analyzer, measure Z80 clock rates and capture interrupt acknowledge cycles on Rev 6. |
| [SIMH peak stack use](loose-ends/simh-stack.md) | With instrumented firmware and disposable media, measure peak stack use during file attachment and 128-byte hard disk writes. |
| [SIMH writes to a full card](loose-ends/simh-full-card.md) | Fill a disposable card on Rev 6 and check that a file export fails without hanging the guest or damaging other files. |
| [Slow RomWBW slice 0 copies](loose-ends/romwbw-slice-0-copies.md) | Repeat the smoke test five times on current firmware with the same card and compare the copy times. |
| [Assembly illustrations](loose-ends/assembly-illustrations.md) | Export one top-down picture of the Rev 6 SD breakout step from KiCad and review it before making the rest. |

## Firmware features

| Plan | Next step |
| --- | --- |
| [Control interface](firmware-features/control-interface.md) | Verify the locally tested package from a clean checkout. RomWBW `a415768` is published. |
| [Memory-wait debugging](firmware-features/mwait-debugging.md) | Capture Rev 6 MWAIT handoff traces first, then gate shared `mwait` support on `FEAT_MWAIT` (enabled on Rev 6, evaluated for external-clock Rev 4, off on Rev 3) with one compiled hardware/clock path per build. |

## Hardware designs

| Plan | Next step |
| --- | --- |
| [Front panel](hardware-designs/front-panel-proposal.md) | Resolve the R/D switch and serial LED layout, then count the available IOX pins. The STEP prototype needs the expander. |
| [Next-generation board](hardware-designs/nextgen-design.md) | When an AVR128DB64 board is available, check the PCB and WAIT logic. The driver tests run on the host and the breadboard target remains disabled. |
