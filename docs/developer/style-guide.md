# Documentation style guide

Start with what the reader wants to do and what they already have. A reader
who wants to boot CP/M from the prepared card can start at the monitor.
A reader building a different ROM needs the toolchain and memory map.
Give each a direct route to the first useful step.

For examples of the project's voice, read the [writing samples](writing-samples.md).
For C and assembly, follow the [coding style guide](coding-style.md).

## Choose a home for the information

| Reader's question | Where to answer it |
| --- | --- |
| What can I do with this board? | The [overview](../overview.md) introduces capabilities and helps readers choose between them. |
| Where do I start? | The [documentation index](../README.md) introduces each section. The [task index](../guides/task-index.md) links directly to individual user tasks. Point contributors to the [developer guide](README.md) for build and test work. |
| How do I use it? | In `docs/guides/`, walk through a task with the supplied software. Include likely problems and how to recover. |
| How do I install or customize the firmware? | The [installation guide](../guides/firmware-installation.md) covers upgrades, feature switches and configuration for specific boards. |
| How do I choose, assemble or connect boards? | Use [hardware guides](../hardware/getting-started.md) for board selection, wiring, assembly and physical checks before use. |
| Which values can I use? | Put full [command syntax](../reference/monitor-commands.md), [jumper settings](../reference/classic-jumpers.md), [register conventions](../reference/guest-assembly.md) and [wire layouts](../reference/dma-and-byte-io.md) in `docs/reference/`. |
| How does it work, and how can I change or test it? | Use `docs/developer/` for architecture, implementation, building components from source, regression tests, hardware validation and release checks. Give independent tasks their own pages. |
| What work is proposed or already tried? | Use [open plans](plans/README.md) for agreed work and [completed plans](plans/complete/README.md) for decisions and results. Keep current procedures in the guides. |
| Where can I tell the story of a project? | Write in `docs/drafts/` and follow the [blog publishing workflow](build-docs.md#publish-a-blog-post) when ready. |

## Organizing the documentation

- Open the project README with one sentence about what z80ctrl is. Give each
  important capability a short bullet of its own, link to the relevant guide,
  and keep the getting-started links together.
- Open the documentation README with a short introduction. Give each section
  a bullet explaining what readers will find there and linking into it.
- Keep the detailed task index on its own guide page. Start each bullet with
  a verb, give it one task, and link directly to the relevant section. Break
  up long lists under headings readers would look for, such as “Files and
  serial transfers” or “Debugging.”

When moving a page or section, update incoming links, the task index and
the [sidebar](../mkdocs.yml) to point directly to the new location. Follow
the [site instructions](build-docs.md#add-pages-to-the-site) for new pages
and [check links](build-docs.md#check-documentation-changes) from the root.

## Terminology

Use RCBus for both the bus and the wider ecosystem. In new documentation,
describe z80ctrl and compatible hardware as “RCBus-compatible.” Use RC2014
when naming a specific product, such as the RC2014 Backplane Pro, or a
named resource, such as the RC2014 discussion group.

Use the names readers see at the prompt. For example, show `mount B: WORK.DSK`
and call the drive `B:` throughout the walkthrough. Explain numeric drive IDs
in the protocol reference where a caller needs them. Use placeholders for
serial ports.

## User-facing guides

Write in a conversational but concise tone similar to K&R. Use the
[handwritten CP/M introduction](writing-samples.md#introducing-a-feature)
and the [early blog posts](../blog/README.md) as models. Give background
where it helps readers understand the task. Once the introduction explains
where a disk collection came from, move on to choosing a disk and booting it.

Explanatory paragraphs are fine but should generally be kept short enough
to quickly read and understand without losing one's place. If a paragraph
is presenting options or ordered steps, prefer lists. If a table would
make the information easier for a human to parse, use one.

### Keep a walkthrough focused

Assume the stock Rev 6 firmware and prepared SD card unless the task needs
another setup. Omit steps the package already takes care of. Show what to
try, what readers should see, what the result means and how to finish
safely. Keep essential warnings beside the relevant step.

- **Boot RomWBW.** Name the required companion board and show how to find
  the disk number, choose a slice and [share a file](../guides/romwbw.md#share-sd-card-files-with-cpnet).
  Leave alternative bank layouts and ROM builds in the [port guide](romwbw-port.md).
- **Try an AltairZ80 disk.** [Run the supplied factorial program](../guides/altairz80-disk-images.md#run-a-program-from-the-second-disk)
  and show the result. Recompiling it to test whether a write survives a
  reboot belongs in [hardware validation](hardware-validation.md#rebuild-a-program-on-the-second-disk).
- **Connect an SPI peripheral.** Keep the [idle select check](../hardware/io-expander.md#reserve-populated-spi-headers)
  with the wiring instructions. Link to [firmware configuration](../guides/firmware-installation.md#reserve-spi-chip-selects)
  and keep [transaction timing checks](hardware-validation.md#check-one-spi-transaction)
  in the developer guide.
- **Write a native program.** The [assembly walkthrough](../guides/native-programming.md#write-a-first-program)
  explains the load address because the reader must set it. Link to the
  [library reference](../reference/guest-assembly.md) for the full interface.

### Layout and links

Write for someone reading the Markdown on an 80-column z80ctrl terminal.
Wrap prose and lists at 79 columns. Keep a long URL, command, or line of
literal output intact if wrapping would break it. Developer guides have more
latitude. Consider wide reference tables separately when reviewing layout.

Use reference-style links. Link words that read naturally in the sentence,
such as “Copy the files from the [Rev 6 package].” Put the link definitions
at the end of the file. If related reading would interrupt a procedure, put
those links in a short list after it.

### Examples and transcripts

Verify examples with the equipment and inputs they specify.

For interactive monitor, CP/M, and BASIC examples, prefer full transcripts
in a code block. Include the prompts so readers can see where to type each
command and when control returns to the monitor. If you skip a long stretch
of unrelated output, mark it with three ASCII periods (`...`) on a line by
themselves. Explanatory paragraphs or sentences can be interleaved with
the code blocks.

For host shell commands that readers will copy and run, put just the
commands in the code block. Describe any expected output afterward.

## Developer-facing guides

Use the same tone as a user guide. Assume proficiency in the target
language (C for firmware, Z80 assembly for guest software). Explain
z80ctrl-specific concepts, interfaces and implementation. Give independent
tasks their own pages and link to them from the [developer guide](README.md).

## Reference material

Write in a terse, matter-of-fact style. Prefer tables and lists to walls
of text.

## Blog posts

Keep historical articles as published. After the publication date, repair
only broken link destinations. Append a dated note explaining which link
changed and why. See [how to publish a post](build-docs.md#publish-a-blog-post).

## Plans

Use the [plan guidelines](plans/README.md#how-to-keep-a-plan) and the agent's
planning skill when applicable. Plans are exempt from this style guide.

[Rev 6 package]: ../../README.md#latest-development-build
