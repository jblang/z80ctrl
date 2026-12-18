# Working on z80ctrl

## Before starting

1. For questions and reviews, leave files alone unless asked to edit.
   Check `git status --short --untracked-files=all` and inspect existing work.
2. Start at the [documentation index](docs/README.md) and
   [developer guide](docs/developer/README.md). Before editing, read and
   apply the [documentation style guide](docs/developer/style-guide.md)
   for prose and the [coding style guide](docs/developer/coding-style.md)
   for C and assembly.
3. Decide [whether to plan](#when-to-plan). Identify the exact files needed,
   including tests, docs and any agreed plan updates. Follow the
   [scope rules](#editing-rules) before writing.
4. Run `python3 -B .github/ci/edits.py --start PATH ...` once per editing
   task from the root. Keep the printed filename for the final check.
   Use `--approved PATH` only with explicit permission. See the
   [agent workflow](docs/developer/agent-workflow.md) for scope changes
   and `--previous` for your own verified edits in the same session.
5. Before changing the AVR image, build Rev 6 and record the starting
   [flash and static SRAM](#flash-and-sram), including any local changes.

## When to plan

- Handle routine, well-defined changes directly without a written plan.
- If the user hasn't requested a plan and the work warrants one, **suggest
  a planning session**. Explain which decisions, dependencies or risks need
  discussion. Wait for agreement before creating a plan.
- When asked to plan or resume planned work, follow the
  [plan guidelines](docs/developer/plans/README.md#how-to-keep-a-plan).
  Create or update the plan before implementation. Keep decisions, evidence
  and the next action current at milestones and before pausing.

## When to delegate

Higher-cost agents, especially Astra, should delegate well-defined tasks
to a capable lower-cost model when the savings justify the handoff. Select
the model explicitly. For example, use Luna to trace callers, check links
across guides or add tests for specified behavior.

Give each agent a clear deliverable and only the context and file access
needed within the approved scope. Avoid overlapping edits. Keep design
decisions, integration and final verification with the lead agent. Handle
small tasks directly if delegation would cost more.

## Find the right files

- For user tasks, start with the [task index](docs/guides/task-index.md).
- For implementation, use the [source map](docs/developer/firmware-architecture.md#source-map)
  and [handlers and mocks](docs/developer/firmware-build.md#handlers-and-matching-tests).
- Confirm current behavior in source and tests. Search plans, drafts and
  blog posts separately for proposals and history.

## Editing rules

- Edit only files directly needed for the request. Skip unrelated cleanup.
  Ask before expanding scope or touching existing user work. Honor prior
  approval and preserve staged changes.
- Use `scratch/` at the repository root for temporary scripts, logs and
  trial builds that should stay out of Git. Create a subdirectory for
  each task as needed. Keep evidence for future work alongside its plan.
- Update the style guides only when asked or as part of agreed work on
  documentation or coding standards.
- Keep [blog drafts](docs/developer/build-docs.md#publish-a-blog-post) in
  `docs/drafts/` until ready to publish. Create, edit, rename or delete a
  post in `docs/blog/` only when the user explicitly requests that change.
  This includes link repairs. Use `--approved PATH` for each requested post.
- [Choose the right page](docs/developer/style-guide.md#choose-a-home-for-the-information).
  Assume stock Rev 6 firmware and the prepared SD card in walkthroughs
  unless the task specifies otherwise. Does the reader need this detail?
  Is this step necessary on that setup? Would a direct link suffice?

## Compatibility and protocols

- For unreleased interfaces, justify breaking changes and update bundled
  callers and docs together. Preserve released interfaces by default and
  explain how existing users can upgrade if a break is necessary.
- Before expanding compatibility, name a representative application and
  the observable behavior it needs. Use that workload for verification.
- For protocol changes, exercise discovery and a representative request
  with installed firmware and guests. Test clients inside packaged images
  or archives. Check that incremental builds replace changed clients.

## Flash and SRAM

Compare linked Rev 6 builds with the same toolchain, flags and features.
Name the baseline and report both totals and signed byte deltas. Static
SRAM excludes stack and heap. Flag material increases in peak use.

Keep size reviews within the change. Check for redundant code, data and
buffers first. Quantify savings and behavior or speed costs. Preserve
correctness and sequential record I/O speed. Measure extra flash or SRAM
on frequent paths and prefer simple code on uncommon paths.

## Required checks

Run checks from the repository root inside the sandbox. Never request
elevated access for routine checks. Use the [PlatformIO cache workaround](docs/developer/agent-workflow.md#run-platformio-in-the-sandbox)
if needed. On Windows, use `host-win` in place of `host`.

| Change | Verify |
| --- | --- |
| AVR firmware | `pio run -e rev6` and `pio run -e host -t check`. |
| Guest assembly | `pio run -e host -t guest` and `pio run -e host -t guest-compare` with [SjASMPlus](guest/README.md#check-compatibility-with-sjasmplus) on PATH. |
| Monitor command | Check the [handler](firmware/src), [table](firmware/src/cli_commands.h), [reference](docs/reference/monitor-commands.md) and [dispatch mock](firmware/test/cli_mock_test.c) together. |
| DMA layout | Check [service headers and handlers](firmware/lib/emulation), [guest library](guest/z80ctrl.asm), [wire format](docs/reference/dma-and-byte-io.md), [calling conventions](docs/reference/guest-assembly.md), [mocks](firmware/test) and [guest suites](docs/developer/guest-tests.md). |
| Monitor or guest scenarios | `pio run -e host -t integration`. For [packages](docs/developer/host-integration.md#test-a-package-before-copying-it-to-a-card), set `Z80CTRL_CARD` to the extracted `sd_card` and use `-t integration-all`. |
| HBIOS | Work in the `guest/RomWBW/` submodule and [verify the port](docs/developer/romwbw-port.md#verify-a-change). |
| Board integration | Follow [Hardware Validation](docs/developer/hardware-validation.md) with disposable media. |
| Documentation | `python3 docs/check_links.py` or `pio run -e host -t check-links`. Verify examples with the named equipment and inputs. Use [Doxygen and Pages checks](docs/developer/build-docs.md) as applicable. |
| CI or edit checker | `python3 -B -m unittest discover -s .github/ci`. |

## Before finishing

1. Review staged, unstaged and new files against the request and applicable guides.
2. If working from a plan, record the outcome and [archive it](docs/developer/plans/README.md#finish-and-archive)
   when complete, then recheck links. Leave it open with the next step
   if required work remains.
3. Run `python3 -B .github/ci/edits.py --task FILE` with the original scope
   file. Report unexpected changes and preserve the user's work.
4. Summarize the changes, check results, skipped checks, limitations and
   applicable measurements.
