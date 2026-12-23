# Documentation style guide

Start with the reader's goal. Find out what they already know, what they
have on hand and how they'll recognize success. Give them a direct route
to the first useful step.

## Choose a home for the information

| Reader's goal | Where it belongs |
| --- | --- |
| Find a starting point | The [overview] explains what z80ctrl can do. The [documentation index] and [task index] lead to individual guides. |
| Complete a task | User guides cover common tasks with the supplied software. Installation and hardware guides cover setup, configuration and physical checks. |
| Look up a detail | Reference pages give exact syntax, values, layouts and calling conventions. |
| Understand, change or test the system | [Developer guides] explain the implementation and give repeatable build and test procedures. |
| Follow a project or understand a decision | [Open plans] track proposals and unfinished work. [Completed plans] record decisions, measurements and results. |

Give each subject one home. When readers need a detail from another page,
link directly to the relevant section. Keep enough context in the current
page for them to decide whether to follow the link.

## Organizing the documentation

An overview helps readers decide where to start. An index helps them find
a page. Group related tasks under headings readers will recognize. Start
task links with a verb and describe one outcome per link.

Open each page by saying what it covers. In a guide, the task usually makes
the reader clear. On a developer or reference page, name the reader and link
to the page other readers are likely to want.

Give independent tasks their own pages. When moving a page or section,
update incoming links, the indexes and the [sidebar]. Follow the
[site instructions] for new pages and [check links] after the move.

## Voice and terminology

Write in the concise, conversational style of K&R. Use short paragraphs
for explanations, numbered steps for a sequence, bullets for choices and
tables for comparisons or lookups.

Use the names readers see on screen and on the hardware. Use the same
name for the same thing throughout a procedure. Mark values that readers
must supply, such as a serial port, with clear placeholders.

Use RCBus for the bus and its ecosystem. Describe compatible hardware as
“RCBus-compatible.” Reserve RC2014 for named products and resources.

## User-facing guides

Assume stock Rev 6 firmware and the prepared SD card unless the task
requires another setup. State any additional requirements up front.

### Keep a walkthrough focused

Choose one path through the task. Omit steps the reader's setup already
takes care of. Introduce a concept when it helps the reader make a
decision or interpret a result. Link to alternatives where the paths
diverge.

Show what to do, what to expect and how to recover from likely problems.
Put warnings before the step that needs them. Finish with a way to check
the result and any steps needed to leave the system in a usable state.

## Developer-facing guides

Assume proficiency in the tools and languages involved. Explain the
z80ctrl interfaces and design choices the reader needs to understand.
Link to the source for implementation details.

Choose checks that can reveal distinct failures. Say what each one tests
and how to recognize a pass. Keep one-time investigations and results in
the relevant plan.

## Reference material

Make entries easy to scan and compare. Use consistent names, notation
and field order. Link to a guide for a worked example.

## Examples and transcripts

Use examples to show how to apply a principle or make a choice. Include
only the details that help readers follow the example. Verify it with the
equipment and inputs it specifies.

For interactive examples, include the prompts, commands and relevant
output in a code block. Show where control returns. Mark omitted output
with three ASCII periods (`...`) on a line by themselves.

For shell commands readers can copy, put only the commands in the code
block. Describe the expected output afterward.

## Layout and links

Keep Markdown readable on an 80-column terminal. Wrap prose and lists at
79 columns. Keep long URLs, commands and literal output intact. Allow
more room for developer documentation and wide reference tables.

Use reference-style links with descriptive text. Put definitions at the
end of the file. If related reading would interrupt a procedure, collect
the links after it.

## Blog posts and plans

Write new posts in `docs/drafts/`. Follow the [publishing workflow].
Authors can revise published posts. Agents need an [explicit request]
for each post they change.

Plans follow the [plan guidelines] and are exempt from this style guide.

[overview]: ../overview.md
[documentation index]: ../README.md
[task index]: ../guides/task-index.md
[Developer guides]: README.md
[Open plans]: plans/README.md
[Completed plans]: plans/complete/README.md
[sidebar]: ../mkdocs.yml
[site instructions]: build-docs.md#add-pages-to-the-site
[check links]: build-docs.md#check-documentation-changes
[publishing workflow]: build-docs.md#publish-a-blog-post
[explicit request]: agent-workflow.md#limit-a-task-to-specific-files
[plan guidelines]: plan-guide.md
