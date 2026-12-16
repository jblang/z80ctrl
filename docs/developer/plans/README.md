# Open plans

See [how to keep a plan](#how-to-keep-a-plan) when starting or resuming work.
See [completed plans](complete/README.md) for earlier implementations,
measurements and test results.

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
