# Open plans

See [how to keep a plan](#how-to-keep-a-plan) when starting or resuming work.
See [completed plans](complete/README.md) for earlier implementations,
measurements and test results.

The [automated Rev 6 checks](complete/automated-rev6-validation.md#rev-6-results)
include stock copy times for both CP/NET requesters. Use the same board,
clock and disposable card to compare builds. Repeat the stock measurements
before changing FatFs, feature switches or compiler settings.

## Next board session

| Plan | What to check |
| --- | --- |
| [Automated board checks](loose-ends.md#automated-board-checks) | Verify the runner's upload and return to UART0 on the next firmware update. Watch for a missing prompt after Z8CTEST. |
| [Guest service board tests](guest-service-board-tests.md#where-to-resume) | Check editor save and rename, standalone sequential reads and the available peripherals. Compare PIP times with the packet build and [reduced builds](guest-service-board-tests.md#compare-stock-and-reduced-builds-on-rev-6). |
| [Disk I/O optimization](disk-io-optimization.md#isolate-the-512-byte-guest-write) | After host rehearsal, measure 512-byte guest writes at both observed offsets. Verify promising changes with regular PIP copies in both directions on both RomWBW slices. |

Use the reduced-build results to decide whether to pursue the
[directory buffer option](loose-ends.md#two-proposed-build-options).

## Work you can start without a board

| Plan | Next step |
| --- | --- |
| [Loose ends](loose-ends.md#macos-and-windows) | Run the new tests on macOS and check the suite and live console on Windows. |

## Firmware optimization

Start with disk I/O. All five plans use the [same priorities and test
procedure](firmware-optimization.md). Each links to its measurements
and the [shared run log](firmware-optimization.md#supporting-evidence).

| Plan | Next step |
| --- | --- |
| [Disk I/O optimization](disk-io-optimization.md#isolate-the-512-byte-guest-write) | Add the isolated RomWBW block DMA benchmark, then investigate standalone BDOS on FAT, CP/NET and Altair. Keep fast seek maps at mount. |
| [IORQ and bus transfers](iorq-optimization.md) | Check bank writes and short memory transfers against the file workloads and normal execution. |
| [Debugger optimization](debugger-optimization.md) | Verify software breakpoint and step costs after file and bus work. Defer [MWAIT](debugger-optimization.md#mwait-proposal) until hardware traces are available. |
| [Code size optimization](code-size-optimization.md) | Use the linked module ranking to target CP/M file handling, BDOS and monitor commands. |
| [AVR compiler and linker flags](avr-compiler-flags.md) | Keep the selected settings through code trials. Repeat the screen at the end and recheck inlining if flags change. |

## Design proposals

| Plan | Next step |
| --- | --- |
| [Front panel](front-panel-proposal.md) | Resolve the R/D switch and serial LED layout, then count the available IOX pins. The STEP prototype needs the expander. |
| [SIMH pseudo-device](simh-pseudo-device.md) | Add an optional `simh` device. Leave FEh unassigned by default and protect physical UART routes. Test a CP/M 2.2 round trip using `R.COM` and `W.COM`. |

## Waiting for hardware or a workload

| Plan | When to resume |
| --- | --- |
| [Loose ends](loose-ends.md) | Choose the [Rev 6 follow-ups](loose-ends.md#rev-6-follow-ups-from-completed-plans) for the available equipment. With a [four-window mapper](loose-ends.md#four-window-mapper), check startup and stepping. With a logic analyzer, investigate the [RomWBW halt-key exits](loose-ends.md#romwbw-halt-key-exits). |
| [System port pair](system-port-pair.md) | When a program or device needs port 07h freed, weigh that need against changing discovery and every bundled DMA client. |
| [IOX hardware validation](iox-interface.md) | With an expander, check header selects through reset with peripherals disconnected. Then test GPIO, SPI and both RTC drivers. |
| [Next-generation board](nextgen-design.md) | When an AVR128DB64 board is available, check the PCB and WAIT logic. The driver tests run on the host and the breadboard target remains disabled. |

## How to keep a plan

Routine changes need no plan. For an existing plan, pick up where it left
off. If the work warrants a new plan and the user hasn't requested one,
[suggest a planning session](../agent-workflow.md#decide-whether-to-plan)
and get agreement before creating the file.

Keep the proposal, progress and outcome in one Markdown file. Give each
milestone an acceptance check and put current status above detailed evidence.

### Start

1. Look in both indexes for related work. Resume the open plan for the
   same goal. For a new goal, choose a descriptive filename unique in
   both directories, such as `romwbw-halt-key-exits.md`. Link related
   work without reopening a completed plan.
2. Start with a dated status and the next concrete action. Under
   **Original plan**, describe the problem, the observable result the
   reader or application needs, the scope and any important exclusions.
   Record the starting revision and relevant local changes.
3. List the steps and how to tell when each has worked. Identify any
   required equipment, inputs or baseline measurements. The
   [SIMH proposal](simh-pseudo-device.md#first-milestone--rcom-and-wcom)
   starts with a file round trip that can be verified independently.
4. Add a link and next action to this index. Add the file under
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
  even if local logs are gone. The [guest board tests](guest-service-board-tests.md#where-to-resume)
  distinguish earlier runs from checks still needed on the current build.
- Keep reusable instructions in the appropriate guide or reference. Link
  to them from the plan. Keep task-specific decisions and measurements here.

### Finish and archive

1. Compare the result with the original acceptance criteria. Keep the plan
   open if a required check is blocked or failing. Record independent
   follow-ups in the outcome. Link any agreed follow-up plans, as the
   [host test harness](complete/test-harness.md#outcome) did for the
   interactive console and board checks.
2. Replace the status with **Complete**, the date and a brief result. Add
   a final outcome covering what changed, deviations, checks and limitations.
   Account for every unfinished item, including any historical checkboxes.
   Cite implementation commits when available. The [Doxygen closeout](complete/doxygen.md#closeout)
   records both successful checks and unavailable tools.
3. Move the same file to `complete/`. Check the destination first to avoid
   overwriting an earlier plan. Remove the open entry, add a one-line result
   to the [completed index](complete/README.md) and move the sidebar entry
   to **Completed plans**.
4. Fix relative links inside the moved file and links pointing to its old
   path. Check both indexes and the sidebar, then run
   `python3 docs/check_links.py` from the repository root.
