# Task scope and sandbox setup

Use this reference when the [agent workflow] calls for a planning
decision, edit scope check or writable PlatformIO cache.

## Decide whether to plan

A focused fix, a guide correction or a change with an agreed approach can
usually proceed directly. A plan is useful when there are design choices to
settle, dependent milestones to sequence or work to hand off. For example,
changing a DMA layout may require a decision about compatibility before
updating firmware, guest code and packaged clients.

- If the user asks for a plan, start with the [plan guidelines].
  A request to plan alone doesn't authorize implementation.
- If a new plan seems warranted, suggest a planning session and explain
  which questions it would resolve. Get agreement before creating a plan.
  If the user wants to proceed directly, respect that choice.
- If continuing work covered by an open plan, update that plan. Keep it
  current during implementation and record the outcome before archiving it.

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

## Keep temporary artifacts local

Create a directory under `scratch/` at the repository root for one-off
scripts, logs and trial builds. Git ignores this directory. Leave other
tasks' files alone. Before handing off, save the measurements needed to
continue the work alongside the relevant plan.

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

## Run PlatformIO in the sandbox

Run builds, tests and documentation checks from the repository root.
If PlatformIO cannot write to `~/.platformio`, set `PLATFORMIO_CORE_DIR`
to a fresh directory under `scratch/`. Use an absolute path so the same
cache works from any directory. Copy the required cached platforms and
packages into its `platforms/` and `packages/` directories. You can symlink
the installed AVR toolchain into `packages/` to avoid copying it.
Use the same toolchain and settings for baseline and final measurements.

[agent workflow]: ../agent-workflow.md
[plan guidelines]: plans/README.md#how-to-keep-a-plan
[edit checker]: ../../.github/ci/edits.py
[required checks]: ../agent-workflow.md#required-checks
