# Keeping a task plan from start to finish

**Complete · 2026-12-15.** The initial workflow required a plan for each
repository change, progress updates and a final outcome. See the
[current planning criteria](../../../../../AGENTS.md#when-to-plan) for later changes.

## Original plan

Make every repository change easy to resume and its outcome easy to find.
Start from `4cf36ab` with the earlier agent and edit-check changes in the
working tree. Leave historical plans and the handwritten style guide alone.

1. Use examples from open and completed plans to explain what to record at
   the start, during implementation and at completion.
2. Put the workflow in `AGENTS.md` and the detailed guidance in the open
   index. Reconcile plan maintenance with the file scope check.
3. Exercise both stages with this plan. Verify the links, indexes, sidebar
   and edit scope before and after moving it.

The finished example should preserve this proposal, explain the decisions
and record the checks. It should appear once in the completed index and
sidebar, with no stale entry in the open list.

## Decisions

- The temporary scope file tracks permitted filenames. The Markdown plan
  explains the work. Include the archive destination in the initial scope
  so the move can be checked against the same starting state.
- The two RomWBW boot investigations share a filename. Give new plans names
  that remain unique when archived so one investigation cannot replace another.
- The PlatformIO migration preserves four unchecked boxes from before the
  switch. Account for historical steps in the outcome so a reader can tell
  which ones still need action.

## Verification

On 2026-12-15 the link, whitespace and task scope checks passed. All 13
open plans and 12 completed plans appeared in their respective indexes and
each had exactly one sidebar entry.

After the move, the same checks passed with 12 open and 13 completed
plans. Only the completed index and its sidebar section list this example.

## Outcome

The [agent workflow](../../../agent-workflow.md) and
[plan guidelines](../../README.md#how-to-keep-a-plan) cover new and resumed
work, blocked checks and independent follow-ups. This task exercised the
workflow without changing any earlier plan. The guidance relies on the
author to keep the status and evidence current.
