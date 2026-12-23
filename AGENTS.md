# Working on z80ctrl

Use the [agent workflow](docs/developer/agent-workflow.md) for detailed procedures. When
resuming, [recover the task and checkout state](docs/developer/agent-workflow.md#start-or-resume-work)
before editing. Follow the user's scope and stopping point.

## Before editing

- Keep questions and reviews read-only unless the user asks for edits.
  Inspect `git status --short --untracked-files=all`, both diffs and any
  affected submodule. Preserve staged changes and existing user work.
- Start at the [documentation index](docs/README.md) and [developer guide](docs/developer/README.md).
  Apply the [prose](docs/developer/style-guide.md) and [code](docs/developer/coding-style.md)
  guides. Edit the guides only for agreed standards work.
- List exact paths, including tests and docs. Run
  `python3 -B .github/ci/edits.py --start PATH ...` once from the root.
  Keep the printed filename. Ask before expanding scope or touching user
  edits. Honor prior approval. See [scope and permissions](docs/developer/agent-workflow.md#limit-a-task-to-specific-files).
- Keep temporary work in `scratch/` and blog drafts in `docs/drafts/`.
  Every change to a post in `docs/blog/`, including a link repair, needs
  an explicit request for that post and `--approved PATH`.
- Before AVR changes, [record the Rev 6 baseline](docs/developer/measuring-performance.md#measure-flash-and-sram).
  Preserve correctness and sequential record I/O speed.

## When to plan

Handle routine changes directly. If a plan would help, explain the
decisions involved and get agreement before creating one. For planned
work, [create or update the plan](docs/developer/plan-guide.md)
before implementation. Keep decisions, evidence and next steps current.
[Delegate independent work](docs/developer/agent-workflow.md#divide-work-when-useful) when
available and worthwhile.

## Required checks

Run the [checks for the affected paths](docs/developer/verifying-changes.md#required-checks)
from the repository root in the sandbox. Never request elevated access
for routine checks. Use `python3 -B docs/review.py check` for the common
firmware and host checks, or `python3 -B docs/check_links.py` for links.
Check [packaged clients and installed guests](docs/developer/verifying-changes.md#test-the-package-and-board)
for protocol changes. Use disposable test media.

## Before finishing

- Review staged, unstaged and new files. Before staging, run
  `python3 -B .github/ci/edits.py --task FILE` with the original scope file.
  Report unexpected changes. Stage, commit or publish only as requested.
- [Review and finish the plan](docs/developer/plan-guide.md#review-before-finishing)
  when applicable. Preserve measurements and their source revisions.
- Report results, skipped checks, limitations and applicable size deltas.
  For unfinished work, [leave a handoff](docs/developer/agent-workflow.md#hand-off-to-another-agent).
