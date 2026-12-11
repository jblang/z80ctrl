# Style Guide

## General guidance

- Render links inline when they fit naturally into the flow of a paragraph.
- Related links that would disrupt the flow of a paragraph should be
  presented in a bullet list following the paragraph. Inline links should
  not be repeated in this list.

## User-facing guides

User guides should use a conversational but concise tone similar to K&R.
This excerpt from [cpm-on-fat.md](cpm-on-fat.md) was handwritten by the
author and should serve to further set the tone:

>The most convenient way to run CP/M programs on z80ctrl is to run
>them directly from the monitor. Simply copy the .COM and other
>supporting files from the program to a directory on your SD card and
>type the name of the program in the monitor. It will run with access
>to the files in that directory on the A: drive. Since CP/M doesn't
>support directories, you can only see the files in that directory,
>but it's possible to mount other directories on other drive letters
>(more on that later).

Explanatory paragraphs are fine but should generally be kept short enough
to quickly read and understand without losing one's place. If a paragraph
is presenting options or ordered steps, prefer lists. If a table would
make the information easier for a human to parse, use one.

For interactive monitor, CP/M, and BASIC examples, prefer full transcripts
in a code block. Include the prompts so readers can see where to type each
command and when control returns to the monitor. If you skip a long stretch
of unrelated output, mark it with three ASCII periods (`...`) on a line by
themselves. Explanatory paragraphs or sentences can be interleaved with
the code blocks.

For host shell commands that readers will copy and run, put just the
commands in the code block. Describe any expected output afterward.

Incidentally, this style guide is also starting out handwritten by
@jblang. Keep it that way unless explicitly told to modify it.

## Developer-facing guides

Developer-facing guides should maintain the same general tone as a user
guide and assume proficiency with the target programming language (C for
firmware, Z80 assembly for guest software). They should explain z80ctrl-
specific concepts, interfaces, and implementation rather than foundational
concepts.

## Reference material

Reference material should be written in a terse, matter of fact style.
Prefer tables and lists to walls of text.

## Plans

Plans written by agents should follow the style prescribed by the agent's
planning skill and are not bound by this style guide.

## Assembly Code

Short comments to the side of each assembly instruction that explain the
intent behind the code are welcome, but don't feel obligated to comment
every line. Obvious instructions that a Z80 programmer would understand
at a glance don't need further explanation. Prefer descriptive labels to
inscrutable ones explained in comments.

Use spaces for indentation. Line up labels, opcodes, operands and short
trailing comments with the surrounding code. Put a longer explanation on
its own line above the instructions it covers.

Introduce a callable routine with its purpose. Document the registers and
flags its caller relies on, including the meaning of success and failure.
Inside the routine, explain choices that are easy to miss. For example,
the [guest test fixture](../../guest/test_fixture.asm) explains why it
pops a saved result into BC so the flags from cleanup survive. In a test,
describe the observable behavior and how it restores any state it changes.

When adapting upstream assembly, keep its attribution and mark each local
code change with matching `; BEGIN z80ctrl: <purpose>` and
`; END z80ctrl: <purpose>` comments. Give both fences the same descriptive
name, as in the [ZSDOS runtime](../../guest/zsdos.asm).

Examples should be concise and implement only enough functionality to
illustrate the concept at hand.

## C code

Follow the style of an existing file when making edits. K&R is the
intended indentation style but exceptions may be made when warranted.
When creating new files, adopt the general style of neighboring files.
Prefer short names for local variables in short functions; for larger
scope, longer names are often justified. Name CLI handlers after the
primary command. In the [command table](../../firmware/src/cli_commands.h),
`copy` and its alias `cp` both use `cli_copy`.
Exported functions should have a prefix; static ones can skip it.
