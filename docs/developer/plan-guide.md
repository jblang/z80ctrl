# How to keep a plan

This guide is for anyone writing, resuming or finishing a plan. The [open
plans] and [completed plans] indexes list the plans themselves.

A plan is a record that people and agents can return to. It should show why
things are the way they are and keep us from repeating past mistakes. Keep the
decisions, the lessons learned and the evidence that supports them.

Keep the proposal, progress and outcome in one Markdown file. Give each
milestone an acceptance check and put current status above detailed evidence.

## Decide whether to plan

A focused fix, a guide correction or a change with an agreed approach can
usually proceed directly. A plan is useful when there are design choices to
settle, dependent milestones to sequence or work to hand off. For example,
changing a DMA layout may require a decision about compatibility before
updating firmware, guest code and packaged clients.

If an open plan covers the work, resume it. Otherwise agree on which
questions a new plan would resolve before creating the file.

## Start

1. Look in both indexes for related work. Resume the open plan for the same
   goal. For a new goal, choose a descriptive filename unique across both
   indexes, such as `iox-hardware-validation.md`. Put it in the directory for
   its category under `docs/developer/plans/` (`loose-ends/`,
   `firmware-features/` or `hardware-designs/`), and keep any supporting data
   in a folder beside it. Use `loose-ends/` for independent checks and
   follow-ups from completed work, with one file per item. Link related work
   without reopening a completed plan.
2. Start with a dated status and the next concrete action. Under **Original
   plan**, describe the problem, the observable result the reader or
   application needs, the scope and any important exclusions. Record the
   starting revision and relevant local changes.
3. List the steps and how to tell when each has worked. Identify any required
   equipment, inputs or baseline measurements. The [SIMH plan] starts with a
   file round trip that can be verified independently.
4. Add a link and next action under its category in the [open plans index] and
   in **Development → Plans → Open plans** in the [sidebar].

## Update as you work

- Refresh the status and next action after each milestone and before handing
  off. If blocked or deferred, say what would let work resume. Update the open
  plans index when the next action changes.
- Keep the original goal and acceptance criteria visible. Record changes of
  direction and why. Mark steps done, replaced or dropped as decisions are
  made. Explain rejected approaches when the evidence could save someone from
  repeating an experiment.
- Record what you tested, on which revision and with what result. Distinguish
  host, packaged and board results. Identify failures, skips and untested
  assumptions. Summarize evidence in the plan so a fresh checkout is useful
  even if local logs are gone. The [guest board results] distinguish manual
  tests from later automated runs.
- Keep reusable instructions in the appropriate guide or reference. Link to
  them from the plan. Keep task-specific decisions and measurements here.

## Review before finishing

Read the first screen as a future maintainer, then check the evidence
from scratch. Keep the outcome and decisions above the detailed evidence.

- **First screen.** Date, outcome, next action or blocker, user-visible
  changes and upgrade path. Summarize decisions with reasons, verification
  limits, costs and concrete follow-ups. Say what would justify reopening
  a deferred optimization.
- **Details.** Account for each original acceptance criterion. Keep the current
  contract in its reference. Link to source, tests and supporting files. Use
  terse tables for the comparisons. Preserve useful history and lessons. When
  editing for length, keep any passage that explains a choice, records a
  failure or supports a claim. A link to an older revision can supplement it.
  If a reason was never recorded, say so. Drop the narrative of discarded
  uncommitted designs while keeping their measurements, workload labels and
  interpretation.
- **Evidence.** Keep raw samples alongside the plan, including regressions,
  failures and outliers. Link them from the summary. Use one source commit
  when known. For an intermediate build give the nearest commit on each
  side, independently for the parent and fork. Preserve the artifact hash.
  Mark a missing later revision `pending` during development and resolve it
  after committing. Preserve the checkout recorded by the runner. A
  matching rebuild can establish the exact firmware source.
- **Cross-check.** Verify totals and percentages from raw data. Check
  each claim against the current code, package and test log. Separate
  earlier board results from later host-only fixes. Chase stale names,
  obsolete guarantees, dead links and untracked evidence.

```sh
python3 -B docs/review.py plan docs/developer/plans/firmware-features/control-interface.md
```

Use the actual plan path, and the new path after a move. The command checks the
appropriate index, sidebar entry, repository links, evidence tracking and CSV
shape. It recognizes the [build register] and [smoke record] conventions for
pending revision and SHA-256 fields. It lists incoming Markdown links for a
move. Review indirect links manually. These checks cannot judge the evidence or
verify that a remote commit is reachable.

## Finish and archive

1. Compare the result with the original acceptance criteria. Keep the plan open
   if a required check is blocked or failing. Record independent follow-ups in
   the outcome and give each remaining check its own file under `loose-ends/`.
   Link any agreed follow-up plans, as the [host test harness] did for the
   interactive console and board checks.
2. Replace the status with **Complete**, the date and a brief result. Add a
   final outcome covering what changed, deviations, checks and limitations.
   Account for every unfinished item, including any historical checkboxes. Cite
   implementation commits when available. The [Doxygen closeout] records both
   successful checks and unavailable tools.
3. Choose the matching category in the [completed index]. Check the destination
   for existing files, then move the plan and its supporting data to that
   category under `complete/`. Keep the filename. Remove all open entries, add
   a one-line result to the completed index and move the sidebar entry to the
   same category under **Completed plans**.
4. Fix relative links inside the moved file and links to its old path or
   supporting data. Check both indexes and the sidebar, then run
   `python3 docs/check_links.py` from the repository root.
5. Recheck the plan at its destination and run the strict [Pages build]. Pages
   uses Git's file list, so stage new files first or use the [temporary index
   preview]. If a check needs a correction, review the new diff before staging
   again. Finish with `git diff --cached --check`, `git diff --cached`,
   `git status --short` and a separate submodule review.

[temporary index preview]: build-docs.md#preview-new-pages-before-staging
[build register]: plans/firmware-features/control-interface/images.csv
[smoke record]: plans/firmware-features/control-interface/smoke-final.csv
[open plans]: plans/README.md
[completed plans]: plans/complete/README.md
[SIMH plan]: plans/complete/firmware/simh-pseudo-device.md#original-plan
[open plans index]: plans/README.md
[sidebar]: ../mkdocs.yml
[guest board results]:
  plans/complete/builds-tests-and-documentation/guest-service-board-tests.md#outcome
[host test harness]:
  plans/complete/builds-tests-and-documentation/test-harness.md#outcome
[Doxygen closeout]:
  plans/complete/builds-tests-and-documentation/doxygen.md#closeout
[completed index]: plans/complete/README.md
[Pages build]: build-docs.md#preview-the-site-locally
