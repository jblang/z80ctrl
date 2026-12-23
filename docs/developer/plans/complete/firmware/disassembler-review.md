# Disassembler review

**Complete · 2026-12-16.** Commit `9ace449` (December 12) corrected indexed
decoding and the debugger's instruction boundaries, at a cost of 132 flash
bytes. The [Rev 6 serial tests] confirmed the boundaries for IX, IY and
unindexed CB operations.

The [size and performance record] covers the optimization that followed. The
defect turned up during the Doxygen review. The follow-up plan (`caa4612`,
`90899f6`) reproduced it at `828a0df`: `DD 7E FF` printed `ld a, (ix)` and `FD
CB 80 46` printed `bit 0, (iy)`. The decoder used −1 to mean "no displacement"
and printed only offsets of zero or more, so every negative displacement was
lost.

## Correctness

The [decoder] now distinguishes bare indirect jumps from operands with a signed
displacement. Indexed CB instructions always operate on memory. Rotates,
shifts, RES and SET can also copy the result to an ordinary register. BIT
ignores the register field. The output follows the notation in [Decoding Z80
Opcodes].

| Bytes | Output |
| --- | --- |
| `DD 7E FF` | `ld a, (ix-1)` |
| `FD CB 80 46` and `FD CB 80 44` | `bit 0, (iy-128)` |
| `DD E9` | `jp (ix)` |
| `FD CB 80 BC` | `ld h, res 7, (iy-128)` |
| `ED 4E` and `ED 6E` | `im 0` |
| `ED 77` and `ED 7F` | `nop8` |

The interrupt mode aliases follow the hardware observations in
[The Undocumented Z80 Documented, chapter 3][undocumented].

The [debugger] now distinguishes a repeated index prefix from a final CB or ED
opcode that happens to look like a prefix. In the indexed CB form, the
displacement and final opcode are ordinary memory reads. The next M1 starts a
new instruction.

The [disassembler tests] cover every signed displacement for both index
registers, byte consumption, termination, opcode map bounds and a seven-byte
instruction crossing FFFFh. The [I/O mock] checks opcode boundaries across
debugger stops.

Four consecutive DD or FD prefixes print as `nop` to bound the input callback
at seven bytes. The debugger follows the full prefix chain, so a listing can
disagree with stepping on a longer run.

[Rev 6 serial tests]: ../builds-tests-and-documentation/interactive-host-console-and-debugger.md#indexed-cb-stepping
[size and performance record]: disassembler-size.md
[decoder]: https://github.com/jblang/z80ctrl/blob/b7f21799f29fae462b0f2ed54bc1d6df59708137/firmware/lib/util/disasm.c
[Decoding Z80 Opcodes]: https://www.z80.info/decoding.htm
[undocumented]: https://www.z80.info/zip/z80-documented.pdf#page=13
[debugger]: https://github.com/jblang/z80ctrl/blob/b7f21799f29fae462b0f2ed54bc1d6df59708137/firmware/lib/bus/z80.c
[disassembler tests]: https://github.com/jblang/z80ctrl/blob/b7f21799f29fae462b0f2ed54bc1d6df59708137/firmware/test/disasm_mock_test.c
[I/O mock]: https://github.com/jblang/z80ctrl/blob/b7f21799f29fae462b0f2ed54bc1d6df59708137/firmware/test/io_mock_test.c
