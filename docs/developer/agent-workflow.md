# Workflow for coding agents

This page is for coding agents working in this checkout. It covers how to
pick up a task, stay within its scope and hand it off. For checks and
measurements, see [Verifying changes]. For plans, see the [plan guidelines].

Work from the repository root with the [repository instructions]. Follow
the user's latest scope, including test limits and requests to stop after
a review, plan, host test, staging or a local commit.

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
4. [Decide whether to plan]. Get agreement before creating a plan. A
   request for a plan alone doesn't authorize implementation. If the user
   wants to proceed without one, respect that choice. Resume a matching
   open plan. Keep the dated state, decisions, evidence and next action
   current at milestones.
   For edits, [capture the exact scope][scope check] before writing.
   Include tests, evidence, indexes and both sides of moves. Save the
   printed filename if commands will run in separate shells.
5. If the AVR image will change, [measure the starting image][size baseline]
   before editing. Save the exact workload and inputs for comparisons.

## Limit a task to specific files

Run the [edit checker] from the repository root
with Python and Git. It records the starting revision and fingerprints of
local changes in a temporary file. This scope check also applies to tasks
that need no Markdown plan.

For example, before correcting the monitor guide, capture the scope filename
in a shell variable. Save the printed path in your task context so another
shell can use it.

```sh
task=$(python3 -B .github/ci/edits.py --start docs/guides/monitor.md)
printf '%s\n' "$task"
```

List exact repository-relative filenames after `--start`. Include both paths
of a rename. For an agreed plan, include the plan and the index, sidebar and
link changes needed for the work. Include the archive destination and
completed index if finishing the plan. Scope each file individually, even
when several appear in the same directory.

- **User work.** Inspect staged, unstaged and untracked changes. Ask before
  editing files with existing user changes. Preserve those changes. For each
  explicitly authorized file, add `--approved PATH` to the start command.
- **Blog posts.** Change a post only at the user's explicit request. Pass
  `--approved PATH` for each post, even for a link repair. This applies to
  every Markdown file directly in `docs/blog/` except the archive index
  (`README.md`), regardless of the date in the filename.
- **Expanded scope.** Get permission before adding a file to a task in
  progress. Pass `--approved PATH` for each additional approved path to
  the final check. Keep the original scope file throughout the task.
- **Unexpected changes.** Inspect and report them. Leave unrelated work
  intact. The checker detects changes after a write and cannot grant
  permission or restrict filesystem access.

Before staging, review the diff and new files, run the applicable
[required checks] and verify the scope.

```sh
python3 -B .github/ci/edits.py --task "$task"
```

Staging changes the fingerprints even when file contents stay the same.
Check scope first, then review the staged diff and run
`git diff --cached --check`. The checker covers tracked and non-ignored
untracked files. It sees the RomWBW submodule as one path.
Review changes within it separately.
For a standalone style check against `HEAD`, run
`python3 -B .github/ci/edits.py`.

### Check changes in a dirty checkout

`python3 -B docs/review.py check` runs the standalone style check, so it
can report unrelated changes that predate your task. Compare any reported
paths and lines with the starting scope. For a failure in unchanged user
work, leave that work alone and report the failure. Use the scoped check
above to validate your changes and run the other applicable checks from
the [required checks] table individually. Review untracked files and run
`git diff --check -- PATH ...` and `git diff --cached --check -- PATH ...`
with the paths from the task scope. Keep the scope check on the real
index even if you use a [temporary index] to preview new documentation.

## Continue in the same session

For a new task that touches your own uncommitted work, pass the previous
scope file with `--previous`. List only the files needed for the new request.
For example, after the monitor guide check above, a second request to
edit that guide can start with this command.

```sh
next=$(python3 -B .github/ci/edits.py --start docs/guides/monitor.md --previous "$task")
```

Use this only when you know the earlier edits are yours. The first successful
task check records file fingerprints. A new task can recognize a file that
started clean and still matches that result in the same checkout and revision.
Changes to the index or file contents invalidate the match. Earlier permission
to edit user work or protected files never carries over. If ownership is
unclear, ask before editing. Finish with the new scope file.

```sh
python3 -B .github/ci/edits.py --task "$next"
```

## Keep temporary artifacts local

Create a directory under `scratch/` at the repository root for one-off
scripts, logs and trial builds. Git ignores this directory. Leave other
tasks' files alone. Before handing off, save the measurements needed to
continue the work alongside the relevant plan.

## Divide work when useful

If delegation is available and permitted, assign independent, well-defined
work to a capable lower-cost model when that saves effort. Select the model
explicitly where supported. Examples include tracing callers, checking links
or adding tests for specified behavior. Give each worker a deliverable,
relevant context, test limits and disjoint write access within the agreed
scope. Keep design decisions, integration and final verification with the
lead. Work directly when delegation costs more or only one agent is available.

## Run PlatformIO in the sandbox

Run builds, tests and documentation checks from the repository root.
If PlatformIO cannot write to `~/.platformio`, set `PLATFORMIO_CORE_DIR`
to a fresh directory under `scratch/`. Use an absolute path so the same
cache works from any directory. Copy the required cached platforms and
packages into its `platforms/` and `packages/` directories. You can symlink
the installed AVR toolchain into `packages/` to avoid copying it.
Use the same toolchain and settings for baseline and final measurements.

For example, on Linux with a populated default cache, activate the
[PlatformIO environment] and run these commands from the repository root
in Bash. The two platforms and packages below cover Rev 6 builds and host
tests. Integration also needs the [host tool archives] and the RomWBW
submodule for card staging.

```sh
mkdir -p scratch
cache=$(mktemp -d "$PWD/scratch/pio-XXXXXX")
mkdir "$cache/platforms" "$cache/packages"
cp -a ~/.platformio/platforms/{atmelavr,native} "$cache/platforms/"
cp -a ~/.platformio/packages/tool-scons "$cache/packages/"
ln -s ~/.platformio/packages/toolchain-atmelavr "$cache/packages/toolchain-atmelavr"
export PLATFORMIO_CORE_DIR="$cache"
printf 'PlatformIO cache %s\n' "$PLATFORMIO_CORE_DIR"
```

In a new shell, set `PLATFORMIO_CORE_DIR` to the printed absolute path
before running `pio` or `docs/review.py` again.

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

[Verifying changes]: verifying-changes.md
[repository instructions]: ../../AGENTS.md
[task index]: ../guides/task-index.md
[source map]: firmware-architecture.md#source-map
[handlers and mocks]: firmware-architecture.md#handlers-and-matching-tests
[Choose one home]: style-guide.md#choose-a-home-for-the-information
[Decide whether to plan]: plan-guide.md#decide-whether-to-plan
[size baseline]: measuring-performance.md#measure-flash-and-sram
[same-session continuation]: #continue-in-the-same-session
[scope check]: #limit-a-task-to-specific-files
[PlatformIO environment]: README.md#set-up-a-fresh-checkout
[host tool archives]: host-integration.md#build-the-host-tools
[plan guidelines]: plan-guide.md
[edit checker]: ../../.github/ci/edits.py
[required checks]: verifying-changes.md#required-checks
[temporary index]: build-docs.md#preview-new-pages-before-staging
