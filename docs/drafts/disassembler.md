# Z80 disassembler

**Article draft in progress.** See the [article outline](disassembler-outline.md).

Look at `ld a, (ix-1)` and `jp (ix)` in a monitor listing. Both
instructions refer to IX, but only the load has a displacement byte.
If the decoder reads one more byte for the jump, it has just consumed
the first byte of the next instruction. This matters in two places in
the [monitor](../reference/monitor-commands.md#execution-and-debugging).
`disasm` has to find the next instruction in a listing, and an
`opfetch` watch has to decode the instruction the Z80 is fetching.

The Z80 uses a few bits of the opcode to distinguish members of an
instruction family. That lets [disasm_opcodes.h](../../firmware/lib/util/disasm_opcodes.h)
describe a whole family in one entry, using names like `LD`, `HL` and
`MEM_WORD`. At compile time [disasm.c](../../firmware/lib/util/disasm.c)
turns those entries into compact tables in AVR flash. In choosing how
to represent them, the first consideration is the size of the compiled
code and tables. Next comes how easy it is to read and edit the opcode
definitions, then how simple the macros can be. The [Rev 6 measurements](../developer/plans/complete/firmware/disassembler-size.md)
show what those choices cost.

- [Follow one instruction](#follow-one-instruction)
- [Call the decoder](#call-the-decoder) and [step across prefixes](#step-across-prefixes)
- [Edit the opcode map](#edit-the-opcode-map) and [add a spelling](#add-a-spelling)
- [Handle prefixes](#handle-prefixes) and [format operands](#format-operands)
- [Build the flash tables](#build-the-flash-tables) and [test a change](#test-a-change)

## Follow one instruction

Here's how the four bytes `DD 2A 34 12` turn into `ld ix, (1234h)`.
Ordinarily 2Ah loads HL from a memory address. DD tells the decoder
to use IX, so it can look up the ordinary load instruction first and
change just the register. The last two bytes give the address, low
byte first.

| Function | Bytes read here | Result |
| --- | --- | --- |
| `read_opcode` | `DD 2A` | Base map, opcode 2Ah, index register IX |
| `decode_template` | — | `LD, HL, MEM_WORD` |
| `apply_index_prefix` | — | `LD, IX, MEM_WORD` |
| `append_literal` and `append_operand` | `34 12` | `ld ix, (1234h)` |

A template has three one-byte fields for the mnemonic and two operands.
Each field holds a fixed token or a lookup reference. After reading
the field, `resolve_field` passes a fixed token through or makes one
more read to fetch the selected token. The examples below show the
references in decimal. The middle three bits of the opcode give `y`
and the low three give `z`.

| Opcode | Stored template | Tokens in `instruction_t` |
| --- | --- | --- |
| 04h | `INC, 16, _` | `INC, B, _` |
| A8h | `38, 40, REG_Z` | `XOR, _, B` |
| 2Ah | `LD, 10, 12` | `LD, HL, MEM_WORD` |

In the first row, 16 selects the register table by `y`. In the second,
`REG_Z` selects the same table by `z`. Both yield `B`. In the last row,
`MEM_WORD` tells the formatter to read a little-endian word and put
parentheses around it. The decoder can select the operands before it
knows the address.

```mermaid
flowchart TD
    read["read_opcode"] --> select["select_template"]
    select --> field["resolve_field for each of three bytes"]
    field -->|REG_Z| z["Index REG8 by z"]
    field -->|Table reference| lut["Index by y or its low two bits"]
    field -->|Fixed token| fixed["Use token directly"]
    z --> tokens["Collect mnemonic and operands"]
    lut --> tokens
    fixed --> tokens
    tokens --> prefix["Check the index prefix"]
    prefix -->|IX or IY| apply["apply_index_prefix"]
    prefix -->|HL| format
    apply --> format["Format text and read immediates"]
```

For a wrong mnemonic, check the template and its lookup tables first.
If the **next** instruction starts at the wrong byte, check which
function read the displacement or immediate value.

## Call the decoder

The [C interface](../../firmware/lib/util/disasm.h) takes the output
buffer first. Use `disasm(output, input)` for a
context-free callback or `disasm_ctx(output, input, ctx)` to pass a
caller-owned context.

- Supply at least `DISASM_TEXT_SIZE` bytes (currently 24) including
  the NUL. The return value counts characters before the NUL.
- Return the next byte on every callback and advance the source. All
  byte values are valid, so there is no EOF indication. Count callback
  invocations to get the instruction length in bytes.
- Allow up to seven reads. Three index prefixes can precede a four-byte
  ED instruction. A fourth consecutive DD or FD ends the decode as
  `nop` after four reads and leaves the following byte untouched.

### Print a memory listing

Hold the bus while calling `disasm_mem(start, end)`. The
[monitor handler](../../firmware/src/z80.c) accepts 16-bit hex addresses
and defaults to `start + 0x0f` for the end. The inclusive end limits the
**start** of the last instruction. A reversed range prints nothing.

`disasm_next_byte` refills a 16-byte window with
[`mem_read16`](../../firmware/lib/bus/memory.h), even in the middle of
an instruction. Both the last instruction and a refill can extend past
the requested end. As the decoder consumes each byte, the callback
prints it in hex and appends a printable character or `.` to the ASCII
column. After decoding, `disasm_mem` prints the padding, ASCII column
and instruction text. The [Rev 6 measurements](../developer/plans/complete/firmware/disassembler-size.md#memory-reads-and-stack-use)
cover the extra stack used when the callback prints an immediate byte.

The bus address wraps at FFFFh within the current mapping. The listing
uses 32-bit addresses and stops after the instruction that crosses
FFFFFFFFh. Comparing each instruction address with the previous one
catches this wrap even when the listing starts at zero.

The [listing test](../../firmware/test/disasm_mock_test.c) places a seven-byte
instruction at FFFFh and continues through 10006h. The final `nop`
comes from guest address 0006h.

```text
0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc
10006 00          .    nop
```

## Step across prefixes

The [debugger](../../firmware/lib/bus/z80.c) uses `instruction_start`
to recognize the first opcode fetch (M1 cycle) of each instruction.
It saves the prefix state across stops. An `opfetch` watch calls
`disasm_mem(addr, addr)` at that first fetch. With `FEAT_DISASM=0`,
the watch prints just the address and byte. Breakpoints and stepping
still work.

| Fetch sequence | When the next instruction starts |
| --- | --- |
| DD or FD | Keep following index prefixes until the operation is known. |
| Plain CB or any ED | Consume one more M1, even if the opcode looks like a prefix. The M1 after that starts a new instruction. |
| DD CB or FD CB | The displacement and final opcode are ordinary memory reads. The very next M1 starts a new instruction. |

For `DD CB 05 46 00` at 0000h, the CPU fetches DD and CB on M1
cycles and reads 05 and 46 as data. The next M1 is the NOP at 0004h.
Waiting for an opcode fetch for 46 would skip that NOP.

The debugger follows the full prefix chain. Its instruction boundaries
can therefore differ from the bounded listing after four consecutive
index prefixes.

## Edit the opcode map

Skip up to three leading DD or FD bytes when choosing the map. A
[fourth ends the decode](#call-the-decoder). If the next byte
is CB or ED, look under `CB_OP` or `ED_OP`. Otherwise use `BASE_OP`.
For example, `DD 2A` shares a base template with `2A`, while `DD CB`
selects the CB map. The decoder handles IX and IY separately.

The [opcode map](../../firmware/lib/util/disasm_opcodes.h) names each group after
the instructions it covers. The constant gives the first opcode in
octal so you can read off the three fields `x`, `y` and `z`. For example,
`GROUP_JP_CONDITIONAL = 0302` means C2h. The leading zero marks an octal
constant in C. All eight conditional jumps share one template.

```c
LUT8(CONDITION, NZ, Z, NC, C, PO, PE, P, M)
BASE_OP(GROUP_JP_CONDITIONAL, JP, Y_LOOKUP(CONDITION), WORD)
```

In `CA 34 12`, CAh is 312 in octal. The first and last digits match
302, so `BASE_TEMPLATE(0xCA)` finds the same template that
`BASE_TEMPLATE(GROUP_JP_CONDITIONAL)` placed in flash. With `y = 1`,
`Y_LOOKUP(CONDITION)` selects `Z`. The remaining bytes give the address
1234h, so the result is `jp z, 1234h`. Conditional calls and returns
reuse the same table.

Define a lookup table (LUT) with `LUT8` for eight entries, `LUT4` for a
pattern that repeats after four or `LUT2` for alternating choices.
ED block operations use `LUT4` because the decoder has already
excluded `y < 4`.

For `ld r, r'`, both operands use `REG8`. The destination uses `y`
and the source uses `z`.

```c
LUT8(REG8, B, C, D, E, H, L, MEM_HL, A)
BASE_OP(GROUP_LD_REG, LD, Y_LOOKUP(REG8), REG_Z)
```

| Name | Meaning |
| --- | --- |
| `GROUP_LD_REG` | First opcode in the group (40h) |
| `ROW_LD_REG` | Index of the shared row in `templates` (24) |
| `LUT_REG8` | Reference stored by `Y_LOOKUP(REG8)` (16) |
| `LD` | Fixed mnemonic token (72) |

Use `Y_LOOKUP` and `REG_Z` only in direct template fields. A LUT or
`OP_LIST` tuple holds final tokens, so a nested lookup would never run.
All three fields use the same resolver. By convention, only operand 2
can use `REG_Z`. Opcode map pass 3 checks this when building the template.

Use `OP_LIST` to write one instruction per line in order of `y`. The
macro builds separate LUTs for the mnemonic and each operand. If
every instruction takes at most one operand, use `OP_LIST_1ARG` to
save the eight bytes for the second operand's LUT.

Use `_` for an absent operand. The formatter always prints the
mnemonic as a literal, so leave it blank only for prefix positions
that `read_opcode` consumes. For example, the empty tuple at `y = 1` in
`GROUP_CONTROL_MISC` reserves CBh's place in the eight-entry list.

### Choose a template

The decoder splits the final opcode byte into `xx yyy zzz`. Use
the first opcode in each group when defining a template. The same
`BASE_TEMPLATE`, `CB_TEMPLATE` and `ED_TEMPLATE` expressions place the
templates in flash and find them at run time.

| Map and final opcode | Template selection | Remaining choice |
| --- | --- | --- |
| Base 00h–3Fh and C0h–FFh | Eight rows per range, selected by `z` | `y` selects the operation or operands |
| Base 40h–7Fh | `ROW_LD_REG` except `ROW_HALT` at 76h | Destination `y`, source `z` |
| Base 80h–BFh | `ROW_ALU_REG` | Operation `y`, source `z` |
| CB | Rotate/shift, BIT, RES or SET by `x` | Operation or bit number `y`, target `z` |
| ED 40h–7Fh | Eight rows selected by `z` | `y` selects the operation or operands |
| ED block | Four rows selected by `z` | Low two bits of `y` select direction and repetition |
| Remaining ED opcodes | `ED_DEFAULT_OP(NOP8)` | None |

The ED block test `(code & 0344) == 0240` requires `x = 2`, `y >= 4`
and `z < 4`. Dropping the check on `y` would misidentify the 16 opcodes
with `z < 4` in ED 80h–9Fh as block operations. ED 77h and 7Fh fall
inside the ordinary ED range, so `GROUP_ED_MISC` lists both as `NOP8`.

### Reverse a load and a store

Use `LD_SYMMETRIC` to list each memory operand followed by its register.

```c
LD_SYMMETRIC(BASE_OP, GROUP_LD_INDIRECT,
    MEM_BC, A,
    MEM_DE, A,
    MEM_WORD, HL,
    MEM_WORD, A)
```

This is the group for the [opening example](#follow-one-instruction).
The macro appends `_DST` and `_SRC` to the group name. The destination
array keeps the pairs in the order given. The source array reverses
each pair. Both operands use the same index at run time.

Opcode 2Ah is octal 052, so `z = 2` selects template 2 and `y = 5`
selects entry 5 in both arrays. The template is `{ LD, 10, 12 }`.
The arrays start at byte offsets 40 and 48 in `opcodes.luts`.

| Opcode | `y` | Destination | Source | Result with DD and address bytes 34 12 |
| --- | --- | --- | --- | --- |
| 2Ah | 5 | 40 + 5 → HL | 48 + 5 → MEM_WORD | `ld ix, (1234h)` |
| 22h | 4 | 40 + 4 → MEM_WORD | 48 + 4 → HL | `ld (1234h), ix` |

Storing both directions costs eight bytes each for the base and ED
maps. [Sharing the two directions](../developer/plans/complete/firmware/disassembler-size.md#named-lookup-tables)
saves six bytes overall on Rev 6 once the extra decoding code is counted.

### Add a spelling

Add the token beside related entries in the `DISASM_LITERALS` section of
[disasm_opcodes.h](../../firmware/lib/util/disasm_opcodes.h).
Choose `L1` through `L4` by the number of characters to print, as in
`L1(B, "b")`, `L2(JP, "jp")`, `L3(IXH, "ixh")` and `L4(MEM_BC, "(bc)")`.
Each entry stands on its own. You can start a new line without a
continuation backslash.

The first four literal passes declare one table per length in
`spellings_t`. For example, the second pass keeps only `L2` entries
in source order. The fifth pass uses `offsetof` to calculate each
spelling's slot within its table. It checks the length, verifies that
the slot fits in six bits and reserves F8h–FFh for special tokens.
The sixth pass initializes all four tables by name in one `PROGMEM`
structure.

The high two bits of a token give the length minus one and the low
six bits give the slot. For example, `LD` is 48h, so its length is 2
and its slot is 8.
`append_literal` reads the two-character table's starting offset (20)
from flash and copies two bytes at offset `20 + 8 * 2 = 36`. The
spellings have no terminating NUL.

The table start and the offset within that table each fit in one byte.
The compiler checks that the last table starts within the first 256
bytes. The six-bit slot and four-byte maximum length bound `slot_offset`
at `63 * 4 = 252`. Their sum can exceed 255, so `append_literal` adds
the two offsets to the pointer separately. See the
[Rev 6 comparison](../developer/plans/complete/firmware/disassembler-size.md#literal-tables).

Keep the IX/IY pairs and the H/L halves in the order checked by the
static assertions. Two tokens can have the same spelling but different
behavior. For instance, `FIXED_HL` keeps `ex de, hl` unchanged under
DD or FD. The trailing underscores in `SP_`, `ADC_` and `HALT_` avoid
macro names used by AVR and bus headers. A lone `_` marks an empty slot.

Adding a lookup table raises `LUT_LIMIT`, the smallest token value that can
appear directly in a template. Opcode map pass 3 substitutes `LUT_LIMIT`
for lookups while checking fixed tokens. Pass 4 emits the real table numbers.

Reserve the lowest two-letter slots for spellings used only in LUTs.
The first fixed two-letter token, `LD`, currently equals `LUT_LIMIT` (72).
Adding a `LUT4` would raise the limit to 73. The compiler would report
`fixed token below LUT_LIMIT` for templates that use `LD` directly.
One way to make room is to move `L2(OR, "or")` just before `L2(LD, "ld")`.
Only a lookup table uses `OR`, so it can take 72.

## Handle prefixes

The last DD or FD selects IX or IY for base and CB instructions.
ED resets the selection to HL. Once `read_opcode` has seen CB or ED,
the final opcode byte can have any value, even another prefix byte.

The position of the displacement determines who reads it.

| Bytes | Where the displacement comes from | Output |
| --- | --- | --- |
| `DD CB FF 06` | `read_opcode` reads FFh **before** opcode 06h. | `rlc (ix-1)` |
| `DD 36 80 FF` | `apply_index_prefix` reads 80h **after** opcode 36h. The formatter reads FFh. | `ld (ix-128), 0ffh` |
| `18 00` | `append_operand` reads the relative displacement. | `jr 0` |
| `DD E9` | `JP_IX` already includes parentheses. The next byte belongs to the following instruction. | `jp (ix)` |

Every signed byte from −128 through +127 is a valid displacement. An
absent displacement therefore needs its own representation. Keep
`JP_IX` and `JP_IY` distinct from `MEM_IX` and `MEM_IY`.

For a base instruction with a `MEM_HL` operand, substitute only that
operand. For example, `DD 66 05` loads H from `(ix+5)`. Without a
memory operand, H and L can both change, as in `DD 65` → `ld ixh, ixl`.

Indexed CB instructions always operate on memory. Rotates, shifts,
RES and SET also copy the result to the register selected by `z`
unless `z = 6`. Save that register before replacing operand 2.
For `z = 6`, `REG8` supplies `MEM_HL`. In the copy field this token
means “no register copy.” BIT always uses that value because it only
tests a bit. A leading `ld` shows the extra destination when **one**
instruction writes both memory and a register.

| Bytes (hex) | Disassembly | What the example checks |
| --- | --- | --- |
| `DD 7E FF` | `ld a, (ix-1)` | A real −1 displacement |
| `DD E9` | `jp (ix)` | No displacement byte |
| `FD CB 80 46` and `FD CB 80 44` | `bit 0, (iy-128)` | BIT ignores the register field |
| `FD CB 80 BC` | `ld h, res 7, (iy-128)` | RES writes memory and copies the result to H |
| `FD CB 80 BE` | `res 7, (iy-128)` | RES writes only memory when `z = 6` |
| `ED 4E` and `ED 6E` | `im 0` | Interrupt mode aliases |
| `ED 77` and `ED 7F` | `nop8` | Undefined ED opcodes |

The notation follows [Decoding Z80 Opcodes](https://www.z80.info/decoding.htm).
The interrupt mode aliases follow the hardware observations in
[The Undocumented Z80 Documented, chapter 3](https://www.z80.info/zip/z80-documented.pdf#page=13).

## Format operands

A single operand can occupy either slot. `inc b` uses the first slot
and `xor b` uses the second for `REG_Z`. `disasm_ctx` skips empty slots
and inserts a comma only when both slots are occupied. Each call to
`append_operand` writes a leading space. The formatters use `append_char`
to write a character and return the next output position.

- `REL` prints the signed byte itself in decimal. JR and DJNZ give the
  displacement from the end of the instruction. Indexed memory always
  shows a sign, including `(ix+0)`.
- `append_operand` copies a literal and returns immediately unless the
  literal is `MEM_IX` or `MEM_IY`. That's why only indexed memory and
  relative branches reach `append_displacement`. It uses an unsigned
  magnitude so −128 fits.
- `BYTE` and `WORD` print hexadecimal values. `PORT_BYTE` and `MEM_WORD`
  add parentheses. `append_immediate` reads the low byte first and
  prints the high byte first. A leading a–f needs a zero so the
  assembler reads a number, as in `ld bc, 0af34h`.

The [shared hex writer](../../firmware/lib/util/strutil.h) writes two
digits and returns the next output position. The disassembler passes
`HEX_LOWER` and appends `h`. Intel HEX records use `HEX_UPPER`.
Keep the immediate tokens in the order `BYTE`, `PORT_BYTE`, `WORD`,
`MEM_WORD`, starting with an even value. The low bit selects parentheses.
After printing the first byte, `append_immediate` subtracts two from
the token. Only a word still has a token at or above `BYTE`, so only
a word needs a second pass. A static assertion checks this layout.

Both operand slots share `append_operand`. On optimized AVR builds,
`DISASM_INLINE` keeps the immediate and displacement formatters inside
that function. `NOINLINE` keeps `append_operand`, `append_literal` and
`disasm_next_byte` separate so each has one copy. Recheck the
[linked sizes](../developer/plans/complete/firmware/disassembler-size.md#disassembler-inlining)
when changing these helpers or the AVR toolchain.

## Build the flash tables

The opcode definitions serve as the source for field names, byte
offsets, layout checks and initializers. This keeps numeric offsets
out of the opcode map and avoids a separate table generator.
[disasm.c](../../firmware/lib/util/disasm.c) includes
[disasm_opcodes.h](../../firmware/lib/util/disasm_opcodes.h) eleven
times. Each inclusion selects one section of the header.

| Selector in `disasm.c` | Passes | What the compiler builds |
| --- | ---: | --- |
| Neither selector defined | 1 | Special tokens and opcode group constants |
| `DISASM_LITERALS` | 6 | Four spelling tables, their token numbers and their initializers |
| `DISASM_OPCODE_MAP` | 4 | Lookup tables and instruction templates |

Each opcode map pass defines `TEMPLATE`, `LUT8` and `LUT4` for its
part of the build. For example, `OP_LIST` turns eight instructions into
three columns. Pass 1 declares an array for each column in `lookup_t.wide`.
Pass 3 computes their offsets. Pass 4 uses designated initializers to
fill the arrays and store their references in the template.

```mermaid
flowchart TD
    header["disasm_opcodes.h"] -->|First include| defs["Special tokens and group constants"]
    header -->|DISASM_LITERALS| spellings["Literal entries"]
    header -->|DISASM_OPCODE_MAP| map["Opcode rows and lookup tables"]
    subgraph literals["Six literal passes in disasm.c"]
        layout["1–4 · Declare one table per length"] --> numbers["5 · Number and check tokens"]
        numbers --> init["6 · Initialize spellings"]
    end
    subgraph compile["Four opcode map passes in disasm.c"]
        p1["1 · Declare wide arrays for LUT8"] --> p2["2 · Declare narrow arrays for LUT4 and LUT2"]
        p2 -->|lookup_t| p3["3 · Compute offsets and check templates"]
        p3 -->|Invalid| error["Compile error"]
        p3 -->|Valid| p4["4 · Initialize lookup tables and templates"]
    end
    spellings --> layout
    defs --> numbers
    numbers --> p3
    map --> p1
    subgraph flash["AVR flash"]
        text["literals<br/>328 bytes"]
        l["opcodes.luts<br/>288 bytes"]
        t["opcodes.templates<br/>3 columns of 36 bytes"]
    end
    init --> text
    text --> format["append_literal"]
    p4 --> t
    p4 --> l
    t --> decode["resolve_field"]
    l --> decode
```

The `opcodes` structure holds both tables in one `PROGMEM` object.
Its `templates` array stores 36 mnemonic fields, then 36 first
operands and 36 second operands. To read row 2, `decode_template`
starts at offset 2 and adds `TEMPLATE_COUNT` to reach offsets 38 and
74. This avoids multiplying the row number by three. A static assertion
checks that the last increment still fits in a byte.

In `lookup_t`, the compiler lays out the 32 eight-entry arrays first,
followed by eight four-entry arrays. A `LUT2` stores its pair twice in a four-entry
array. The decoder reads the tokens with `pgm_read_byte`.

A byte offset into this structure can exceed 255. To fit the reference
in one template byte, `LUT_REF` divides the array's offset by four at
compile time. For instance, `offsetof(lookup_t, wide.REG8)` is 64,
so `Y_LOOKUP(REG8)` stores 16. Moving a table changes its references
automatically. There is no pointer table.

Pass 3 checks group starts, fixed tokens and the position of `REG_Z`.
At run time, `resolve_field` tests each template byte in this order.

| Field with the current map | What `resolve_field` does |
| --- | --- |
| `REG_Z` | Select `REG8` and use `z` as the index. |
| Any other value at or above `LUT_LIMIT` (72) | Return the fixed token. |
| From `FIRST_LUT4` (64) through 71 | Index a narrow array by `y & 3`. |
| Below `FIRST_LUT4` | Index a wide array by `y`. |

**A lookup ends after one read.** For instance, `opcodes.luts.wide.REG8[7]`
holds the token `A` (14). Its value is below `LUT_LIMIT`, but only
template fields can refer to another table.

## Test a change

Run the [Rev 6 build](../developer/firmware-build.md#build-rev-6) and
[host checks](../developer/firmware-build.md#run-the-host-tests) from the repository root.
Use `host-win` for host targets on Windows.

```sh
pio run -e rev6
pio run -e host -t check
```

Add a `CHECK` case to the [decoder tests](../../firmware/test/disasm_mock_test.c)
with the expected text and exactly the bytes the instruction consumes.
The callback catches overreads. The test also checks for unused bytes,
the returned length, the NUL and the byte after it. The loops cover
all signed displacements, byte and word immediates, prefix bounds and
address wrap. The [I/O mock](../../firmware/test/io_mock_test.c) checks
M1 boundaries across stops.

### Check the assembler listing

Run just the disassembler scenario without building the guest programs.

```sh
Z80CTRL_SUITE=disasm pio run -e host -t integration
```

The [integration test](../../firmware/test/integration/disasm.py)
assembles [z80ops.asm](../../firmware/test/fixtures/z80ops.asm) with
the pinned z80asm, copies the binary onto a disposable FAT image and
runs `loadbin` and `disasm`. It checks the address, bytes, ASCII and
instruction text on each line. Expect 694 matching instructions with
the current fixture. The two bytes at `NN` are data.

When extending the fixture, keep the symbols `N`, `NN`, `IND` and `DIS`.
The test reads their values from the assembler's symbol file. For
`$+DIS` it subtracts two to measure from the end of JR or DJNZ.
It also normalizes case, spacing and the spelling of RST 0 and 8.
Use [the runner options](../developer/host-integration.md#choose-what-to-run) to
retain a failing image and listing. Package runs with `Z80CTRL_CARD`
skip this fixture in the `both` and `all` groups.

### Check indexed CB stepping on Rev 6

Follow [Hardware Validation] with disposable media and scratch guest RAM.
This check overwrites the reset vector. Start at zero so the
[debugger](../../firmware/lib/bus/z80.c)
doesn't need a jump to the test address.

1. Place `DD CB 05 46 00` at 0000h. This tests bit 0 at `(ix+5)`
   and puts a NOP at 0004h.
2. Follow the [debugger procedure](../guides/monitor.md#debugging) to set
   `break opfetch` and `watch opfetch 0 4`.
3. Enter `debug 0`. The first stop should show `bit 0, (ix+5)` at 0000h.
4. Enter `step` once. Expect `nop` and a stop at 0004h. Clear the test
   breakpoint and watch when done.

The [simulated stepping comparison](../developer/plans/complete/firmware/disassembler-size.md#verification)
covers the same boundary. Board timing and peak stack use remain
unmeasured.

[Hardware Validation]: ../developer/hardware-validation.md
