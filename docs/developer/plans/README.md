# Open plans

This index is for anyone looking for work in progress and its next step. To
start, update or finish a plan, follow the [plan guide]. Finished work is under
[completed plans].

Use the same board, clock and disposable card to compare builds, and repeat the
stock measurements before changing FatFs, feature switches or compiler
settings. The [automated Rev 6 checks] have the original copy times.

## Builds, tests and documentation

[Repository review and action plan](builds-tests-and-documentation/repository-review.md)
— Tag and publish the RomWBW revisions that `master` has pinned, once
authorized. Then fix the [18 firmware and RomWBW bugs](builds-tests-and-documentation/repository-review.md#firmware-and-romwbw-bugs)
in the plan's [work order](builds-tests-and-documentation/repository-review.md#work-order),
starting with directory moves, memory commands and scripts. Repair the test
and CI gaps and correct the user guides before packaging a release candidate.

Independent checks consolidated by hardware setup and ranked by importance
versus effort (1 = highest).

| Priority / Plan | Hardware / effort | Next step |
| --- | --- | --- |
| 1. [Alternate hardware checks](builds-tests-and-documentation/alternate-hardware-checks.md) | J4 `00-3F`, IOX, VDP/PSG, 4-window/64K RAM, NMOS Z80, USBasp (High / Med) | Batch by swap: J4 narrow range, IOX/ADC/RTCs, VDP/PSG, `MM_Z2`/64K RAM, `FEAT_DEBUG_SLOW_CPU=1`, `classic-bootloader`. |
| 2. [Windows host checks](builds-tests-and-documentation/windows-host-checks.md) | Windows PC, no boards (Med / Low) | Re-run `native.yml` on `windows-latest`; verify local `host-win` builds, `review.py`, interactive console and CP/M 3 builder. |

## Firmware features

| Plan | Next step |
| --- | --- |
| [Memory-wait debugging](firmware-features/mwait-debugging.md) | Capture bus handoffs with memory waits on Rev 6 before adding the `mwait` command. |
| [Monitor enhancements](firmware-features/monitor-enhancements.md) | Implement Milestone 4: `attrib`, `chmod` stub, `touch`, `copy`/`cp`, typed `del`/`rm` vs. `rmdir`/`rd`, `df`, `sync`, and automatic SD recovery (Milestones 1–3 done on `monitor-enhancements`). |

## Guest software and storage

| Plan | Next step |
| --- | --- |
| [SD card software distribution](guest-software-and-storage/sd-card-distribution.md) | Run Rev 6 hardware spot-checks on a disposable SD card, then confirm `native.yml` passes after pushing. |

## Hardware designs

| Plan | Next step |
| --- | --- |
| [Front panel](hardware-designs/front-panel-proposal.md) | Settle the R/D control and serial LEDs, then count the expander pins. |
| [KiCad updates and illustrations](hardware-designs/kicad-updates.md) | Upgrade all seven `hardware/` boards to latest KiCad, vendor local libraries/3D models, and export assembly illustrations. |
| [Next-generation board](hardware-designs/nextgen-design.md) | When an AVR128DB64 board is available, check the PCB and WAIT logic. |

[automated Rev 6 checks]: complete/builds-tests-and-documentation/automated-rev6-validation.md#rev-6-results
[completed plans]: complete/README.md
[plan guide]: ../plan-guide.md
