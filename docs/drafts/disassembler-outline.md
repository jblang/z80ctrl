# How the Z80 disassembler got 1,722 bytes smaller

**Article outline · In progress** · [Full disassembler draft](disassembler.md)

Write this for someone who has used `disasm` at the z80ctrl prompt and
wonders how much of the Z80 instruction set has to live in the AVR. The
fun part is how much of it fits in a few tables, and where the biggest
saving actually turned up.

## Open at the monitor

Use these two excerpts from the [assembled instruction fixture]. They
came from a host monitor run that matched all 694 instructions.

```text
0021d dd 7e 05    .~.  ld a, (ix+5)
```

```text
0019a dd e9       ..   jp (ix)
0019c fd e9       ..   jp (iy)
```

Both instructions have parentheses around IX. The load reads the next
byte to find out how far from IX to look. The jump already has its
destination in IX. If the disassembler reads a displacement for that
jump, it swallows the FD prefix on the next line and turns a jump
through IY into a jump through HL. That's a bug you can see from the
prompt. Use the [indexed decoding fixes] for the background.

## Show how much one opcode buys

- Take `DD 2A 34 12` apart. The ordinary 2Ah instruction loads HL from
  memory, DD selects IX, and the last two bytes supply the address. The
  result is `ld ix, (1234h)`. Change just 2Ah to 22h and the same
  template runs the load the other way, giving `ld (1234h), ix`.
- Show the pair side by side with its entry in the [opcode map]. Across
  the base, CB and ED maps, 36 three-byte templates and 288 bytes of
  lookup tables do the job. A separate table holds the words to print.
- Pick one spelling, such as `ld`. The high two bits of its token give
  the length minus one. The other six say which two-letter word to
  fetch. The decoder even gets to leave off the terminating zero.

## Where did the bytes go?

Give the reader a chance to guess what took up the most room before
showing the three [Rev 6 builds], all measured with the same settings.

| Rev 6 firmware      | Flash (bytes) | Static SRAM (bytes) |
| ------------------- | ------------: | ------------------: |
| Original decoder    |        88,420 |               3,865 |
| With decoding fixes |        88,552 |               3,865 |
| Optimized decoder   |        86,830 |               3,865 |

The fixes cost 132 bytes. The optimization recovered those and freed
another 1,590. Of the 1,722 bytes saved, eight came from the spellings
and their index, 224 from the opcode tables, and 1,116 from
`disasm_mem`, where GCC had inlined much of the decoder. Use the
[linked sizes] to explain that last figure. It includes the work of
turning opcodes into text as well as printing the listing.

Close with a choice. Sharing the two directions of a load saved
16 bytes of table data and cost ten bytes of code to reverse the
lookup. Was it worth keeping a special case for six bytes? The firmware
spends those six bytes so every wide table follows the same rule.
Readers who would have kept going can see the [experiment with both
versions].

## Material for the draft

- The [assembler comparison] reproduces the opening listing. The
  [verification record] also compares the corrected and optimized
  builds on 2,949,120 inputs and 177,586 lines of listing output.
- Choose a short excerpt from the linked AVR disassembly for the size
  comparison. Show which decoder operation the compiler put inside
  `disasm_mem`.
- For a single-step demonstration, use the [Rev 6 stepping results].
  Both indexed forms stopped at 0004h and the unindexed form at 0002h.

[assembled instruction fixture]: ../../firmware/test/fixtures/z80ops.asm
[indexed decoding fixes]: ../developer/plans/complete/firmware/disassembler-review.md#correctness
[opcode map]: ../../firmware/lib/util/disasm_opcodes.h
[Rev 6 builds]: ../developer/plans/complete/firmware/disassembler-size.md#measurement-method
[linked sizes]: ../developer/plans/complete/firmware/disassembler-size.md#where-the-bytes-went
[experiment with both versions]: ../developer/plans/complete/firmware/disassembler-size.md#named-lookup-tables
[assembler comparison]: ../developer/host-integration.md#check-the-assembler-listing
[verification record]: ../developer/plans/complete/firmware/disassembler-size.md#verification
[Rev 6 stepping results]:
  ../developer/plans/complete/builds-tests-and-documentation/interactive-host-console-and-debugger.md#indexed-cb-stepping
