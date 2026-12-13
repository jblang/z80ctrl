# Disassembler review

The decoder and host review are complete. The remaining check is to
single-step indexed CB instructions on a Rev 6 board and confirm that
the next instruction appears in the opcode watch.

## Correctness

The [decoder](../../firmware/lib/util/disasm.c) now distinguishes bare
indirect jumps from operands with a signed displacement. Indexed CB
instructions always operate on memory. Rotates, shifts, RES and SET can
also copy the result to an ordinary register. BIT ignores the register
field. The output follows the notation in
[Decoding Z80 Opcodes](https://www.z80.info/decoding.htm).

| Bytes | Output |
| --- | --- |
| `DD 7E FF` | `ld a, (ix-1)` |
| `FD CB 80 46` and `FD CB 80 44` | `bit 0, (iy-128)` |
| `DD E9` | `jp (ix)` |
| `FD CB 80 BC` | `ld h, res 7, (iy-128)` |
| `ED 4E` and `ED 6E` | `im 0` |
| `ED 77` and `ED 7F` | `nop8` |

The interrupt mode aliases follow the hardware observations in
[The Undocumented Z80 Documented, chapter 3](https://www.z80.info/zip/z80-documented.pdf#page=13).
The [debugger](../../firmware/lib/bus/z80.c) now distinguishes a repeated
index prefix from a final CB or ED opcode that happens to look like a
prefix. In the indexed CB form, the displacement and final opcode are
ordinary memory reads. The next M1 starts a new instruction.

The [disassembler tests](../../firmware/test/disasm_mock_test.c) cover
every signed displacement for both index registers, byte consumption,
termination, opcode map bounds and a seven-byte instruction crossing
FFFFh. The [I/O mock](../../firmware/test/io_mock_test.c) checks
opcode boundaries across debugger stops.

Four consecutive DD or FD prefixes print as `nop` to bound the input
callback at seven bytes. The debugger follows the full prefix chain,
so a listing can disagree with stepping on a longer run.
