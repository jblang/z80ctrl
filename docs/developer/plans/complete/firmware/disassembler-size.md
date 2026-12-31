# Z80 disassembler size and performance on Rev 6

**Complete · 2026-12-13.** Commit `81563a2` cut the corrected [decoder] by
1,722 bytes of flash. That recovers the 132 bytes spent on the correctness
fixes and frees 1,590 more. Static SRAM stayed at 3,865 bytes.

The [firmware architecture] guide links to the decoder, opcode map and tests. The
[full plan] has the complete account of each experiment.

## Outcome

Most of the saving is in `disasm_mem`, where the compiler inlines much of the
decoder. Its local stack frame fell from 341 to 56 bytes, partly from a
smaller read window. Commit `b7f2179` added the comparison with an assembler
listing.

These choices look odd without the measurements behind them.

| Choice | Reason |
| --- | --- |
| Templates shared across the base, CB and ED maps | Saved 172 bytes over the compact base tables. |
| Separate tables for loads and stores | Sharing them saves six bytes but needs a flag check on every wide lookup. |
| Independent spellings, with no overlapping words | Packed text ties words together, so one edit can move several tokens. |
| Explicit `NOINLINE` and `DISASM_INLINE` | GCC's own choices change after unrelated edits. |
| 16-byte read window | An opcode watch reads 16 bytes instead of 256, and it was the smallest build. |
| 32-bit listing addresses | A 16-bit cursor saves flash but prints the wrong address after FFFFh. |
| Hex printed during the read | Saves 14 flash bytes for 13 more stack bytes. |

## Design priorities

A wrong instruction length puts every later line of a listing out of sync. For
example, FFh is a valid −1 displacement in `DD 7E FF`, so a missing
displacement needs its own representation. Every candidate had to keep the
behavior of the corrected decoder, including the ED aliases and the listing
address at wraparound. After that, the priorities were these.

1. **Compiled size.** Count instructions, flash tables and library routines
   together. A smaller table can cost more in the code that reads it.
2. **Clear opcode definitions.** An editor can write
   `JP, Y_LOOKUP(CONDITION), WORD` in [disasm_opcodes.h] without calculating
   table addresses or packing token bits.
3. **Simple macros.** Keep layout details in [disasm.c]. Multiple passes over
   the same definitions are worth it when they produce compact tables, catch
   invalid entries and keep each opcode readable.

`OP_LIST` therefore takes complete instructions although the AVR reads
columns. Three lists of eight tokens would need a simpler macro, but an editor
would have to match entries across all three.

## Measurement method

Build the same target with the same features on each revision. These results
use stock Rev 6, AVR GCC 7.3.0, `-Os` and link-time optimization (LTO). Put
PlatformIO's `toolchain-atmelavr/bin` directory on `PATH` and run from the
repository root.

```sh
pio run -e rev6
elf=firmware/.pio/build/rev6/firmware.elf
avr-size "$elf"
avr-nm -S --size-sort "$elf"
avr-objdump -d "$elf"
```

Add `.text` and `.data` for flash, and `.data` and `.bss` for static SRAM.
Compare the linked symbols to locate a change, then check the instructions for
duplicated code, saved registers and stack allocation. LTO can move a helper
into its caller or specialize it for one set of arguments. Measure combined
changes too, because individual savings can overlap.

| Rev 6 build | Flash (bytes) | Δ flash vs previous | Static SRAM (bytes) | Δ SRAM |
| --- | ---: | ---: | ---: | ---: |
| Starting image (`b2945fe`) | 88,420 | — | 3,865 | — |
| Correctness fixes (`9ace449`) | 88,552 | +132 | 3,865 | +0 |
| Shared `NOINLINE` spelling (`c9f0e4d`) | 88,552 | +0 | 3,865 | +0 |
| Optimized decoder (`81563a2`) | 86,830 | −1,722 | 3,865 | +0 |

With only `FEAT_DISASM` disabled, the corrected build is 84,736 bytes and the
optimized build 84,740. The decoder therefore costs 3,816 and 2,090 bytes. The
four-byte difference comes from the [shared hex writer](#shared-hex-writer).

Below, **current** trials change one thing in the 86,830-byte build.
**Prototype** trials name their own starting image. All deltas are linked flash
bytes, and static SRAM stayed the same except where noted.

## Where the bytes went

A zero means that the separate symbol disappeared.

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

A Z80 opcode splits into `xx yyy zzz`. Eight conditional jumps differ only in
`y`, so one template covers all eight with a condition lookup. The same field
resolver handles the base, CB and ED maps.

These prototypes started from an 87,514-byte image with a 32-byte read window
and compact base tables.

| Alternative | Δ flash | What determined the result |
| --- | ---: | --- |
| Restore both full base tables | +120 | Removing 56 bytes of code required 176 more bytes of data. |
| Pack mnemonic and operands into 5, 6 and 5 bits | −16 | Unpacking and two translation tables consumed most of the saving. |
| Share templates within three tables of instruction triples | −146 | Repeated fields could use a common lookup. |
| Share templates across maps and simplify ED selection | −172 | Code fell by 156 bytes and data by 16. |
| Call four or six handlers through a switch | +30 to +54 | Each handler still had to resolve exceptions. |
| Dispatch through four, six or eleven function pointers | +58 to +170 | The best variant saved 184 bytes in the caller and added 242 elsewhere. |

The first pointer variant also used four bytes of static SRAM, until the caller
handled HALT. All eight dispatch variants passed the decoder host test.

## Named lookup tables

The flash layout in [disasm.c] uses 108 bytes for 36 three-field templates and
288 for lookup tables. A four-byte unit lets every table reference fit in one
byte. Eight short tables need four entries each. A two-entry pattern repeats so
that one indexing rule works for both sizes.

| Alternative | Starting image | Δ flash |
| --- | ---: | ---: |
| Separate narrow and wide arrays | 86,988 prototype | +40 |
| Eight entries in every table | 86,988 prototype | +22 |
| Named arrays in one `PROGMEM` structure, with both directions of LD | 86,988 prototype | −2 |
| Adjacent fields, indexed by `row * 3` | Current | +20 |
| Shared reversed LD pairs | Current | −6 |

The prototype was a flat 272-byte array with shared load and store pairs. Named
arrays also let the compiler renumber references when a table moves. With
three columns the loop advances by 36 instead of multiplying the row.

Sharing the LD pairs removes 16 data bytes and adds 10 code bytes. A flag in
the low bit of a wide table reference swaps adjacent entries by flipping the
low bit of `y`. The current build spends those six bytes to keep one indexing
rule for all wide tables, including `REG_Z`. The flag would also require every
wide reference to stay even. The shared variant matched on all 2,949,120
decoder inputs and 177,586 listing lines.

## Literal tables

Each word in the [spelling list][disasm_opcodes.h] is independent. The token
encodes its length and slot, so `append_literal` copies the exact bytes without
searching for an end marker. The 123 spellings take 328 bytes.

- Calling `memcpy_P` and adding the length to the pointer costs six bytes more
  than the current character loop.
- From an 86,986-byte prototype, placing the four tables in one structure
  replaced eight bytes of pointers with four offsets. That saved four bytes and
  one flash read per lookup.
- An eight-bit offset within each table saved two more. The two offsets can add
  up to more than 255, so the decoder adds each to the pointer separately.

Tighter compression changes what an editor must know to modify one word.

| Alternative | Prototype baseline | Δ flash | Consequence |
| --- | ---: | ---: | --- |
| Mark the last character and scan for each word | 87,514 | −42 | Access time grows with the word's position. |
| Use five-bit characters for long words | 87,514 | +60 | Alphabet lookup and unpacking cost more than the data saved. |
| Overlap neighboring spellings | 87,156 | −96 | `nopopush` stores `nop`, `pop` and `push` at offsets 0, 2 and 4. |
| Minimize the overlapping pool | 87,156 | −98 | The pool used 245 bytes without constraints on register layout. |
| Overlap words, align register offsets and count length in the high bits | 87,156 | −176 | Register substitution shrank, but editing a word could move several tokens. |

The smallest complete packed-text prototype used 86,866 bytes. It wrapped
displayed addresses at 16 bits and its IX and IY groups had to stay 32 bytes
apart. A Python generator and a C macro list produced identical HEX files, but
an editor still had to know which characters the next word supplied. The
current image is 36 bytes smaller, keeps 32-bit addresses and accepts ordinary
strings. The two builds also differ in decoding and formatting.

## Operand formatting

One formatter handles both operand slots, an idea from [Bugz]. [z80-dis-tiny]
suggested trying masked rules, punctuation on tokens and arithmetic on prefix
values.

| Prototype change | Δ flash |
| --- | ---: |
| Share the signed decimal byte between JR, DJNZ and indexed operands | −12 to −14 in the opcode trials, −52 in the 86,980-byte packed prototype |
| Use one common IX/IY index (87,048 bytes) | −16 |
| Handle indirect jumps and displaced memory together (after the row above) | −12 |
| Reuse `MEM_HL` to mean “no register copy” for indexed CB (86,960 bytes) | −6 |
| Pass the output pointer first so GCC returns it in the same registers (shared-writer trial) | −10 |
| Calculate RST vectors instead of storing 27 bytes of strings (86,928 bytes) | +36 to +90 |
| Attach separators to tokens (86,928 bytes) | +128 or +144 |
| Scan masked rules (86,928 bytes) | +10 to +28 |
| Scan exact exceptions (86,928 bytes) | +36 |

### Shared hex writer

A local number formatter can remove `sprintf_P`, but it must print lowercase
operands and uppercase Intel HEX records. The [string utility] takes the letter
offset as a byte and returns the next output position.

| Configuration | Separate writers (bytes) | Shared writer (bytes) | Δ flash |
| --- | ---: | ---: | ---: |
| Stock Rev 6 | 87,074 | 87,048 | −26 |
| `FEAT_INTEL_HEX=0` | 84,492 | 84,496 | +4 |
| `FEAT_DISASM=0` | 84,736 | 84,740 | +4 |

With both features enabled, one 38-byte function replaced two of 40 bytes.
Passing the case cost 12 bytes in `bin_to_ihex` and four in the immediate
formatter. With only one feature there is no duplicate to remove.

Three source forms matter in the current build.

- The order of immediate tokens encodes width and parentheses. A separate byte
  counter costs six more bytes.
- Replacing the literal and relative tests with `token < BYTE` costs 118.
- Writing `*output = value` and returning `output + 1` lets GCC emit
  post-increment stores. `*output++ = value` with `return output` costs 22.

## Disassembler inlining

AVR GCC can change its inlining after an unrelated edit to the caller. A change
that shortens a helper can duplicate it in the image, so measure the helper and
its callers.

These prototypes tested all 64 combinations of `noinline` on six functions in
three table layouts. The last row is a separate control. Totals are linked
flash bytes.

| Policy | Separate lookups | Adjacent fields | Columns |
| --- | ---: | ---: | ---: |
| Compiler defaults | 87,142 | 87,112 | 87,108 |
| Keep the operand writer separate | 87,124 | 87,096 | 87,092 |
| Also keep register substitution separate | 87,116 | 87,138 | 87,134 |
| Disable all decoder inlining | 87,258 | 87,324 | 87,316 |

Keeping register substitution separate saved eight bytes with separate lookups
but cost 42 with either loop layout. Adding `noclone` cost 22 to 32 bytes. Even
the number formatter depended on inlining. Replacing `sprintf_P` took the
87,142-byte build to 87,184 with compiler defaults, or 87,086 with the operand
and immediate helpers kept separate.

The current build uses `NOINLINE` on `append_operand`, `append_literal` and
`disasm_next_byte`. It uses `DISASM_INLINE` on small decoding and formatting
helpers. `apply_index_prefix` has a plain `inline` hint.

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

The extra annotations keep the measured choices at no cost, but they can change
the result of an edit. Three explicit field calls cost only 48 bytes with just
the operand annotation. Repeat these comparisons after changing the toolchain
or reorganizing the decoder.

## Memory reads and stack use

An [opcode watch] disassembles one instruction of at most seven bytes. A
16-byte window cuts its bus traffic from 256 bytes to 16 and lets successive
instructions in a listing share a read. Long listings need more refills.

The local frame is the space reserved in the `disasm_mem` prologue, without
saved registers and calls.

| Window (bytes) | Flash (bytes) | Δ flash vs 16 bytes | Local frame (bytes) |
| ---: | ---: | ---: | ---: |
| 16 | 86,830 | +0 | 56 |
| 32 | 86,884 | +54 | 72 |
| 256 | 86,984 | +154 | 296 |

From an 87,250-byte prototype with a 16-byte window, these alternatives were
rejected.

- Reading seven bytes for every instruction saved 24 bytes but kept fetching
  the same memory.
- Moving all listing state to static storage saved two flash bytes for 46 bytes
  of SRAM. Moving only the output buffer cost 20 flash bytes and 24 of SRAM.
- A 16-bit display cursor, with streamed hex and deferred register lookup,
  saved 48 bytes. A seven-byte instruction at FFFFh would then put the next
  line at `00006`. The [listing contract] requires `10006`, although the bus
  reads address 0006h.
- Narrowing the count as well saved 66 bytes in total but cut long ranges
  short.

### Printing during a read

Printing each byte in `disasm_next_byte` avoids a second pass over the
instruction. If an instruction crosses a refill boundary, part of its hex
column prints before the next memory read. The call to `printf_P` is also
deeper when `append_operand` requests an immediate.

| Listing design | Flash (bytes) | Local frame (bytes) | Stack through `printf_P` entry (bytes) |
| --- | ---: | ---: | ---: |
| Buffered prototype before the column and state layout changes | 86,892 | 55 | 81 |
| Current layout with hex printed after decoding | 86,844 | 56 | 82 |
| Current layout with hex printed in the callback | 86,830 | 56 | 95 |

The 95 bytes are 56 local, 29 saved registers, four of arguments and six of
return addresses. They exclude callers of `disasm_mem`, work inside `printf_P`
and interrupts. Later [board measurements] at `6f6b567` found a peak of 755
bytes for the whole listing, including those callers.

## Verification

The [regular tests][listing contract] check the decoder's text, length, input
consumption, output bounds and listing addresses. The [bus mock] checks
instruction boundaries across debugger stops. The [assembler comparison]
matched 694 instructions, including addresses, bytes, ASCII and text.

Separate host comparisons ran the corrected and optimized builds on the same
input under AddressSanitizer and UndefinedBehaviorSanitizer.

| Comparison | Scope and result |
| --- | --- |
| 2,949,120 instruction inputs | All 15 chains of zero to three DD or FD prefixes × three maps × 256 opcodes × 256 data patterns. Text, length, terminator, guard byte and input consumption matched. |
| 177,586 listing lines | Identical output for long ranges, single instructions, reversed bounds, 16-bit bus wrap and 32-bit listing wrap. |
| Reads for those listings | 1,043 reads of 256 bytes in the corrected build and 14,794 reads of 16 bytes in the optimized build. |

One-off checks covered specific risks in the prototypes.

- A stepping harness connected a [Z80 core] to the debugger through mocked bus
  signals. Both index prefixes, 256 displacements and 256 CB opcodes gave
  131,072 cases. Each reached the following NOP at 0004h.
- Table and listing variants matched on 99,776 lines. Another 196,848 command
  comparisons covered bounds, default ranges and diagnostics.
- Opcode checks covered 3,820 more cases across the three maps, 698 Bugz cases
  and 700 assembled z80-dis-tiny cases, after normalizing notation.

The [Rev 6 serial tests] confirmed that the opcode watch displayed the complete
instruction and one step reached the following NOP.

[decoder]: disassembler-review.md
[firmware architecture]: ../../../firmware-architecture.md#handlers-and-matching-tests
[full plan]: https://github.com/jblang/z80ctrl/blob/af6af7ee1049e06b10f9e85bcf66216cee62d32e/docs/developer/plans/complete/firmware/disassembler-size.md
[disasm_opcodes.h]: ../../../../../firmware/lib/util/disasm_opcodes.h
[disasm.c]: ../../../../../firmware/lib/util/disasm.c
[Bugz]: https://github.com/retro-vault/bugz
[z80-dis-tiny]: https://github.com/gp48k/z80-dis-tiny
[string utility]: ../../../../../firmware/lib/util/strutil.h
[opcode watch]: ../../../../reference/monitor-commands.md#execution-and-debugging
[listing contract]: ../../../../../firmware/test/disasm_mock_test.c
[board measurements]: disassembler-and-file-service-measurements.md
[bus mock]: ../../../../../firmware/test/io_mock_test.c
[assembler comparison]: ../../../host-integration.md#check-the-assembler-listing
[Z80 core]: https://github.com/floooh/chips/blob/7ef8776f637a6424ac615da64de6b968b06de791/chips/z80.h
[Rev 6 serial tests]: ../builds-tests-and-documentation/interactive-host-console-and-debugger.md#indexed-cb-stepping
