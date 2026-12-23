# Workflow for coding agents

Use this procedure with the [repository instructions]. Work from the
repository root. Follow the user's latest scope, including requests to
stop after a review, plan, host test, staging or a local commit.

## Start or resume work

1. Identify the requested outcome, acceptance criteria and stopping point.
   For a handoff, read the current plan and the last handoff first.
   Recover the user's decisions, outstanding questions and limits on
   edits, hardware, media, commits and publication. If the task is unclear,
   ask only for the missing decision.
2. Verify the actual checkout, including staged and untracked work.
   Inspect changed files before attributing them to anyone. For RomWBW,
   compare the parent pin, index, checked-out revision and local diff.

   ```sh
   git status --short --untracked-files=all
   git log -3 --oneline
   git diff
   git diff --cached
   git submodule status
   ```

   For an initialized fork, also run `git -C guest/RomWBW status --short`,
   `git -C guest/RomWBW diff` and `git -C guest/RomWBW diff --cached`.
   Reconcile any differences with the handoff before continuing.
3. Use the [task index] for user procedures, the [source map] for code and
   [handlers and mocks] for tests. Confirm current behavior in source,
   tests and shipped artifacts. Search drafts, plans and posts separately
   for history. For walkthroughs assume stock Rev 6 and the prepared card
   unless the task specifies otherwise. [Choose one home] for each topic.
4. [Decide whether to plan]. Resume a matching open plan. Keep the dated
   state, decisions, evidence and next action current at milestones.
   For edits, [capture the exact scope][scope check] before writing.
   Include tests, evidence, indexes and both sides of moves. Save the
   printed filename if commands will run in separate shells.
5. If the AVR image will change, [measure the starting image][size baseline]
   before editing. Save the exact workload and inputs for comparisons.

## Divide work when useful

If delegation is available and permitted, assign independent, well-defined
work to a capable lower-cost model when that saves effort. Select the model
explicitly where supported. Examples include tracing callers, checking links
or adding tests for specified behavior. Give each worker a deliverable,
relevant context, test limits and disjoint write access within the agreed
scope. Keep design decisions, integration and final verification with the
lead. Work directly when delegation costs more or only one agent is available.

## Review the change

1. Preserve released interfaces by default. Explain any necessary break
   and provide an upgrade path. Justify changes to unreleased interfaces
   and update bundled callers and documentation together. Before expanding
   compatibility, identify a representative application and the observable
   behavior it needs. Verify with that workload.
2. Trace each affected path from a real caller to its result. Include
   dispatch tables, feature switches, guest libraries, packaged clients,
   examples, tests and references. For protocol work check discovery and
   an actual request. Include malformed replies, the last valid address
   and the next byte, partial input, retries, cancellation and cleanup.
   For a paused guest, follow pending I/O through resume and reset.
3. For each finding give the location, failing case, effect and smallest
   check that proves the fix. Separate correctness fixes from optional
   optimizations. Record the behavior and timing cost of each tradeoff.
   Respect review-only requests and explicit test limits.
4. Save failing inputs and the exact command. Reproduce the problem,
   verify the fix and rerun affected checks on the final tree. When a
   check is blocked, give the precise failure and what remains unverified.

## Required checks

Select the rows that apply. For a typical firmware change,
`python3 -B docs/review.py check` groups the Rev 6 build, host checks,
local integration, links, style and whitespace. It clears inherited suite,
seed and card selections. Use individual commands to reproduce a specific
configuration. On Windows substitute `host-win` for `host`. Use the
[PlatformIO cache workaround] if the sandbox blocks cache writes.
If the style check reports existing work outside your task, use the
[scoped check] and run the needed build and test commands individually.

| Change | Verify |
| --- | --- |
| AVR firmware | `pio run -e rev6` and `pio run -e host -t check`. |
| Guest assembly | `pio run -e host -t guest` and `pio run -e host -t guest-compare` with [SjASMPlus] on PATH. |
| Monitor command | Check the [handler], [table], [reference] and [dispatch mock] together. |
| DMA layout | Check [service headers and handlers], [guest library], [wire format], [calling conventions], [mocks] and [guest suites]. |
| Monitor or guest scenarios | `pio run -e host -t integration`. For [packages], set `Z80CTRL_CARD` to the extracted `sd_card` and use `-t integration-all`. |
| HBIOS | Work in the `guest/RomWBW/` submodule and [verify the port]. |
| Board design | Follow the [hardware design guide] for the KiCad checks and exported files. |
| Board integration | Follow [Hardware Validation] with disposable media. |
| Documentation | `python3 docs/check_links.py` or `pio run -e host -t check-links`. Verify examples with the named equipment and inputs. Use [Doxygen and Pages checks] as applicable. |
| CI or edit checker | `python3 -B -m unittest discover -s .github/ci`. |

## Test the package and board

Use host fixtures to isolate failures. Ask one hardware question at a
time when the host cannot model the bus, clock or a peripheral. Batch
related checks into a single console session and defer media replacement
until the software passes on the host.

- **Package.** Run `python3 -B docs/review.py package scratch/release`
  with a new output directory and an initialized RomWBW fork.
  It verifies the clean fork against the Git index, builds into a fresh
  staging directory, verifies the extracted file hashes and revisions,
  compares the installed clients and library members, then runs the same
  two integration suites as CI. The local ZIP can contain uncommitted
  parent changes.
  Inspect the [package manifest], local `build.json` and Git diff.
- **Guest changes.** Test a fresh build and rebuild over older outputs.
  A fresh staging directory can reuse incremental compiler outputs.
  The package check extracts user 0 clients and user 4 libraries from
  slices 0 and 3 into `clients/` beside the ZIP. It compares the
  [archive members] with the installed clients.
  A ROM hash alone misses CP/NET changes.
  Test an incompatible pair before writes. Rehearse on the extracted
  card, then verify the actual installed clients on disposable media.
- **Board.** Use the [test card procedure]. Confirm profile, port, marker,
  memory board, clock, routes and mounts. Back up replacements, verify
  readbacks and restore fixtures. Stop on a marker mismatch. Record the
  actual uploaded HEX digest separately from the host checkout revision.
  Keep smoke, diagnostic and physical signal tests distinct. Record which
  ran, including skipped options and cleanup failures.
- **Release.** Commit a changed fork first. Pin the parent to that revision
  and update source links. Check the extracted manifest. Once publication
  is authorized, publish the fork first and verify a clean checkout can
  fetch it. Repeat the [package tests] before distribution. Check upgrade
  and rollback on disposable media when changing an installed interface.

### Test uncommitted RomWBW changes

Build and test from the fork's working tree before committing or staging
the parent pin. Use the [RomWBW build prerequisites] and a fresh card path.

```sh
card="$PWD/scratch/romwbw-test/sd_card"
Z80CTRL_SD_CARD_DIR="$card" pio run -e host -t sd-card -t romwbw
python3 -B docs/review.py clients "$card" scratch/romwbw-test/clients
Z80CTRL_CARD="$card" Z80CTRL_SUITE=all Z80CTRL_SEED=0 pio run -e host -t integration-all
Z80CTRL_CARD="$card" Z80CTRL_SUITE=romwbw Z80CTRL_SEED=42 pio run -e host -t integration-all
```

The `clients` check extracts the [installed clients and archives] and
compares them with the fork build. Expect a match on slices 0 and 3.
After a requester edit, rebuild into the same card directory to test
incremental dependencies. Repeat the comparison with a fresh extraction
directory and rerun both suites.

The staged `romwbw/source.txt` names the fork's HEAD even when its
contents have changed. Save the fork diff and hashes with the results.
Use the package check once a clean fork commit and matching parent
index have been authorized and prepared.

## Measure flash and SRAM

Keep the review within the change. Look first for redundant code, data
and buffers. Preserve correctness and sequential record speed. Quantify
costs on frequent paths and prefer simple code on uncommon paths.

Choose fresh paths. Run the first command before edits and the second
afterward with the same compiler, flags and features.

```sh
python3 -B docs/review.py size scratch/before
python3 -B docs/review.py size scratch/after --against scratch/before
```

Each new folder contains the linked ELF, HEX and a JSON
record with the checkout, changed paths, AVR compiler, environment flags,
AVR configuration hash, image digest and totals. The comparison rejects
different recorded build settings. Also check platform versions, headers,
project overrides and local patches. A commit plus a list of modified
paths cannot reconstruct a dirty build. Retain the patch or commit.

Report totals and signed byte changes. Flash counts `.text + .data`,
static SRAM counts `.data + .bss`. Measure stack and heap separately
and flag material increases in peak use.
Check large caller frames across guest execution. Confirm actual peak use
with interrupts on the deepest path. Use [linked symbols] to explain
growth, allowing for inlining, shared helpers, literals, alignment and
unassigned bytes. Reconcile the breakdown to the linked total. Test one
candidate at a time and remeasure the combination. Linker relaxation
can change the combined saving.

## Compare timings

1. State the workload, metric, unit, direction and expected result.
   Fix the board, clock, card, filesystem layout, guest versions and
   initial data. Save image hashes, compiler options and the exact commands.
   Distinguish host elapsed time, guest cycles, AVR cycles and UART time.
2. Repeat the baseline on the same setup. Alternate baseline and candidate
   to expose drift. Separate first allocation, repeated overwrite, close
   and sync. Compare each slice and direction independently. For a client
   and firmware change, hold one fixed while varying the other where
   compatible. Use a RAM disk or fixed buffer to isolate storage costs.
3. Verify bytes and adjacent guards, operation counts, status and cleanup.
   Keep slow samples and failures. Report sample count, median and range
   for each comparable group. Investigate reversals with focused counters
   or a bus trace. Check SD ready waits and sector counts before blaming
   dispatch. Label hypotheses and the next discriminating test.
4. Use the [regular board runner] for end-to-end times. For deeper work
   follow the [diagnostic build and rehearsal] and [record timing] steps.
   Repeat on regular firmware to rule out instrumentation effects.

Pass explicit run directories or `report.json` files from one setup.
Choose a fresh CSV path. Repeat separately for the other build.

```sh
python3 -B docs/review.py reports RUN1 RUN2 RUN3 --csv scratch/samples.csv
```

The command exports raw fields in input order before checking comparability.
It rejects failed or incomplete steps, mixed setups and mismatched timing
keys. Rehearsal accepts the runner's simulated clock and image readback.
It prints seconds per command and totals divided by positive operation
counts for diagnostic counters. Zero counts stay in the CSV. Compare the
recorded counts too. Check firmware identity manually when the runner
only recorded the host revision. Keep original JSON and console logs in
scratch. Review paths and machine-specific data before publishing a CSV.

## Review and finish a plan

Use the [plan lifecycle] for placement and archiving. Read the first
screen as a future maintainer, then check the evidence from scratch.

- **First screen.** Date, outcome, next action or blocker, user-visible
  changes and upgrade path. Summarize decisions with reasons, verification
  limits, costs and concrete follow-ups. Say what would justify reopening
  a deferred optimization.
- **Details.** Account for each original acceptance criterion. Keep the
  current contract in its reference. Link to source, tests and supporting
  files. Use terse tables for the comparisons. Preserve useful history
  and lessons. Drop the narrative of discarded uncommitted designs while
  keeping their measurements, workload labels and interpretation.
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

Use the actual plan path. The command checks the appropriate index,
sidebar entry, repository links, evidence tracking and CSV shape. It
recognizes the [build register] and [smoke record] conventions for
pending revision and SHA-256 fields. It lists incoming Markdown links
for a move. Review indirect links manually. These checks cannot judge
the evidence or verify that a remote commit is reachable.

Keep the plan open with its next action if a required check remains.
Otherwise [archive it] with the supporting files. Recheck the destination,
both indexes, sidebar and strict Pages build. Pages uses Git's file list.
For new files, run the [scope check] before staging, then the plan and
Pages checks after staging. If staging has not been requested, use the
[temporary index preview] and run the plan check against that index, or
report the checks that need to wait for staging. If a check needs a
correction, review the new diff before staging again. Finish with
`git diff --cached --check`,
`git diff --cached`, `git status --short` and a separate submodule review.
Commit or publish only when requested.

## Hand off to another agent

Assume the next agent has a checkout and the user's request, with no access
to chat history, shell variables, temporary files or your tools. For planned
work, update the existing plan within scope. For a review or an unplanned
task, put the handoff in the reply. Omit fields that do not apply.

| Include | What the next agent needs |
| --- | --- |
| Goal and limits | Requested result, acceptance criteria, decisions, approvals and explicit stopping point. |
| Checkout | Branch, parent and fork revisions, local edits by owner, staged paths and any pending publication. |
| Evidence | Commands, inputs, results, hashes, regressions, skips and links to durable data. Identify the last tested revision for each target. |
| Hardware | Installed firmware and guests, board and card profile, backups, mounts, paused state, incomplete writes or cleanup still needed. |
| Next action | First safe step, expected observation and any decision or resource needed to proceed. |

Distinguish completed work from proposed changes. State which artifacts
exist only on the current machine. Preserve raw evidence needed elsewhere
beside the plan. Keep temporary logs in a task directory under `scratch/`.
For an active edit task on the same checkout, pass along its scope file
if accessible. Use [same-session continuation] only for verified edits
that meet its conditions. A new agent must establish ownership and scope
from the checkout and explicit approvals before writing.

[repository instructions]: ../AGENTS.md
[task index]: guides/task-index.md
[source map]: developer/firmware-architecture.md#source-map
[handlers and mocks]: developer/firmware-build.md#handlers-and-matching-tests
[Choose one home]: developer/style-guide.md#choose-a-home-for-the-information
[Decide whether to plan]: developer/agent-workflow.md#decide-whether-to-plan
[size baseline]: #measure-flash-and-sram
[PlatformIO cache workaround]: developer/agent-workflow.md#run-platformio-in-the-sandbox
[scoped check]: developer/agent-workflow.md#check-changes-in-a-dirty-checkout
[same-session continuation]: developer/agent-workflow.md#continue-in-the-same-session
[archive members]: developer/romwbw-port.md#cpnet-client-archives
[RomWBW build prerequisites]: developer/romwbw-port.md#build-the-rom-and-disk-image
[hardware design guide]: developer/hardware-design.md
[temporary index preview]: developer/build-docs.md#preview-new-pages-before-staging
[test card procedure]: developer/hardware-validation.md#prepare-the-card
[package tests]: developer/host-integration.md#test-a-package-before-copying-it-to-a-card
[package manifest]: developer/ci-and-releases.md#identify-a-package
[installed clients and archives]: developer/ci-and-releases.md#verify-a-guest-release
[linked symbols]: developer/firmware-build.md#measure-flash-and-static-sram-by-module
[regular board runner]: developer/hardware-validation.md#run-the-checks
[diagnostic build and rehearsal]: developer/hardware-validation.md#time-bus-operations
[record timing]: developer/hardware-validation.md#time-debugger-operations-and-sequential-records
[plan lifecycle]: developer/plans/README.md#how-to-keep-a-plan
[build register]: developer/plans/firmware-features/control-interface/images.csv
[smoke record]: developer/plans/firmware-features/control-interface/smoke-final.csv
[archive it]: developer/plans/README.md#finish-and-archive
[scope check]: developer/agent-workflow.md#limit-a-task-to-specific-files
[SjASMPlus]: ../guest/README.md#check-compatibility-with-sjasmplus
[handler]: ../firmware/src
[table]: ../firmware/src/cli_commands.h
[reference]: reference/monitor-commands.md
[dispatch mock]: ../firmware/test/cli_mock_test.c
[service headers and handlers]: ../firmware/lib/emulation
[guest library]: ../guest/z80ctrl.asm
[wire format]: reference/dma-and-byte-io.md
[calling conventions]: reference/guest-assembly.md
[mocks]: ../firmware/test
[guest suites]: developer/guest-tests.md
[packages]: developer/host-integration.md#test-a-package-before-copying-it-to-a-card
[verify the port]: developer/romwbw-port.md#verify-a-change
[Hardware Validation]: developer/hardware-validation.md
[Doxygen and Pages checks]: developer/build-docs.md
