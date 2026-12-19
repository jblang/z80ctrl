# Open plans

See [how to keep a plan](#how-to-keep-a-plan) when starting or resuming work.
See [completed plans](complete/README.md) for earlier implementations,
measurements and test results.

The [automated Rev 6 checks](complete/builds-tests-and-documentation/automated-rev6-validation.md#rev-6-results)
include stock copy times for both CP/NET requesters. Use the same board,
clock and disposable card to compare builds. Repeat the stock measurements
before changing FatFs, feature switches or compiler settings.

## Loose ends

`loose-ends/` holds independent checks and follow-ups from completed work,
with one file per item.

| Follow-up | Next step |
| --- | --- |
| [Windows host checks](loose-ends/windows-host-checks.md) | Run the full `host-win` suites and live interactive console check on a Windows machine. |
| [IOX hardware validation](loose-ends/iox-hardware-validation.md) | With an expander, check header selects through reset with peripherals disconnected. Then test GPIO, SPI and both RTC drivers. |
| [USBasp bootloader](loose-ends/usbasp-bootloader.md) | Verify first-time USBasp bootloader programming on a blank ATmega1284P and upload the monitor over UART0. |
| [Four-window mapper](loose-ends/four-window-mapper.md) | Verify that a `BANK_BASE` build stops on the first opcode after reset and test the `MM_Z2` alternate RomWBW ROM. |

## Firmware optimization

[IORQ and bus transfers](firmware-optimization/iorq-optimization.md) and
[Disk I/O optimization](firmware-optimization/disk-io-optimization.md) are
reopened for follow-ups alongside debugger, code size and compiler flags. All
plans share the
[same priorities, effort estimates and test procedure](firmware-optimization/firmware-optimization.md).
Each links to its measurements and the
[shared run log](firmware-optimization/firmware-optimization.md#supporting-evidence).

| Plan | Next step |
| --- | --- |
| [IORQ and bus transfers](firmware-optimization/iorq-optimization.md) | Replace reconfigurable soft ports with fixed I/O port dispatch, then evaluate `GPIOR0` poll/DMA bit flags and `iorq_last_data` after Order 1's completed core trials. |
| [Disk I/O optimization](firmware-optimization/disk-io-optimization.md) | Ranks 1–6 landed (`7c3f622`–`e469503`). Follow-up: add `zero` command, enforce exact standard sizes in `mount`, replace per-block `f_sync()` with `CTRL_SYNC` on RomWBW writes, call `diskimg_sync_all()` on monitor return, and trim the double walk in `cpmfs.c:op_open()` plus redundant `f_sync()` in `op_file_size()`. |
| [Debugger optimization](firmware-optimization/debugger-optimization.md) | Maximize Z80 speed on unmatched `debug` cycles after bus and file work by skipping unnecessary `bus_status()` SPI snapshots, extracting cold watch/break output and tightening the T-state clock loop. |
| [Code size optimization](firmware-optimization/code-size-optimization.md) | Use the linked module ranking to target CP/M file handling, BDOS and monitor commands. |
| [AVR compiler and linker flags](firmware-optimization/avr-compiler-flags.md) | Keep the selected settings through code trials. Repeat the screen at the end and recheck inlining if flags change. |

## Firmware features

| Plan | Next step |
| --- | --- |
| [SIMH pseudo-device](firmware-features/simh-pseudo-device.md) | Add an optional `simh` device gated by a compile-time flag (`FEAT_SIMH=0` by default, fixed port FEh) and protect physical UART routes. Test a CP/M 2.2 round trip using `R.COM` and `W.COM`. |
| [System port pair](firmware-features/system-port-pair.md) | Choose the selector encoding and discovery rule for port 05h, then update firmware dispatch, bundled guests and RomWBW together. |
| [Memory-wait debugging](firmware-features/mwait-debugging.md) | Capture Rev 6 MWAIT handoff traces first, then gate shared `mwait` support on `FEAT_MWAIT` (enabled on Rev 6, evaluated for external-clock Rev 4, off on Rev 3) with one compiled hardware/clock path per build. |

## Hardware designs

| Plan | Next step |
| --- | --- |
| [Front panel](hardware-designs/front-panel-proposal.md) | Resolve the R/D switch and serial LED layout, then count the available IOX pins. The STEP prototype needs the expander. |
| [Next-generation board](hardware-designs/nextgen-design.md) | When an AVR128DB64 board is available, check the PCB and WAIT logic. The driver tests run on the host and the breadboard target remains disabled. |

## How to keep a plan

Routine changes need no plan. For an existing plan, pick up where it left
off. If the work warrants a new plan and the user hasn't requested one,
[suggest a planning session](../agent-workflow.md#decide-whether-to-plan)
and get agreement before creating the file.

Keep the proposal, progress and outcome in one Markdown file. Give each
milestone an acceptance check and put current status above detailed evidence.

### Start

1. Look in both indexes for related work. Resume the open plan for the
   same goal. For a new goal, choose a descriptive filename unique
   across both indexes, such as `iox-hardware-validation.md`. Put it in
   the directory for its category (`loose-ends/`, `firmware-optimization/`,
   `firmware-features/` or `hardware-designs/`), and keep any supporting
   data in a folder beside it. Use `loose-ends/` for independent checks
   and follow-ups from completed work, with one file per item. Link
   related work without reopening a completed plan.
2. Start with a dated status and the next concrete action. Under
   **Original plan**, describe the problem, the observable result the
   reader or application needs, the scope and any important exclusions.
   Record the starting revision and relevant local changes.
3. List the steps and how to tell when each has worked. Identify any
   required equipment, inputs or baseline measurements. The
   [SIMH plan](firmware-features/simh-pseudo-device.md#first-milestone--rcom-and-wcom)
   starts with a file round trip that can be verified independently.
4. Add a link and next action under its category in this index and in
   **Development → Plans → Open plans** in the [sidebar](../../mkdocs.yml).

### Update as you work

- Refresh the status and next action after each milestone and before
  handing off. If blocked or deferred, say what would let work resume.
  Update this index when the next action changes.
- Keep the original goal and acceptance criteria visible. Record changes
  of direction and why. Mark steps done, replaced or dropped as decisions
  are made. Explain rejected approaches when the evidence could save
  someone from repeating an experiment.
- Record what you tested, on which revision and with what result. Distinguish
  host, packaged and board results. Identify failures, skips and untested
  assumptions. Summarize evidence in the plan so a fresh checkout is useful
  even if local logs are gone. The [guest board results](complete/builds-tests-and-documentation/guest-service-board-tests.md#outcome)
  distinguish manual tests from later automated runs.
- Keep reusable instructions in the appropriate guide or reference. Link
  to them from the plan. Keep task-specific decisions and measurements here.

### Finish and archive

1. Compare the result with the original acceptance criteria. Keep the plan
   open if a required check is blocked or failing. Record independent
   follow-ups in the outcome and give each remaining check its own file
   under `loose-ends/`. Link any agreed follow-up
   plans, as the [host test harness](complete/builds-tests-and-documentation/test-harness.md#outcome)
   did for the interactive console and board checks.
2. Replace the status with **Complete**, the date and a brief result. Add
   a final outcome covering what changed, deviations, checks and limitations.
   Account for every unfinished item, including any historical checkboxes.
   Cite implementation commits when available. The [Doxygen closeout](complete/builds-tests-and-documentation/doxygen.md#closeout)
   records both successful checks and unavailable tools.
3. Choose the matching category in the [completed index](complete/README.md).
   Check the destination for existing files, then move the plan and
   its supporting data to that category under `complete/`. Keep the
   filename. Remove all open entries, add a one-line result to the
   completed index and move the sidebar entry to the same category
   under **Completed plans**.
4. Fix relative links inside the moved file and links to its old path
   or supporting data. Check both indexes and the sidebar, then run
   `python3 docs/check_links.py` from the repository root.
