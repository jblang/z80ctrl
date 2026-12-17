# Z80 disassembler size and performance on Rev 6

**Complete.** Commit `81563a2` reduced the size of the corrected
[decoder](disassembler-review.md). Commit `b7f2179` added the assembler
listing comparison.

The optimized firmware uses **1,722 fewer bytes of flash** than the
corrected decoder. That recovers the 132 bytes spent on correctness
and frees **1,590 bytes** relative to the starting image.
Static SRAM stays at 3,865 bytes. Most of the saving is in `disasm_mem`,
where the compiler inlines much of the decoder. A smaller read window
helps cut its local stack frame from 341 to 56 bytes.

The [developer guide](../../../monitor-implementation.md#z80-disassembler) links
to the decoder interface, opcode map and tests. This record explains how to measure a change and
which alternatives are worth revisiting.

- [Design priorities](#design-priorities) and [measurement method](#measurement-method)
- [Where the bytes went](#where-the-bytes-went)
- [Opcode families](#opcode-families), [named lookup tables](#named-lookup-tables) and [literal tables](#literal-tables)
- [Operand formatting](#operand-formatting) and [disassembler inlining](#disassembler-inlining)
- [Memory reads and stack use](#memory-reads-and-stack-use) and [verification](#verification)

## Design priorities

A wrong instruction length can put every subsequent line of a listing
out of sync. For example, FFh is a valid −1 displacement in `DD 7E FF`.
A missing displacement needs a separate representation so `DD E9`
leaves the next byte untouched. The debugger also has to recognize the
first opcode fetch after an indexed CB instruction. The corrected
decoder and its tests establish the behavior every candidate must keep,
including the ED aliases and the listing address at wraparound.

For implementations that preserve that behavior, the priorities are
listed here from highest to lowest.

1. **Compiled code size.** Minimize the complete linked Rev 6 image.
   Count instructions, flash tables and library routines together. A
   smaller table can cost more in the code needed to read it.
2. **Clarity of expression for opcode definitions.** Keep instruction
   families recognizable in [disasm_opcodes.h](../../../../../firmware/lib/util/disasm_opcodes.h).
   An editor can write `JP, Y_LOOKUP(CONDITION), WORD` or one instruction
   per line without calculating table addresses or packing token bits.
3. **Simplicity of compile-time code (macros).** Keep layout details in
   [disasm.c](../../../../../firmware/lib/util/disasm.c). Multiple passes over the
   same definitions are worth the complexity when they produce compact
   tables, catch invalid entries and keep each opcode readable.

These priorities explain why `OP_LIST` accepts complete instructions
even though the AVR reads columns. The preprocessor does the
transposition at build time. A simpler macro could take three lists
of eight tokens, but an editor would have to match entries across all
three lists to read a single instruction.

One deliberate exception to minimizing flash is the choice to keep
separate lookup tables for loads and stores. The alternative of
[sharing the two directions of LD](#named-lookup-tables) saves six
more bytes at the cost of a flag check on every wide lookup.

## Measurement method

Build the same target with the same feature settings on each revision.
These measurements use stock Rev 6, AVR GCC 7.3.0, `-Os` and link-time
optimization (LTO). The AVR tools are in PlatformIO's
`toolchain-atmelavr/bin` directory. With that directory on `PATH`, run
from the repository root.

```sh
pio run -e rev6
elf=firmware/.pio/build/rev6/firmware.elf
avr-size "$elf"
avr-nm -S --size-sort "$elf"
avr-objdump -d "$elf"
```

Add `.text` and `.data` for flash, and `.data` and `.bss` for static
SRAM. The latter excludes stack and heap. Compare the linked symbols
to locate a change, then check the AVR instructions for duplicated code,
saved registers and stack allocation. LTO can move a helper into a
caller or specialize it for one set of arguments.

| Rev 6 build | Flash (bytes) | Δ flash vs previous | Static SRAM (bytes) | Δ SRAM |
| --- | ---: | ---: | ---: | ---: |
| Starting image (`b2945fe`) | 88,420 | — | 3,865 | — |
| Correctness fixes (`9ace449`) | 88,552 | +132 | 3,865 | +0 |
| Shared `NOINLINE` spelling (`c9f0e4d`) | 88,552 | +0 | 3,865 | +0 |
| Optimized decoder (`81563a2`) | 86,830 | −1,722 | 3,865 | +0 |

The fixes and annotation cleanup produce identical HEX files. The
integration fixture and documentation also leave the optimized HEX
unchanged.

To isolate what enabling the feature costs, rebuild each version with
only `FEAT_DISASM` disabled. The corrected build drops to 84,736 bytes
and the optimized build to 84,740. Enabling the decoder therefore costs
3,816 and 2,090 bytes respectively. The difference between the 1,726
bytes saved within the feature and the 1,722 saved overall comes from
four extra bytes in the [shared hex writer](#shared-hex-writer) when
only Intel HEX uses it.

The comparisons below use two kinds of evidence. **Current** trials
change one thing in the 86,830-byte build. **Prototype** trials name
their own starting image and answer a particular design question.
All deltas are linked flash bytes unless labeled otherwise. Static
SRAM stayed at 3,865 bytes (+0) except where noted.

To test a new idea, compare it with an unchanged build, check the
generated code and repeat the [behavior tests](#verification).
Then measure the combined changes. Individual savings can overlap.

## Where the bytes went

These are the parts of the linked image that changed between the
corrected and optimized builds. A zero means the separate symbol
disappeared. For instance, the new decoder performs register substitution
inside the caller.

| Code or data | Corrected (bytes) | Optimized (bytes) | Δ flash |
| --- | ---: | ---: | ---: |
| `disasm_mem` including inlined decoding and listing | 1,790 | 674 | −1,116 |
| Opcode tables | 620 | 396 | −224 |
| Separate triple lookup and register substitution | 132 | 0 | −132 |
| Operand formatting | 324 | 228 | −96 |
| `sprintf_P` wrapper | 96 | 0 | −96 |
| `disasm_next_byte` | 154 | 118 | −36 |
| Format strings and alignment | 46 | 34 | −12 |
| Spellings and their index | 340 | 332 | −8 |
| Literal copy routine | 66 | 58 | −8 |
| `cli_disasm` | 166 | 162 | −4 |
| `bin_to_ihex` and hex byte writer | 176 | 186 | +10 |
| **Changed parts** | **3,910** | **2,188** | **−1,722** |

## Opcode families

A Z80 opcode splits into `xx yyy zzz`. Eight conditional jumps differ
only in `y`, so a template can express all eight with one condition
lookup. Applying the same idea across the base, CB and ED maps lets one
field resolver handle all three. Some instructions need an extra flash
read, but much of the code for individual opcode groups disappears.

**Prototype comparison.** These trials used a 32-byte read window and
an 87,514-byte image with compact base tables. Each alternative used
the same spellings and listing code.

| Alternative | Δ flash | What determined the result |
| --- | ---: | --- |
| Restore both full base tables | +120 | Removing 56 bytes of code required 176 more bytes of data. |
| Pack mnemonic and operands into 5, 6 and 5 bits | −16 | Unpacking and two translation tables consumed most of the saving. |
| Share templates within three tables of instruction triples | −146 | Repeated fields could use a common lookup. |
| Share templates across maps and simplify ED selection | −172 | Code fell by 156 bytes and data by 16. |
| Call four or six handlers through a switch | +30 to +54 | Each handler still had to resolve exceptions. |
| Dispatch through four, six or eleven function pointers | +58 to +170 | The best variant saved 184 bytes in the caller and added 242 elsewhere. |

The first pointer variant also used four bytes of static SRAM for a
HALT result and padding. Handling HALT in the caller removed that cost.
All eight dispatch variants passed the decoder host test.

## Named lookup tables

The [flash layout](../../../../../firmware/lib/util/disasm.c)
uses 108 bytes for 36 three-field templates and 288 for lookup tables.
A four-byte unit lets every table reference fit in one byte.
Eight short tables need only four entries each. A two-entry pattern
repeats twice so the same indexing rule works for both.

**Prototype comparison.** A flat 272-byte lookup array with shared
load/store pairs gave an 86,988-byte image. Separate narrow and wide
arrays cost 40 more bytes. Giving every table eight entries cost 22.
Named arrays in one `PROGMEM` structure saved two bytes overall.
Storing both directions of LD added 16 data bytes, while handling
`REG_Z` in the common loop and simplifying the lookup saved 18 code
bytes. Using `offsetof` also lets the compiler renumber references
when a table moves.

**Current comparison.** Storing adjacent fields and indexing each
row by `row * 3` costs 20 bytes. With three columns the loop advances
by 36 instead. This changes the access code and leaves all 108 template
bytes available for the same fields.

Sharing just the reversed LD pairs in the current layout gives
**86,824 bytes (−6)**. The source and destination share an eight-entry
array in each of the base and ED maps. A flag in the low bit of a wide
table reference exchanges adjacent entries by flipping the low bit of
`y`. Removing 16 data bytes adds 10 code bytes. The current build
spends those six bytes to keep one indexing rule for all wide tables,
including `REG_Z`. The flag would also require all wide references to
stay even. The opcode definitions read the same either way.
The shared variant matched the retained version on all 2,949,120
decoder inputs and 177,586 listing lines in the [host comparisons](#verification).

## Literal tables

The [spelling list](../../../../../firmware/lib/util/disasm_opcodes.h) keeps
each word independent. The token encodes its length and slot, so
`append_literal` can copy exactly the required bytes without searching
for an end marker. The 123 spellings take 328 bytes.

**Current comparison.** A character loop advances the output pointer
as it reads flash. Calling `memcpy_P` and adding the length to the
pointer costs six extra bytes.

**Prototype comparisons.** With four independent tables and pointers,
the image used 86,986 bytes. Placing the tables in one structure let
four byte offsets (0, 20, 72 and 228) replace eight bytes of pointers.
This saved four bytes and one flash read per lookup. Using an eight-bit
offset within each table saved two more bytes. The sum of the two
offsets can exceed 255, so the decoder adds each to the pointer separately.

More aggressive compression changes what an editor must know to
modify one word.

| Alternative | Prototype baseline | Δ flash | Consequence |
| --- | ---: | ---: | --- |
| Mark the last character and scan for each word | 87,514 | −42 | Access time grows with the word's position. |
| Use five-bit characters for long words | 87,514 | +60 | Alphabet lookup and unpacking cost more than the data saved. |
| Overlap neighboring spellings | 87,156 | −96 | `nopopush` stores `nop`, `pop` and `push` at offsets 0, 2 and 4. |
| Minimize the overlapping pool | 87,156 | −98 | The pool used 245 bytes without constraints on register layout. |
| Overlap words, align register offsets and count length in the high bits | 87,156 | −176 | Register substitution shrank, but editing a word could move several tokens. |

The smallest complete packed-text prototype used 86,866 bytes.
Its IX and IY groups had to stay 32 bytes apart, and its listing
wrapped displayed addresses at 16 bits. A Python generator and a C
macro list of individual characters produced identical HEX files with
a 248-byte pool. The C version still required an editor to know which
characters the next word supplied. The current image is 36 bytes
smaller overall, preserves 32-bit addresses and accepts ordinary
strings. The two builds also differ in their decoding and formatting
code, so the 36 bytes measure the complete designs.

## Operand formatting

Separating operand selection from printing lets one formatter handle
both operand slots. [Bugz](https://github.com/retro-vault/bugz) suggested
this separation. [z80-dis-tiny](https://github.com/gp48k/z80-dis-tiny)
suggested trying masked rules, punctuation on tokens and arithmetic
on prefix values.

- **Signed displacements.** JR and DJNZ print a signed decimal byte.
  The same code prints the displacement in indexed memory operands,
  with a mandatory sign even for zero. Sharing saved 12 to 14 bytes
  in the opcode table trials and 52 in the 86,980-byte packed-text
  prototype. Separate handling of immediate hex values preserved the
  larger saving.
- **Register substitution.** In a prototype with the shared hex writer
  (87,048 bytes), one common IX/IY index saved 16 bytes. Handling
  indirect jumps and displaced memory together saved another 12.
  Distinct jump tokens still prevent a displacement read. For indexed
  CB, reusing `MEM_HL` to mean “no register copy” saved six bytes in
  a separate 86,960-byte build.
- **Output cursor.** Passing the output pointer first lets AVR GCC
  return it in the same register pair. Changing the internal helpers
  saved ten bytes in the shared-writer trial. Giving `disasm` and
  `disasm_ctx` the same argument order left the HEX unchanged.
- **Computed spellings.** On the 86,928-byte packed prototype,
  calculating RST vectors removed 27 bytes of strings but grew the
  image by 36 to 90 bytes. Attaching separators to tokens added 128
  or 144 bytes. Scanning masked rules added 10 to 28 bytes and
  scanning exact exceptions added 36.

### Shared hex writer

A local number formatter can remove `sprintf_P`, but it must still
print lowercase operands and uppercase Intel HEX records. The
[string utility](../../../../../firmware/lib/util/strutil.h) accepts the
letter offset as a byte and returns the next output position.

**Prototype comparison.** This isolates the choice between two
specialized writers and one shared writer under three feature settings.

| Configuration | Separate writers (bytes) | Shared writer (bytes) | Δ flash |
| --- | ---: | ---: | ---: |
| Stock Rev 6 | 87,074 | 87,048 | −26 |
| `FEAT_INTEL_HEX=0` | 84,492 | 84,496 | +4 |
| `FEAT_DISASM=0` | 84,736 | 84,740 | +4 |

With both features enabled, two 40-byte functions became one 38-byte
function. Passing the case cost 12 bytes in `bin_to_ihex` and four in
the immediate formatter. That leaves a 26-byte saving. With only one
feature enabled there is no duplicate code to remove.

**Current comparisons.** Immediate token order encodes width and
parentheses. A separate byte counter costs six more bytes. Replacing
the literal and relative tests with `token < BYTE` costs 118.
Writing `*output = value` and returning `output + 1` lets GCC emit
post-increment stores. Writing `*output++ = value` and returning
`output` instead costs 22 bytes in the linked image.

## Disassembler inlining

AVR GCC can change its inlining decisions after an unrelated edit to
the caller. A source change that shortens a helper can duplicate it
in the image. Measure both the helper and its callers before deciding
whether to keep a change.

**Prototype comparison.** Testing all 64 combinations of `noinline`
on six functions in each of three layouts showed which choices
depended on table access. The six functions handled field resolution,
immediates, operands, register substitution, template selection and
the public context decoder. These are linked flash totals in bytes.
The last row is a separate control with inlining disabled throughout
the decoder.

| Policy | Separate lookups | Adjacent fields | Columns |
| --- | ---: | ---: | ---: |
| Compiler defaults | 87,142 | 87,112 | 87,108 |
| Keep the operand writer separate | 87,124 | 87,096 | 87,092 |
| Also keep register substitution separate | 87,116 | 87,138 | 87,134 |
| Disable all decoder inlining | 87,258 | 87,324 | 87,316 |

Keeping the operand writer separate helped in all three layouts.
Keeping register substitution separate saved eight more bytes with
separate lookups but cost 42 with either loop layout. Adding `noclone` prevented
useful specialization and cost 22 to 32 bytes. Even the choice of
number formatter depended on inlining. Replacing `sprintf_P` with
one manual implementation took the 87,142-byte build to 87,184
with compiler defaults, or 87,086 with both operand and immediate
helpers kept separate.

**Current comparisons.** The optimized AVR build uses `NOINLINE` on
`append_operand`, `append_literal` and `disasm_next_byte`. It uses
`DISASM_INLINE` on small decoding and formatting helpers, including
both numeric formatters. `apply_index_prefix` has a plain `inline` hint.

| Change from 86,830 bytes | Δ flash |
| --- | ---: |
| Keep only the explicit `NOINLINE` on `append_operand` | +0 |
| Let GCC choose for `append_operand` | +38 |
| Force `append_literal` inline | +122 |
| Keep `append_immediate` separate | +26 |
| Keep `append_displacement` separate | +98 |
| Keep `substitute_register` separate | +10 |
| Force `apply_index_prefix` inline | +2 |
| Replace the field loop with three explicit calls | +122 |

The extra annotations preserve the measured choices at no size cost.
They can still change the result of an edit. For example, three
explicit field calls cost only 48 extra bytes with just the operand
annotation. The loop wins under both policies. Repeat these comparisons
when changing the toolchain or reorganizing the decoder.

## Memory reads and stack use

An [opcode watch](../../../../reference/monitor-commands.md#execution-and-debugging)
disassembles a single instruction. Even the longest supported
instruction consumes at most seven bytes. A 16-byte window cuts a
watch from 256 bytes of bus traffic to 16 while letting successive
instructions in a listing share a read. Long listings need more
refills. The host comparison below measures this tradeoff.

**Current comparisons.** Each variant changes only the window size.
The local frame is the space reserved in the `disasm_mem` prologue,
excluding saved registers and calls. The corrected build with its
original buffers reserved 341 bytes.

| Window (bytes) | Flash (bytes) | Δ flash vs 16 bytes | Local frame (bytes) |
| ---: | ---: | ---: | ---: |
| 16 | 86,830 | +0 | 56 |
| 32 | 86,884 | +54 | 72 |
| 256 | 86,984 | +154 | 296 |

**Prototype comparisons.** With shared opcode rows and a 16-byte
window (87,250 bytes), reading seven bytes for every instruction saved
24 bytes but repeatedly fetched the same memory. Moving all listing
state to static storage saved two flash bytes at a cost of 46 bytes of
static SRAM. Moving only the output buffer added 20 flash bytes and
24 static SRAM bytes.

Address width matters independently of bus width. A prototype that
also streamed hex and deferred register lookup saved 48 bytes by
combining those changes with a 16-bit display cursor. A seven-byte
instruction at FFFFh would then put the next line at `00006`.
The [listing contract](../../../../../firmware/test/disasm_mock_test.c)
requires `10006`, even though the bus reads address 0006h. Narrowing
the count as well saved 66 bytes in total but truncated long ranges.

### Printing during a read

Printing each byte in `disasm_next_byte` avoids a second pass over
the instruction. The callback also builds the ASCII column. If an
instruction crosses a refill boundary, part of its hex column prints
before the next memory read.

The cost is a deeper call to `printf_P` when `append_operand` requests
an immediate. The table counts stack bytes from entry to `disasm_mem`
through entry to `printf_P` on the deepest such path.

| Listing design | Flash (bytes) | Local frame (bytes) | Stack through `printf_P` entry (bytes) |
| --- | ---: | ---: | ---: |
| Buffered prototype before the column and state layout changes | 86,892 | 55 | 81 |
| Current layout with hex printed after decoding | 86,844 | 56 | 82 |
| Current layout with hex printed in the callback | 86,830 | 56 | 95 |

The layout changes account for one extra byte of stack. Streaming
alone saves 14 flash bytes and adds 13 stack bytes. The combined
increase over the buffered prototype is 14 stack bytes. The 95 bytes
include 56 local bytes, 29 saved registers, four argument bytes and
six bytes of return addresses. This excludes callers of `disasm_mem`,
work inside `printf_P` and interrupts. Peak stack use and elapsed time
on a board remain unmeasured.

## Verification

The [regular tests](../../../monitor-implementation.md#z80-disassembler) check
the decoder's text, length, input consumption, output bounds and
listing addresses. They cover all signed displacements and byte and
word immediate values. The [bus mock](../../../../../firmware/test/io_mock_test.c)
checks instruction boundaries across debugger stops. The
[assembler comparison](../../../host-integration.md#check-the-assembler-listing)
matched 694 instructions, including addresses, bytes, ASCII and text.

Separate host comparisons checked the corrected and optimized builds
directly under AddressSanitizer and UndefinedBehaviorSanitizer.
The harnesses accounted for the new position of the output buffer in
`disasm_ctx` and used the same input for each version.

| Comparison | Scope and result |
| --- | --- |
| 2,949,120 instruction inputs | All 15 chains of zero to three DD or FD prefixes × three maps × 256 opcodes × 256 data patterns. Text, length, terminator, guard byte and input consumption matched. |
| 177,586 listing lines | Identical output for long ranges, single instructions, reversed bounds, 16-bit bus wrap and 32-bit listing wrap. |
| Reads for those listings | 1,043 reads of 256 bytes in the corrected build and 14,794 reads of 16 bytes in the optimized build. |

Additional experiments checked specific risks in the prototypes.
These one-off comparisons are separate from the regular suite.

- The stepping harness connected the [Z80 core](https://github.com/floooh/chips/blob/7ef8776f637a6424ac615da64de6b968b06de791/chips/z80.h)
  to the debugger through mocked bus signals. Both index prefixes,
  256 displacements and 256 CB opcodes gave 131,072 cases. Each
  reached the following NOP at 0004h.
- Table and listing variants matched on 99,776 lines. Another 196,848
  command comparisons covered bounds, default ranges and diagnostics.
- Opcode checks covered 3,820 additional cases across the three maps,
  698 Bugz cases and 700 assembled z80-dis-tiny cases. The comparisons
  normalized accumulator and port notation, parity names and relative
  targets.

The [Rev 6 serial tests](../builds-tests-and-documentation/interactive-host-console-and-debugger.md#indexed-cb-stepping)
confirmed that the opcode watch displayed the complete instruction and
one step reached the following NOP.
