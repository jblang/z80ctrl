# Code Golf with a Z80 disassembler

**Article draft in progress.** See the [article outline](disassembler-outline.md).

Playing code golf with the Z80 disassembler has been a long-standing obsession
of mine. From the earliest days of z80ctrl, there's been something deeply
satisfying about cramming all four Z80 opcode maps (`BASE`, `CB`, `ED`, and
`DD`/`FD`) and their quirky encodings into an ATmega1284P using as little flash
and SRAM as possible—without turning the code into unreadable line noise. Every
time I thought I was done, I eventually came back for another pass.

In December 2026, that obsession paid off with a **1,722-byte** drop in Rev 6
flash. Still, that headline only tells the last chapter of the story. The
disassembler didn't show up fully formed and shrink once. Over eight years, it
went through **four shipped designs (plus one unmerged 2025 experiment on a
side branch)**: from a brute-force SRAM string table, to a bit-slicing `if`
tree, to a table-driven `PROGMEM` decoder with length-grouped tokens, to the
December 2026 overhaul that fixed six-year-old edge cases, compressed the
opcode tables, reined in GCC's inlining, and trimmed the debugger's read window
down to four bytes.

| Round | Commit(s) | Approach | Flash (B) | Static SRAM (B) |
| --- | --- | --- | ---: | ---: |
| 1. Jan–May 2018 | [`82fa5c4`]–[`f127f4c`] | 256-entry `char *opcodes[]` table in SRAM (unprefixed only) | 2,548 → 2,884 | 2,508 → 2,620 |
| 2. May 2018 | [`a4ac416`]–[`3f7a718`] | Octal bit-slicing `if` tree + pull-model callback (all four maps) | 4,096 | 520 |
| 3. Jul 2020 | [`99e537b`]–[`9ea917b`] | Table-driven `PROGMEM` decoder + length-grouped 1-byte tokens | 2,810 | 24 |
| *Nov 2025 (unmerged)* | [`0a76a58`]–[`1b8c2e3`] | [`disasm` branch]: 3-stage `x → z → y` tables (376 B) + host tests (never tested on AVR) | 2,830 | 16 |
| 4a. Dec 2026 (fixes) | [`9ace449`] | Reentrant state + signed-offset, indexed-`CB`, and `ED` fixes | 3,442 | 0 |
| 4b. Dec 2026 (overhaul) | [`81563a2`] | 36 column-major templates, 11 `#include` passes, shared hex writer, inlining control | 1,792 | 0 |
| 4c. Dec 2026 (watch polish) | [`7da7427`]–[`ed6ad48`] | 4-byte read window, `fputs` formatting, `Ctrl+C` listing cancel | 1,954 | 0 |

Each size above is the linked flash (code plus initialized data) and static
SRAM delta compiled with AVR GCC 7.3.0 optimizing for size (`-Os` with
link-time optimization on ATmega1284P) against a minimal harness that already
links `printf`/`printf_P` and `fputs`, matching the rest of z80ctrl. That
keeps every round comparable—including the 2018 builds that predate the
optional disassembler build flag (`FEAT_DISASM`). In full Rev 6 firmware,
which also counts the monitor's `disasm` command and debugger watch hooks, the
December 2026 overhaul ([`9ace449`] → [`81563a2`]) cuts `FEAT_DISASM` from
`3,816` to `2,090` bytes (`−1,722` bytes).

## 2018: From a 256-string table in SRAM to a bit-slicing `if` tree

The very first disassembler in January 2018 ([`82fa5c4`]) was as direct—and
wasteful—as it gets. On the AVR's Harvard architecture, ordinary C strings
and pointer arrays get copied from flash into SRAM at startup unless you pin
them to flash with `PROGMEM` (and read them back through helpers like `PSTR`
and `printf_P`). `opcodes.h` didn't do any of that: it held a flat 256-entry
`char *opcodes[]` array straight in SRAM. Each string started with a control
character (`1`, `2`, `+`, or `*`) and embedded `printf` specifiers like
`"2ld bc,&%04x"`, `"1ld b,&%02x"`, and `"+djnz &%04x"`. While the Z80 was in
an `M1` instruction-fetch cycle, the debugger's bus-trace logger looked up the
first character and clocked the extra operand bytes straight off the bus.

Those 256 pointers (512 bytes) plus 2,131 bytes of NUL-terminated format
strings came to **2,643 raw bytes** in `opcodes.h`. In [`82fa5c4`], the table
alone linked to **2,548 bytes of flash** and **2,508 bytes of SRAM** (with
AVR GCC merging a handful of duplicate string literals), climbing to **2,884
bytes of flash** and **2,620 bytes of SRAM** once operand decoding landed in
[`f127f4c`]—a painful bite on an ATmega1284P. Worse, prefixed instructions
weren't decoded at all. Whenever the Z80 fetched `CB`, `DD`, `ED`, or `FD`, it
literally printed `"**** cb"`, `"**** dd"`, `"**** ed"`, or `"**** fd"`.

Four months later, in May 2018 ([`a4ac416`]), I deleted `opcodes.h` and
switched to the octal bit-slicing scheme from [Decoding Z80 Opcodes]. Reading
an 8-bit opcode in octal splits it cleanly into three fields: `x` (the top two
bits), `y` (the middle three), and `z` (the bottom three)—and splitting `y`
gives a 2-bit register-pair index (`p`) and a 1-bit flag (`q`). Two days after
that ([`d257b44`]), I switched `disasm()` to a pull-model callback
(`uint8_t (*input)()`) so the exact same decoder could drive both the
monitor's memory-listing routine (`disasm_mem`) and live bus traces. Subsequent
commits layered on `IX`/`IY` mode, moved `printf`/`sprintf` format strings
into flash with `PSTR(...)`, pushed the 256-byte read buffer onto
`disasm_mem`'s stack to reclaim static SRAM, switched the output to lowercase,
and tightened the listing to fit in 40 columns.

By [`3f7a718`], generation 2 handled all four opcode maps and slashed static
SRAM down to **520 bytes** (504 bytes of local `const char *` tables and
strings plus 16 bytes of static cursor state)—a massive leap forward—but flash
climbed to **4,096 bytes**. It had grown into nearly 400 lines of what my own
comment honestly called a *"Big ugly nested if tree,"* packed with `sprintf_P`
calls and local `const char *` arrays (`registers`, `register_pairs`,
`conditions`, `alu_ops`, `block_ops`) that still dragged string pointers into
RAM.

## July 2020: Table-driven decoding and length-grouped spellings

In July 2020 ([`99e537b`]), I threw out the nested `if` tree and rewrote
`disasm.c` from scratch to be table-driven and keep everything in `PROGMEM`.
This is where the piece of the design I'm proudest of first appeared.

Instead of storing 123 separate NUL-terminated strings plus a pointer table
wasting bytes on zeros and addresses, I grouped every spelling by length into
four contiguous `PROGMEM` strings (`lit1` through `lit4`). Because every
entry inside a table has the same width, a single byte token encodes both
where to find the word and how long it is:

| Token bits | Field | Range |
| --- | --- | --- |
| `7–6` | `length − 1` | `0–3` (1 to 4 characters) |
| `5–0` | `slot` | `0–63` within that length's table |

Six years later, that exact encoding is still running inside
[disasm_opcodes.h]. The current map holds 20 one-character, 26 two-character,
52 three-character, and 25 four-character entries—using `L1(B, "b")`,
`L2(JP, "jp")`, `L3(IXH, "ixh")`, and `L4(MEM_BC, "(bc)")`. That packs **123
spellings into 328 bytes**, plus a 4-byte offset table (**332 bytes total**),
with no NUL terminators and no pointer array.

Take `LD`. It's the eighth two-letter spelling (`slot = 8`, `length = 2`), so
its token is `48h`—72 in decimal. To print it, the literal printer reads the
start of the two-character table (`20`) from flash and copies two bytes
starting at `20 + 8 × 2 = 36`. Because `table_start + slot_offset` can exceed
255 (the largest `slot_offset` is `63 × 4 = 252`), it adds the two byte
offsets to the pointer separately.

Two tokens can also share the exact same spelling while behaving differently.
`IX` and `MEM_IX` both print `ix`, but `MEM_IX` wraps itself in parentheses
with a displacement; `JP_IX` already bakes in `"(ix)"` because `jp (ix)` has
no displacement; and `FIXED_HL` lets `ex de, hl` ignore `DD`/`FD` prefixes.

For the opcode map itself, the 2020 rewrite used small helper tables for the
regular families (registers, ALU ops, rotates, bit ops, and block ops), while
storing `00h–3Fh`, `C0h–FFh`, and `ED 40h–7Fh` as three flat 64×3-byte
`PROGMEM` arrays (`x0ops`, `x3ops`, and `edx1ops`, 192 bytes each). Together
with the helpers, the opcode tables took **620 bytes** of flash. I even left
a note above `x0ops` saying some columns looked regular enough to compress if
special-cased, but doing so would probably add more bytes of code than it
saved in tables.

That paid off immediately. By [`9ea917b`], generation 3 dropped to **2,810
bytes of flash** (`−1,286` bytes vs generation 2—actually smaller in flash
than generation 1's unprefixed-only table) and just **24 bytes of static
SRAM** (8 bytes for the four `lit1`–`lit4` pointers plus 16 bytes of static
cursor state). `disasm_mem` still kept the 256-byte stack buffer and `printf_P`
loop from May 2018, and `operand()` still called `sprintf_P`. With the rewrite working and much smaller, the version on `master` sat mostly
untouched for the next six years—though I did take one unmerged detour along
the way.

## November 2025: The unmerged `disasm` branch

In the intervening years, I toyed with several ideas on the [`disasm` branch]
([`0a76a58`]–[`1b8c2e3`]). I split the decoder into separate modules for
tokens, literals, lookups, and immediates and built a standalone unit test
suite to run on my PC—though I never incorporated the branch into the firmware
or tested it on the AVR.

That branch explored three ideas worth remembering:

- **A 3-stage `x → z → y` table cascade.** It replaced the flat 64×3 tables
  (`x0ops`, `x3ops`, `edx1ops`) with 4-entry `x` maps (36 bytes), a 24-entry
  `z` table (72 bytes), a 64-entry `y` table (192 bytes), a packed token table
  (60 bytes, ending with a sneaky 4-byte 16-bit-register tail), and 16 bytes
  of block operations. That cut the opcode and token tables from **620 bytes
  down to 376 bytes** (`−244` bytes).
- **Freeing the low token quadrant (`0000–0077`).** Because both the
  1-character and 4-character literal tables had fewer than 32 entries, it
  packed them together into the `01xx` quadrant (`0100–0137` and `0140–0177`),
  opening up 64 low slots for lookup-table and immediate tokens—an early
  precursor to December 2026's low-token table references.
- **Fixing signed displacements on the host.** Using `int16_t offset = -256`
  to mean "not read yet" along with separate tokens for bare `(ix)`/`(iy)` vs
  displaced `(ix+d)`/`(iy+d)` let negative displacements coexist with
  `jp (ix)` and `ex (sp), ix`, verified against the new test suite.

When I finally compiled [`1b8c2e3`] on the same AVR GCC 7.3.0 harness for this
article, though, there was a surprise: it linked to **2,830 bytes of
flash**—**20 bytes *larger*** than July 2020's `2,810` bytes—while dropping
static SRAM from `24` to `16` bytes by eliminating the pointer array for the
four literal strings. Even though the tables shrank by 244 bytes, the extra
token-resolution helper (`146` bytes) and a larger operand formatter (`424`
bytes vs `290`) ate back every byte saved. That made my 2020 warning about
table-vs-code trade-offs look prophetic—at least until December 2026 tackled
the tables, formatter, and inlining together.

## December 2026, part 1: Fixing the edge cases and debugger boundaries

When I finally returned to z80ctrl in December 2026 after a long hiatus, I
brought AI coding agents along to help modernize and clean up the codebase.
First, moving those last static cursor variables onto the stack so the decoder
didn't rely on global state ([`b2945fe`]) cleared the remaining 24 bytes of
static SRAM—at the surprise cost of prompting GCC to inline `literal()` into
`disasm_mem` and pushing standalone flash back up to **3,312 bytes**.

Then, during a documentation and code review, the coding agents uncovered
several subtle bugs I hadn't realized were sitting in the 2020 rewrite:

- Initializing `offset = -1` as a sentinel so `jp (ix)` wouldn't print `+0`
  also suppressed every negative displacement—so `DD 7E FF` printed
  `ld a, (ix)` instead of `ld a, (ix-1)`.
- Indexed `CB` instructions decoded against the register in `z` instead of
  memory `(ix+d)` or `(iy+d)`, alternate interrupt-mode encodings `ED 4E` and
  `ED 6E` printed `im 0/1` instead of `im 0`, and undefined eight-cycle `ED`
  NOPs (`ED 77` and `ED 7F`) printed `nop` instead of `nop8`.
- `disasm_mem` still had 32-bit wrap edge cases, and the debugger didn't track
  prefix bytes across stops.

These two monitor excerpts from the [assembled instruction fixture] sum up the
displacement trap:

```text
0021d dd 7e 05    .~.  ld a, (ix+5)
```

```text
0019a dd e9       ..   jp (ix)
0019c fd e9       ..   jp (iy)
```

Both instructions put parentheses around `ix`, yet they don't work the same
way. The load reads a signed displacement byte right after the opcode to find
out how far from `ix` to look. The jump already has its target sitting inside
`ix`, so there is no displacement byte at all. If a disassembler tries to read
one anyway, it swallows the `FD` prefix from the very next instruction and
turns `jp (iy)` into `jp (hl)`, throwing every following listing line—and
every opcode-fetch watch in the debugger—out of sync.

The coding agents fixed all of those decoding bugs and debugger boundaries in
[`9ace449`] while keeping the 2020 tables, formatter, and 256-byte read window
intact. That cost **+132 bytes** of Rev 6 flash (`88,420` → `88,552` bytes;
`3,816` bytes total for `FEAT_DISASM`; static SRAM stayed at `3,865` bytes).

Getting the happy path right is easy; the Z80's prefix rules are where the
bugs hide. The last `DD` or `FD` wins for `BASE` and `CB` instructions, while
`ED` resets the index selection back to `HL`. Worse, the displacement byte
doesn't always live in the same place, so three different functions end up
reading it depending on the instruction:

| Bytes | Who reads the displacement | Output |
| --- | --- | --- |
| `DD CB FF 06` | `read_opcode`, **before** opcode `06h` | `rlc (ix-1)` |
| `DD 36 80 FF` | `apply_index_prefix`, **after** opcode `36h` (`append_operand` reads `FFh`) | `ld (ix-128), 0ffh` |
| `18 00` | `append_operand` (relative branch) | `jr 0` |
| `DD E9` | Nobody—`JP_IX` already includes parentheses | `jp (ix)` |

Indexed `CB` instructions are another classic trap. They always act on memory,
and rotates, shifts, `RES`, and `SET` also copy the result into the register
chosen by `z`—except when `z = 6` (the `(hl)` slot, which I reuse to mean
"write memory only, no extra register copy"). `BIT` only tests a bit, so it
always ignores the register field. Following [Decoding Z80 Opcodes] and the
hardware notes in [The Undocumented Z80 Documented], here are a few of the
nastier edge cases the decoder now handles:

| Bytes (hex) | Disassembly | Why it's tricky |
| --- | --- | --- |
| `DD 7E FF` | `ld a, (ix-1)` | Real `−1` displacement (every byte `−128..+127` is valid) |
| `DD E9` | `jp (ix)` | No displacement byte at all |
| `FD CB 80 46` / `44` | `bit 0, (iy-128)` | `BIT` ignores the register field |
| `FD CB 80 BC` | `ld h, res 7, (iy-128)` | Writes memory and copies the result to `H` |
| `FD CB 80 BE` | `res 7, (iy-128)` | `z = 6` writes only memory |
| `ED 4E` / `ED 6E` | `im 0` | Interrupt mode aliases |
| `ED 77` / `ED 7F` | `nop8` | Undefined `ED` opcodes inside `40h–7Fh` |

At the monitor, the decoder caps any single instruction at **seven bytes**—
enough for three index prefixes in front of a four-byte `ED` instruction—so a
runaway stream of `DD`/`FD` bytes in random memory can't spin it forever. If a
fourth consecutive `DD` or `FD` turns up, it stops and emits `nop`, leaving
the next byte untouched. Meanwhile, `disasm_mem` keeps 32-bit display
addresses even though Z80 bus reads wrap at `FFFFh`, so a seven-byte
instruction straddling the top of memory cleanly advances from `0ffff` to
`10006` instead of jumping back to `00000`:

```text
0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc
10006 00          .    nop
```

The debugger has its own wrinkle. An opcode-fetch watch (`opfetch`) calls
`disasm_mem(addr, addr)` on the first `M1` cycle of each instruction, so the
prefix state machine in [z80.c] tracks prefixes across debugger stops. Take
`DD CB 05 46 00`: the Z80 fetches `DD` and `CB` on `M1` cycles, then reads
`05` and `46` as ordinary data. Waiting for an `M1` fetch on `46` would skip
right over the `nop` at `0004h`.

```mermaid
stateDiagram-v2
    accTitle: Debugger instruction_start M1 prefix state machine
    [*] --> Start
    Start --> Index: DD / FD
    Index --> Index: DD / FD
    Start --> NextM1: CB / ED
    Index --> NextM1: ED
    Index --> Start: CB (disp & op are data reads)
    Index --> Start: other opcode
    NextM1 --> Start: final opcode M1
    Start --> Start: unprefixed opcode
```

After a plain `CB` or any `ED`, the next `M1` is always consumed as the final
opcode—even if it looks like another prefix. And unlike the monitor listing's
seven-byte cap, the debugger follows the full prefix chain so it never loses
sync with the real CPU.

## December 2026, part 2: Compressed octal templates and eleven `#include` passes

Paying 132 bytes for correctness was all the excuse I needed to wake up the
old code-golf itch and revisit that 2020 comment above `x0ops`. In
[`81563a2`] (later tidied up in [`40d150a`] and [`cee9f25`]), I replaced the
three flat 64×3 tables with a template scheme that compresses the regular
columns across `BASE`, `CB`, and `ED` into **36 three-byte templates (108
bytes)** plus **288 bytes of lookup tables** (32 eight-entry `LUT8` arrays and
8 four-entry `LUT4` arrays, with `LUT2` repeating its pair)—**396 bytes**
total, or 224 bytes smaller than the 620-byte tables from 2020—*without*
per-column special cases in code.

To see how the tables stay compact and readable, start with the two `enum`
definitions at the top of [disasm_opcodes.h]:

```c
enum {
    FIRST_SPECIAL = 0xf8,
    _ = FIRST_SPECIAL, REL, BYTE, PORT_BYTE, WORD, MEM_WORD, REG_Z
};

enum {
    GROUP_BRANCH_MISC      = 0000, /* 00h */
    GROUP_LD_ADD_16        = 0001, /* 01h */
    GROUP_LD_INDIRECT      = 0002, /* 02h */
    /* ... */
    GROUP_LD_REG           = 0100, /* 40h */
    GROUP_HALT             = 0166, /* 76h */
    GROUP_ALU_REG          = 0200, /* 80h */
    /* ... */
    GROUP_JP_CONDITIONAL   = 0302, /* C2h */
    /* ... */
};
```

In C, the leading zero marks octal, so each `GROUP_` constant's three digits
read directly as `x`, `y`, and `z`, naming the first opcode of an instruction
family that varies only in `y` (or in `y` and `z` for `LD r,r'` and `ALU r`).

Two layout choices keep every template field down to a single byte and save
both flash and code:

- **Column-major templates.** Instead of 36 adjacent triples,
  `opcodes.templates` stores three 36-byte columns (mnemonic, operand 1,
  operand 2). Stepping across the three fields simply adds `TEMPLATE_COUNT`
  (36) instead of multiplying the row number by three.
- **Four-byte table references (`LUT_REF`).** Because `lookup_t` is 288 bytes
  long, a raw byte offset wouldn't fit in a single template byte. `LUT_REF`
  divides C's compile-time field offset (`offsetof`) by four, so every
  lookup-table reference fits in `0–71` with no pointer table needed.

When `resolve_field` reads a template byte in the current map, it interprets
it like this:

| Template byte | Meaning |
| --- | --- |
| `0–63` | Wide `LUT8` reference (indexed by `y`) |
| `64–71` | Narrow `LUT4`/`LUT2` reference (indexed by `y & 3`) |
| `72–247` | Fixed literal token (no extra lookup) |
| `248–255` | Special tokens (`_`, `REL`, `BYTE`, `PORT_BYTE`, `WORD`, `MEM_WORD`, `REG_Z`) |

A lookup stops after one read. Even if an array entry holds a token below
`LUT_LIMIT` (72, the boundary where table references end and fixed literals
begin)—like `A` (14) inside `REG8`—only template fields can trigger a lookup,
and `REG_Z` is restricted to operand 2 by convention.

### Two examples in action

With those enums and layout rules in place, [disasm_opcodes.h] can describe an
entire instruction family in a single line. Take conditional jumps: all eight
share one template, differing only in `y`.

```c
LUT8(CONDITION, NZ, Z, NC, C, PO, PE, P, M)
BASE_OP(GROUP_JP_CONDITIONAL, JP, Y_LOOKUP(CONDITION), WORD)
```

`Y_LOOKUP(CONDITION)` tells the decoder to index `CONDITION` by `y`. Feed it
`CA 34 12`. In octal, `CAh` is `0312`: the outer digits (`x = 3`, `z = 2`)
match `GROUP_JP_CONDITIONAL` (`0302`), so the decoder lands on the same
template, looks up entry `y = 1` (`Z`) in `CONDITION`, reads the little-endian
word `1234h`, and prints `jp z, 1234h`. Conditional calls and returns reuse
that exact same `CONDITION` table.

Loads and stores play a similar trick. `LD_SYMMETRIC` lets me list each memory
operand followed by its register:

```c
LD_SYMMETRIC(BASE_OP, GROUP_LD_INDIRECT,
    MEM_BC, A,
    MEM_DE, A,
    MEM_WORD, HL,
    MEM_WORD, A)
```

Behind the scenes, the macro emits two eight-entry arrays: `DST` keeps the
pairs in order, and `SRC` swaps each pair. Watch what happens to
`DD 2A 34 12`:

| Step in [disasm.c] | Bytes read | Result |
| --- | --- | --- |
| `read_opcode` | `DD 2A` | Base map, opcode `2Ah`, index register `IX` |
| `decode_template` | — | `LD, HL, MEM_WORD` |
| `apply_index_prefix` | — | `LD, IX, MEM_WORD` |
| `append_literal` / `append_operand` | `34 12` | `ld ix, (1234h)` |

Opcode `2Ah` is `052` in octal (`z = 2`, `y = 5`). Row 2 of the template table
holds `{ LD, 10, 12 }`, where `10` and `12` are four-byte `LUT_REF` indices
(byte offsets `40` and `48` in `opcodes.luts`). Entry 5 of the destination
array yields `HL`, entry 5 of the source array yields `MEM_WORD`, and only
after `apply_index_prefix` swaps `HL` for `IX` does the formatter read `34 12`
for the address. Change just `2Ah` to `22h` (`y = 4`) and the exact same
template reverses direction to print `ld (1234h), ix`.

### Eleven `#include` passes instead of a code generator

Usually this is the point where someone reaches for a Python script to
generate C arrays from a text file. I wanted to avoid a separate generator
step and keep every numeric offset out of [disasm_opcodes.h], so [disasm.c]
simply includes [disasm_opcodes.h] **eleven times**, redefining the macros on
each pass.

```mermaid
flowchart LR
    accTitle: Three include phases of disasm_opcodes.h
    hdr["disasm_opcodes.h"] -->|"Unselected (1 pass)"| defs["Special tokens & group constants"]
    hdr -->|"DISASM_LITERALS (6 passes)"| lit["literals (PROGMEM)"]
    hdr -->|"DISASM_OPCODE_MAP (4 passes)"| chk["Compile-time checks"]
    chk -->|"Valid"| opc["opcodes (PROGMEM)"]
    chk -.->|"Invalid"| err["Compile error"]
```

- **Unselected (1 pass):** Declares the special tokens (`_` through `REG_Z`)
  and the octal `GROUP_` constants.
- **`DISASM_LITERALS` (6 passes):** Passes 1–4 declare the four fixed-width
  structs inside `spellings_t`. Pass 5 derives each literal `enum` value via
  `offsetof(spellings_t, ...)` and asserts it fits in six bits below `F8h`.
  Pass 6 initializes all four tables in one `PROGMEM` object. (Commit
  [`cee9f25`] later grouped the literals by category so each entry sits on its
  own readable line.)
- **`DISASM_OPCODE_MAP` (4 passes):** Passes 1–2 declare the wide and narrow
  arrays in `lookup_t`. Pass 3 computes each table's `LUT_REF` index and checks
  group starts, `REG_Z` placement, and fixed tokens staying at or above
  `LUT_LIMIT` (if adding a new `LUT4` ever bumps `LUT_LIMIT` past `LD`, the
  build catches it immediately). Pass 4 fills `opcodes` using C designated
  initializers—putting each entry directly at its own slot regardless of file
  order—after [`40d150a`] collapsed what used to be separate LUT and template
  passes into one.

That also gives me readable helper macros like `OP_LIST` (one instruction per
line in `y` order) and `LD_SYMMETRIC`. If you move a lookup table, all of its
references renumber themselves automatically.

## The plot twist: where the 1,722 bytes actually went

Before looking at the numbers, take a guess: after years of obsessing over
packing spellings and opcode tables, which part of the disassembler actually
dropped the most flash between the 2020 design and the 2026 overhaul?

All three builds below are stock Rev 6 firmware compiled with AVR GCC 7.3.0,
`-Os`, and LTO (full details in the [Rev 6 measurements]):

| Rev 6 firmware | Flash (bytes) | Δ flash | Static SRAM (bytes) |
| --- | ---: | ---: | ---: |
| 2020 decoder ([`b2945fe`]) | 88,420 | — | 3,865 |
| With decoding fixes ([`9ace449`]) | 88,552 | +132 | 3,865 |
| Optimized decoder ([`81563a2`]) | 86,830 | −1,722 | 3,865 |

With `FEAT_DISASM` turned off, the corrected build is 84,736 bytes and the
optimized one is 84,740 (the extra 4 bytes are the cost of making the hex
writer shared). That means the entire Z80 disassembler fell from **3,816 bytes
to 2,090 bytes**—and static SRAM didn't budge by a single byte.

Here's the breakdown of the 1,722 bytes saved:

| Code or data | Corrected (bytes) | Optimized (bytes) | Δ flash |
| --- | ---: | ---: | ---: |
| `disasm_mem` (with inlined decoding and listing) | 1,790 | 674 | −1,116 |
| Opcode tables | 620 | 396 | −224 |
| Separate triple lookup and register substitution | 132 | 0 | −132 |
| Operand formatting | 324 | 228 | −96 |
| `sprintf_P` wrapper | 96 | 0 | −96 |
| `disasm_next_byte` | 154 | 118 | −36 |
| Format strings, literal copy, and `cli_disasm` | 278 | 254 | −24 |
| Intel HEX output and shared hex writer | 176 | 186 | +10 |
| Spellings and their index | 340 | 332 | −8 |

The spellings only moved by **8 bytes**—not because strings don't matter, but
because my July 2020 length-grouped layout had already done almost all the
string compression six years earlier. Compressing the opcode tables saved a
solid 224 bytes. Yet nearly two thirds of the entire win—**1,116 bytes**—came
out of `disasm_mem`. On an 8-bit AVR, inlining a helper isn't free: copying
its body into the caller bloats code size and inflates the caller's register
saves and stack frame.

A few small tricks did the heavy lifting there (plus a couple of follow-up
cleanups):

- **Replacing `sprintf_P` with a shared hex writer.** Both Intel HEX output
  and the disassembler now share one 38-byte routine in [strutil.h]—handling
  uppercase and lowercase alike—saving 26 bytes net when both features are
  built. Ordering the immediate tokens as `BYTE`, `PORT_BYTE`, `WORD`,
  `MEM_WORD` lets bit 0 select parentheses and subtracting 2 drive the
  byte/word loop with a leading `0` whenever the high nibble is `a–f`.
- **Sharing decimal formatting.** `REL` branches (`jr`, `djnz`) and indexed
  displacements (`(ix+5)`, `(iy-128)`) share `append_displacement`, using an
  unsigned magnitude so `−128` fits cleanly and subtracting tens instead of
  pulling in division.
- **Taming AVR GCC's inlining.** GCC's heuristics shift dramatically after
  unrelated edits—in one prototype, forcing `append_literal` inline cost 122
  bytes, and letting GCC pick for `append_operand` cost 38. The current code
  pins `NOINLINE` on `append_operand`, `append_literal`, and
  `disasm_next_byte`, uses a shared `ALWAYS_INLINE` macro ([`ed6ad48`]) on the
  small helpers, and leaves `apply_index_prefix` as a plain `inline` hint
  (forcing both it and `read_opcode` inline actually added 2 bytes).
- **Shrinking the read window.** That 256-byte buffer had survived unchanged
  since May 2018. Cutting it to **16 bytes** in [`81563a2`] dropped
  `disasm_mem`'s local stack frame from 341 bytes down to 56 and cut `opfetch`
  watch traffic by 16×. Later, in [`7da7427`]–[`ed6ad48`] (after [`81e273f`]
  let `Ctrl+C` cancel long listings), I shrank it further to a **4-byte
  window** and swapped `printf_P` for `fputs`, deliberately trading **+162
  bytes** of flash to make single-stepping and opcode-fetch watches noticeably
  snappier.

## Knowing when to stop (and proving nothing broke)

Once the tables are small and clean, it's tempting to keep chasing every last
byte. My favorite example of where I drew the line is `LD_SYMMETRIC`. Storing
both directions of those load/store pairs takes 16 extra bytes of lookup data;
sharing them and flipping the low bit of `y` adds 10 bytes of decoding code.
You only net **6 bytes**, and you have to keep a special-case flag in the wide
lookup path (and keep every wide reference even). I gladly spent those six
bytes so every wide lookup follows one simple rule.

I also tested overlapping-word compression in prototypes—things like storing
`"nopopush"` so `nop`, `pop`, and `push` overlap. That shaved off 96 to 176
bytes of flash in isolation, which is tempting, but it turns a simple
spelling list into a puzzle where changing one word can shift unrelated
tokens. Keeping ordinary, independent strings was worth it—and the smallest
complete packed-text prototype actually ended up 36 bytes *larger* once
32-bit listing addresses and the rest of the decoder optimizations were
counted.

To make sure none of this cleverness broke an edge case, I compiled both
decoders on my PC with runtime memory-safety checks enabled and ran them
head-to-head:

- **2,949,120 instruction inputs** (all 15 chains of zero to three `DD`/`FD`
  prefixes × three maps × 256 opcodes × 256 data patterns)—text, length, and
  bytes consumed all matched.
- **177,586 listing lines** covering long ranges, single instructions,
  reversed bounds, 16-bit bus wrap, and 32-bit listing wrap.
- **131,072 simulated indexed-`CB` stepping cases** through the debugger's
  prefix state machine (plus a real Rev 6 run verifying `DD CB 05 46 00` stops
  on `bit 0, (ix+5)` at `0000h` and steps cleanly to `nop` at `0004h`).
- **694 assembled Z80 instructions** in [z80ops.asm] checked line-by-line
  against `z80asm`, a standard Z80 assembler ([`b7f2179`]).

If you want to dig through every rejected prototype—function-pointer dispatch,
5-bit packed mnemonics, overlapping string pools, and dozens of inlining
experiments—check out the [Rev 6 measurements] plan. And if you catch any
other clean tricks in [disasm.c], I'm always game to shave off another byte—as
long as I can still read the opcode map next week.

[assembled instruction fixture]: ../../firmware/test/fixtures/z80ops.asm
[Decoding Z80 Opcodes]: https://www.z80.info/decoding.htm
[The Undocumented Z80 Documented]:
  https://www.z80.info/zip/z80-documented.pdf#page=13
[disasm_opcodes.h]: ../../firmware/lib/util/disasm_opcodes.h
[disasm.c]: ../../firmware/lib/util/disasm.c
[strutil.h]: ../../firmware/lib/util/strutil.h
[z80.c]: ../../firmware/lib/bus/z80.c
[z80ops.asm]: ../../firmware/test/fixtures/z80ops.asm
[Rev 6 measurements]:
  ../developer/plans/complete/firmware/disassembler-size.md
[`82fa5c4`]: https://github.com/jblang/z80ctrl/commit/82fa5c482fd1c0a83e04881718edb14adba8d4df
[`f127f4c`]: https://github.com/jblang/z80ctrl/commit/f127f4ca93d2a10e53a20b6c948f6721b25b5658
[`a4ac416`]: https://github.com/jblang/z80ctrl/commit/a4ac416e5f12b1caf4b40eb0d3292d4843fed01d
[`d257b44`]: https://github.com/jblang/z80ctrl/commit/d257b44962a8016624e5a2c2689364f2deb54171
[`3f7a718`]: https://github.com/jblang/z80ctrl/commit/3f7a718a028c5c55a517025ef723bdb93d24e5e4
[`99e537b`]: https://github.com/jblang/z80ctrl/commit/99e537b15f97654121939e53f8f24069b6bfed64
[`9ea917b`]: https://github.com/jblang/z80ctrl/commit/9ea917b44a264493332308291d678b5f34a657b7
[`disasm` branch]: https://github.com/jblang/z80ctrl/tree/disasm
[`0a76a58`]: https://github.com/jblang/z80ctrl/commit/0a76a58bd37b124ff8077aeb2cc77861b96c1f71
[`1b8c2e3`]: https://github.com/jblang/z80ctrl/commit/1b8c2e31fd5466171f9f605bc391389ab53ee2b6
[`b2945fe`]: https://github.com/jblang/z80ctrl/commit/b2945feb9c53950fa4523423a586236ad020de5f
[`9ace449`]: https://github.com/jblang/z80ctrl/commit/9ace4496c32c5033858f760ff8954f3c6431910f
[`81563a2`]: https://github.com/jblang/z80ctrl/commit/81563a25bb782473d3cd2e8e4736bb2512abb5bd
[`b7f2179`]: https://github.com/jblang/z80ctrl/commit/b7f21799f29fae462b0f2ed54bc1d6df59708137
[`81e273f`]: https://github.com/jblang/z80ctrl/commit/81e273f8f6884c455d0bd861973bcd02698b0739
[`40d150a`]: https://github.com/jblang/z80ctrl/commit/40d150a973551ec4207e560e4b34ed94385fea57
[`cee9f25`]: https://github.com/jblang/z80ctrl/commit/cee9f25fc608bf692a404b526789a6a9ffd53541
[`7da7427`]: https://github.com/jblang/z80ctrl/commit/7da74278b790ece0042ead4d1be4b43100506a31
[`ed6ad48`]: https://github.com/jblang/z80ctrl/commit/ed6ad48d0416c0dbcf5cb01ffe0d54681bb07034
