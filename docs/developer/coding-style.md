# Coding style

Use these conventions for Z80 assembly and C. For guides and reference
pages, follow the [documentation style guide](style-guide.md).

## Z80 assembly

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
the [guest test fixture](../../guest/test/test_fixture.asm) explains why it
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
Prefer short names for local variables in short functions. For larger
scopes, longer names are often justified. Name CLI handlers after the
primary command. In the [command table](../../firmware/src/cli_commands.h),
`copy` and its alias `cp` both use `cli_copy`.
Prefix exported function names. Static functions can skip the prefix.
