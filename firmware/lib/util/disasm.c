/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR a PARTICULAR PURPOSE AND NONINFRINGEMENT. in NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER in AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, out OF OR in CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS in THE SOFTWARE.
 */

/**
 * @file
 * @ingroup utilities
 * @brief Z80 disassembler.
 *
 * Start at disasm_ctx() to follow one instruction. For `DD 2A 34 12`,
 * read_opcode() remembers IX and selects opcode 2Ah in the base map.
 * decode_template() returns `LD, HL, MEM_WORD`. apply_index_prefix()
 * replaces HL with IX. Only then does append_operand() read 34h and
 * 12h to finish `ld ix, (1234h)`.
 *
 * @section disasm_tables From opcode to tokens
 * The decoding logic and instruction notation follow
 * [Decoding Z80 Opcodes](https://www.z80.info/decoding.htm),
 * including the x, y, z opcode fields and the `nop8` mnemonic
 * for undefined ED opcodes that execute as eight-cycle NOPs.
 *
 * Each opcode group in disasm_opcodes.h shares a three-byte template.
 * For example, GROUP_LD_REG starts at opcode 40h. ROW_LD_REG indexes
 * the same row in each of the three columns in opcodes.templates[].
 * Its fields are LD, LUT_REG8 and REG_Z.
 *
 * resolve_field() interprets each field once. REG_Z selects REG8 by z.
 * Values below LUT_LIMIT select a lookup table (LUT) by its offset
 * in four-byte units and index it by y (y & 3 for short tables).
 * All other values are fixed tokens.
 *
 * @code{.txt}
 * Opcode   Stored fields        Resolved tokens
 * 04h      INC, 16, _           INC, B, _
 * A8h      38, 40, REG_Z        XOR, _, B
 * 2Ah      LD, 10, 12           LD, HL, MEM_WORD
 * @endcode
 * References are decimal for the current table order. In the first two
 * rows, B is token 8. Only template fields can select tables, so the
 * lookup stops there. Either operand slot can be empty (`_`).
 *
 * @subsection disasm_ld_example How DD 2A 34 12 becomes `ld ix, (1234h)`
 * The following definition in disasm_opcodes.h pairs each store with
 * the load that reverses its operands.
 * @code
 * LD_SYMMETRIC(BASE_OP, GROUP_LD_INDIRECT,
 *     MEM_BC, A, MEM_DE, A, MEM_WORD, HL, MEM_WORD, A)
 * @endcode
 * This generates one template and two named arrays in flash.
 * @code{.txt}
 * templates[2] = LD, templates[38] = 10, templates[74] = 12
 * GROUP_LD_INDIRECT_DST = { MEM_BC, A, MEM_DE, A, MEM_WORD, HL, MEM_WORD, A }
 * GROUP_LD_INDIRECT_SRC = { A, MEM_BC, A, MEM_DE, HL, MEM_WORD, A, MEM_WORD }
 * @endcode
 * Opcode 2Ah is octal 052. In the base map, z = 2 selects row 2.
 * LD is fixed. Both operands use y = 5 in their respective arrays.
 * @code{.txt}
 * operand    field  byte offset      token
 * destination   10  10 * 4 + 5 = 45  HL
 * source        12  12 * 4 + 5 = 53  MEM_WORD
 *
 * decode_template()     LD, HL, MEM_WORD
 * apply_index_prefix()  LD, IX, MEM_WORD     DD selects IX
 * formatted text        ld ix, (1234h)       34 12 supplies the address
 * @endcode
 * Changing 2Ah to 22h changes y from 5 to 4 and swaps the operands,
 * giving `ld (1234h), ix`.
 *
 * @section disasm_literals Literal tokens
 * Two tokens can share a spelling when they behave differently. IX prints
 * as `ix`, while MEM_IX supplies the register name in `(ix+5)`. JP_IX
 * already includes the parentheses because `jp (ix)` has no displacement.
 * FIXED_HL keeps `ex de, hl` unchanged under DD or FD.
 * See @ref disasm_spellings for the list in disasm_opcodes.h.
 * Each length has its own table in the literals structure.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "memory.h"

#include "compiler.h"
#include "harvard.h"
#include "strutil.h"
#include "term.h"

#include "disasm.h"
#include "disasm_opcodes.h"

/* Literal tables ---------------------------------------------------------- */

/* The top two bits of a literal token encode length minus one. The low
 * six select a slot in that length's table. For example, CP is the first
 * two-character spelling, so its token is 40h and its slot is zero. */

/** @brief Select the literal entries for the six passes below. */
#define DISASM_LITERALS
/** @brief Ignore spellings of other lengths while declaring a table. */
#define SKIP_LITERAL(name, text)
/** @brief Reserve exactly the printed characters, without a terminator. */
#define TOKEN_MEMBER(name, text) char name[sizeof(text) - 1];

/** @brief Four fixed-width tables sharing a base address in flash.
 * Each of the first four passes declares the members of one table
 * in source order. Only the selected length expands to TOKEN_MEMBER.
 */
typedef struct {
    struct {
/** @brief Declare one-character spellings in the first table. */
#define L1 TOKEN_MEMBER
#define L2 SKIP_LITERAL
#define L3 SKIP_LITERAL
#define L4 SKIP_LITERAL
#include "disasm_opcodes.h"
    } one; /**< Tokens 00h–3Fh. */
    struct {
#undef L1
#undef L2
#define L1 SKIP_LITERAL
/** @brief Declare two-character spellings in the second table. */
#define L2 TOKEN_MEMBER
#include "disasm_opcodes.h"
    } two; /**< Tokens 40h–7Fh. */
    struct {
#undef L2
#undef L3
#define L2 SKIP_LITERAL
/** @brief Declare three-character spellings in the third table. */
#define L3 TOKEN_MEMBER
#include "disasm_opcodes.h"
    } three; /**< Tokens 80h–BFh. */
    struct {
#undef L3
#undef L4
#define L3 SKIP_LITERAL
/** @brief Declare four-character spellings in the fourth table. */
#define L4 TOKEN_MEMBER
#include "disasm_opcodes.h"
    } four; /**< Tokens C0h–F7h. */
} spellings_t;
#undef L1
#undef L2
#undef L3
#undef L4
#undef TOKEN_MEMBER
#undef SKIP_LITERAL

/* Only the start of each table must fit in a byte. */
_Static_assert(offsetof(spellings_t, four) <= UINT8_MAX, "literal table offset exceeds one byte");

/* The last two passes use every entry. Supply its table and width. */
#define L1(name, text) LITERAL(one,   1, name, text)
#define L2(name, text) LITERAL(two,   2, name, text)
#define L3(name, text) LITERAL(three, 3, name, text)
#define L4(name, text) LITERAL(four,  4, name, text)

/** @brief Pass 5 derives each token from the position of its spelling.
 * Subtract the table start before dividing by the slot width.
 * Reject length mismatches, slot overflow and reserved token values.
 */
#define LITERAL(table, width, name, text) \
    enum { name = ((width - 1) << 6) + \
           (offsetof(spellings_t, table.name) - offsetof(spellings_t, table)) / width }; \
    _Static_assert(sizeof(text) == width + 1 && (name >> 6) == width - 1 && \
                   (int)name < FIRST_SPECIAL, "invalid literal " #name);
#include "disasm_opcodes.h"
#undef LITERAL

/** @brief Pass 6 fills all four tables in flash by member name. */
static const spellings_t literals PROGMEM = {
#define LITERAL(table, width, name, text) .table.name = text,
#include "disasm_opcodes.h"
#undef LITERAL
};
#undef L1
#undef L2
#undef L3
#undef L4
#undef DISASM_LITERALS

/* Index substitution uses the distance between these register tokens. */
_Static_assert(MEM_IY == MEM_IX + 1 && JP_IY == JP_IX + 1,
               "indexed memory and JP require consecutive IX/IY pairs");
_Static_assert(IY == IX + 1 && L == H + 1, "expected consecutive IX/IY and H/L tokens");
_Static_assert(IXL == IXH + 1 && IYH == IXH + 2 && IYL == IXH + 3,
               "expected IXH, IXL, IYH, IYL in order");

/* Template selection ------------------------------------------------------ */

/* Read the three octal digits of the opcode as x, y, z. In LD r,r'
 * (x = 1), y selects the destination and z the source. */
/** @brief Top two opcode bits. */
#define OP_X(code) ((code) >> 6)
/** @brief Middle three opcode bits. */
#define OP_Y(code) (((code) >> 3) & 7)
/** @brief Low three opcode bits. */
#define OP_Z(code) ((code) & 7)

/** @brief First row of each instruction family in templates[].
 * The first three families each span eight rows, one per z.
 */
enum {
    ROW_BASE_X0 = 0,                 /**< 00h–3Fh, loads, arithmetic and branches. */
    ROW_BASE_X3 = ROW_BASE_X0 + 8,   /**< C0h–FFh, control, stack, I/O and ALU. */
    ROW_ED_X1 = ROW_BASE_X3 + 8,     /**< ED 40h–7Fh, including I/O and interrupts. */
    ROW_LD_REG = ROW_ED_X1 + 8,      /**< LD r,r' including memory, except HALT. */
    ROW_ALU_REG,                     /**< ALU with register or memory source. */
    ROW_CB,                          /**< Rotate/shift, BIT, RES and SET in x order. */
    ROW_HALT = ROW_CB + 4,           /**< 76h replaces LD (HL),(HL). */
    ROW_ED_UNDEFINED,                /**< Unassigned ED opcodes print as NOP8. */
    ROW_ED_BLOCK,                    /**< Transfer, compare, input and output by z. */
    TEMPLATE_COUNT = ROW_ED_BLOCK + 4 /**< Number of instruction templates. */
};

_Static_assert(ROW_ALU_REG == ROW_LD_REG + 1, "register templates must follow x order");

/* Use the same expression to place each template in flash and find it
 * at run time. BASE_TEMPLATE(GROUP_JP_CONDITIONAL) and BASE_TEMPLATE(0xCA)
 * select the same row because only y differs. Pass arguments without
 * side effects since the macros can evaluate them more than once. */

/** @brief The register groups follow x order, LD then ALU, with HALT at 76h. */
#define REGISTER_TEMPLATE(code) \
    ((code) == GROUP_HALT ? ROW_HALT : ROW_LD_REG + (OP_X(code) - 1))
/** @brief Only the two mixed base groups need separate templates by z. */
#define BASE_TEMPLATE(code) \
    ((OP_X(code) == 1 || OP_X(code) == 2) ? REGISTER_TEMPLATE(code) : \
     (OP_X(code) == 0 ? ROW_BASE_X0 : ROW_BASE_X3) + OP_Z(code))
/** @brief Match ED block instructions with one octal mask.
 * In 0344, the 3 masks both bits of x and the two 4s mask the high
 * bits of y and z. Comparing with 0240 requires x = 2, y >= 4 and z < 4.
 */
#define IS_ED_BLOCK(code) (((code) & 0344) == GROUP_BLOCK_TRANSFER)
/** @brief ED has two groups indexed by z and a fallback for undefined opcodes. */
#define ED_TEMPLATE(code) \
    (OP_X(code) == 1 ? ROW_ED_X1 + OP_Z(code) : \
     IS_ED_BLOCK(code) ? ROW_ED_BLOCK + OP_Z(code) : ROW_ED_UNDEFINED)
/** @brief CB uses x for the operation group and z for the target. */
#define CB_TEMPLATE(code) (ROW_CB + OP_X(code))

/* Many opcodes select the same template. Only the first opcode of each
 * group can define it. The ED fallback has no group start to check. */
/** @brief The two mixed BASE ranges each have one group per value of z. */
#define IS_BASE_GROUP_START(code) \
    (((code) >= GROUP_BRANCH_MISC && (code) <= GROUP_ACCUMULATOR_MISC) || \
     (code) == GROUP_LD_REG || (code) == GROUP_HALT || (code) == GROUP_ALU_REG || \
     ((code) >= GROUP_RET_CONDITIONAL && (code) <= GROUP_RESTART))
/** @brief ED has eight ordinary groups and four block groups. */
#define IS_ED_GROUP_START(code) \
    (((code) >= GROUP_IN_PORT_C && (code) <= GROUP_ED_MISC) || \
     ((code) >= GROUP_BLOCK_TRANSFER && (code) <= GROUP_BLOCK_OUTPUT))
/** @brief The first opcode in each CB group has y = 0 and z = 0. */
#define IS_CB_GROUP_START(code) (((code) & ~0300) == 0)

/** @brief Field positions within each instruction template. */
enum {
    MNEMONIC,   /**< Instruction name or lookup. */
    OPERAND1,   /**< First operand or lookup. */
    OPERAND2,   /**< Second operand, lookup or REG_Z. */
    FIELD_COUNT /**< Number of fields per template. */
};

/* Opcode definitions ------------------------------------------------------ */

/** @brief Select the opcode rows for the four passes below.
 * Each pass supplies its own TEMPLATE, LUT8 and LUT4 macros.
 */
#define DISASM_OPCODE_MAP

/** @brief Define a template for instructions without a CB or ED prefix. */
#define BASE_OP(code, ...) \
    TEMPLATE(BASE_TEMPLATE(code), IS_BASE_GROUP_START(code), __VA_ARGS__)
/** @brief Define a template for an ED instruction or block operation. */
#define ED_OP(code, ...) \
    TEMPLATE(ED_TEMPLATE(code), IS_ED_GROUP_START(code), __VA_ARGS__)
/** @brief Define a template for a CB rotate, shift or bit operation. */
#define CB_OP(code, ...) \
    TEMPLATE(CB_TEMPLATE(code), IS_CB_GROUP_START(code), __VA_ARGS__)
/** @brief Fallback for unassigned ED encodings. */
#define ED_DEFAULT_OP(op) TEMPLATE(ROW_ED_UNDEFINED, true, op, _, _)

/** @brief Repeat the pair so LUT2 can use the same indexing as LUT4. */
#define LUT2(name, even, odd) LUT4(name, even, odd, even, odd)

/** @brief Generate destination and source tables for four load/store pairs.
 * Even y stores the register in memory. Odd y loads it from memory.
 * Both tables use y directly.
 */
#define LD_SYMMETRIC(map, group, mem0, reg0, mem1, reg1, mem2, reg2, mem3, reg3) \
    LUT8(group##_DST, mem0, reg0, mem1, reg1, mem2, reg2, mem3, reg3) \
    LUT8(group##_SRC, reg0, mem0, reg1, mem1, reg2, mem2, reg3, mem3) \
    map(group, LD, Y_LOOKUP(group##_DST), Y_LOOKUP(group##_SRC))

/* OP_LIST turns each column of tuples into a LUT8 so the decoder
 * can use the same lookup for every group, even when all fields vary.
 * For example, when pick is OP_ARG1 and a is (JP, WORD, _), the expression
 * "pick a" becomes OP_ARG1(JP, WORD, _) and contributes WORD to the table. */
/** @brief Extract the mnemonic from one instruction. */
#define OP_NAME(op, ...) op
/** @brief Extract the operand from a two-field tuple. */
#define OP_ONLY_ARG(op, arg1) arg1
/** @brief Extract the first operand from one instruction. */
#define OP_ARG1(op, arg1, arg2) arg1
/** @brief Extract the second operand from one instruction. */
#define OP_ARG2(op, arg1, arg2) arg2
/** @brief Select one field from all eight instructions in y order. */
#define FIELD_LUT(name, pick, a, b, c, d, e, f, g, h) \
    LUT8(name, pick a, pick b, pick c, pick d, pick e, pick f, pick g, pick h)
/** @brief Emit a template and three LUTs for a group with no fixed fields. */
#define OP_LIST(map, group, ...) \
    FIELD_LUT(group##_OP, OP_NAME, __VA_ARGS__) \
    FIELD_LUT(group##_ARG1, OP_ARG1, __VA_ARGS__) \
    FIELD_LUT(group##_ARG2, OP_ARG2, __VA_ARGS__) \
    map(group, Y_LOOKUP(group##_OP), Y_LOOKUP(group##_ARG1), Y_LOOKUP(group##_ARG2))
/** @brief Omit the LUT for operand two when every instruction leaves it blank. */
#define OP_LIST_1ARG(map, group, ...) \
    FIELD_LUT(group##_OP, OP_NAME, __VA_ARGS__) \
    FIELD_LUT(group##_ARG1, OP_ONLY_ARG, __VA_ARGS__) \
    map(group, Y_LOOKUP(group##_OP), Y_LOOKUP(group##_ARG1), _)

/* Opcode tables ----------------------------------------------------------- */

/** @brief Named token arrays in flash, grouped by the number of entries.
 * Passes 1 and 2 preserve opcode map order within each group.
 * LUT2 repeats its pair to fill a four-entry row.
 */
typedef struct {
/** @brief Skip templates while declaring the lookup tables. */
#define TEMPLATE(index, valid_start, op, arg1, arg2)
    struct {
/** @brief Pass 1 declares the eight-entry tables. */
#define LUT8(name, ...) uint8_t name[8];
#define LUT4(name, ...)
#include "disasm_opcodes.h"
#undef LUT4
#undef LUT8
    } wide; /**< Indexed by all three bits of y or z. */
    struct {
/** @brief Pass 2 declares the four-entry tables. */
#define LUT8(name, ...)
#define LUT4(name, ...) uint8_t name[4];
#include "disasm_opcodes.h"
#undef LUT4
#undef LUT8
#undef TEMPLATE
    } narrow; /**< Indexed by the low two bits of y. */
} lookup_t;

/* The structure exceeds 256 bytes. Four-byte units keep each reference
 * in a single template byte without a table of pointers. */
/** @brief Convert a named array's byte offset to a template field. */
#define LUT_REF(member) (offsetof(lookup_t, member) / 4)

enum {
    FIRST_LUT4 = LUT_REF(narrow), /**< First table indexed by y & 3. */
    LUT_LIMIT = sizeof(lookup_t) / 4 /**< First value available for fixed tokens. */
};

/* Pass 3 numbers the LUTs and checks direct template fields. Substitute
 * LUT_LIMIT for each Y_LOOKUP so only fixed tokens can fail the lower
 * bound check. Pass 4 emits the actual references. */
/** @brief Exempt table references from the fixed-token check. */
#define Y_LOOKUP(name) LUT_LIMIT
/** @brief Number each eight-entry table by its offset in lookup_t. */
#define LUT8(name, ...) enum { LUT_##name = LUT_REF(wide.name) };
/** @brief Number each four-entry table by its offset in lookup_t. */
#define LUT4(name, ...) enum { LUT_##name = LUT_REF(narrow.name) };
/** @brief Check the group start, fixed tokens and operand 2 convention for REG_Z. */
#define TEMPLATE(index, valid_start, op, arg1, arg2) \
    _Static_assert(valid_start, "expected the first opcode of a group in " #index); \
    _Static_assert((int)(op) != REG_Z && (int)(arg1) != REG_Z, \
                   "REG_Z is only valid in operand 2 of " #index); \
    _Static_assert((int)(op) >= LUT_LIMIT && (int)(arg1) >= LUT_LIMIT && \
                   (int)(arg2) >= LUT_LIMIT, \
                   "fixed token below LUT_LIMIT in " #index);
#include "disasm_opcodes.h"
#undef TEMPLATE
#undef Y_LOOKUP
#undef LUT8
#undef LUT4
#undef IS_CB_GROUP_START
#undef IS_ED_GROUP_START
#undef IS_BASE_GROUP_START

_Static_assert((int)LUT_REG8 < FIRST_LUT4, "REG_Z requires LUT8(REG8, ...)");

/** @brief Lookup tables and instruction templates in one flash object. */
typedef struct {
    lookup_t luts; /**< Named arrays of resolved tokens. */
    uint8_t templates[FIELD_COUNT * TEMPLATE_COUNT]; /**< One column per field. */
} opcode_tables_t;

/** @brief Select a named table using y. */
#define Y_LOOKUP(name) LUT_##name

/** @brief Pass 4 initializes the lookup tables and templates together.
 * Designated initializers let each group supply both in opcode map order.
 */
static const opcode_tables_t opcodes PROGMEM = {
/** @brief Store all eight tokens in y order. */
#define LUT8(name, y0, y1, y2, y3, y4, y5, y6, y7) \
    .luts.wide.name = { y0, y1, y2, y3, y4, y5, y6, y7 },
/** @brief Store the four tokens selected by the low two bits of y. */
#define LUT4(name, y0, y1, y2, y3) .luts.narrow.name = { y0, y1, y2, y3 },
/** @brief Store each field at the opcode-derived row in its column. */
#define TEMPLATE(index, valid_start, op, arg1, arg2) \
    .templates[MNEMONIC * TEMPLATE_COUNT + (index)] = op, \
    .templates[OPERAND1 * TEMPLATE_COUNT + (index)] = arg1, \
    .templates[OPERAND2 * TEMPLATE_COUNT + (index)] = arg2,
#include "disasm_opcodes.h"
#undef TEMPLATE
#undef LUT4
#undef LUT8
#undef Y_LOOKUP
};

/* The final step past operand 2 must also fit in the loop counter. */
_Static_assert(sizeof opcodes.templates + TEMPLATE_COUNT - 1 <= UINT8_MAX,
               "template offset exceeds one byte");

#undef OP_LIST_1ARG
#undef OP_LIST
#undef FIELD_LUT
#undef OP_ARG2
#undef OP_ARG1
#undef OP_ONLY_ARG
#undef OP_NAME
#undef LD_SYMMETRIC
#undef LUT2
#undef ED_DEFAULT_OP
#undef CB_OP
#undef ED_OP
#undef BASE_OP
#undef DISASM_OPCODE_MAP

/* Instruction decoding ---------------------------------------------------- */

/* See docs/developer/plans/complete/firmware/disassembler-size.md for the Rev 6 inlining trials. */
#if defined(__AVR__) && defined(__OPTIMIZE__)
/** @brief Inline selected decoder and numeric helpers in optimized AVR builds. */
#define DISASM_INLINE inline __attribute__((always_inline))
#else
/** @brief Allow ordinary inlining in host and unoptimized builds. */
#define DISASM_INLINE inline
#endif

/** @brief Byte source shared by the decoder and immediate operand formatters. */
typedef uint8_t (*read_byte_t)(void*);

/** @brief Opcode maps after consuming any DD or FD prefixes. */
enum {
    BASE_MAP = 0, /**< Default map for unprefixed instructions and those prefixed only by DD or FD. */
    CB_MAP = 0xcb, /**< Rotates, shifts and bit operations. */
    ED_MAP = 0xed /**< Extended instructions. */
};

/** @brief Prefix state and opcode, with room for the indexed displacement. */
typedef struct {
    uint8_t map;        /**< BASE_MAP, CB_MAP or ED_MAP. */
    uint8_t byte;       /**< Final opcode byte. */
    uint8_t memory;     /**< MEM_HL, MEM_IX or MEM_IY for the effective prefix. */
    int8_t offset;      /**< Signed displacement. Only indexed CB reads it before the opcode. */
} opcode_t;

/** @brief Resolved template fields, with immediate values still in the input. */
typedef struct {
    uint8_t mnemonic; /**< Always a literal after decoding. */
    uint8_t first;    /**< First operand token or _. */
    uint8_t second;   /**< Second operand token or _. */
} instruction_t;

/** @brief Consume prefixes and the opcode, including an intervening CB displacement.
 * @param op Receives the opcode and effective prefix state.
 * @param input Byte source.
 * @param ctx Context passed to input.
 */
static DISASM_INLINE void read_opcode(opcode_t* op, read_byte_t input, void* ctx)
{
    /* The last DD or FD wins. */
    op->memory = MEM_HL;
    for (uint8_t prefixes = 1; ; prefixes++) {
        op->byte = input(ctx);
        if (op->byte == 0xdd)
            op->memory = MEM_IX;
        else if (op->byte == 0xfd)
            op->memory = MEM_IY;
        else
            break;
        if (prefixes == 4) {
            /* Three prefixes plus a four-byte ED instruction fill the
             * seven-byte input budget. On a fourth prefix, decode NOP
             * without fetching another byte. NOP ignores IX and IY. */
            op->byte = 0x00;
            break;
        }
    }

    /* DD CB d op and FD CB d op put the displacement before the opcode.
     * After CB or ED the final byte is always an opcode, even if it has
     * the same value as a prefix. */
    op->map = BASE_MAP;
    op->offset = 0;
    if (op->byte == ED_MAP || op->byte == CB_MAP) {
        op->map = op->byte;
        if (op->map == ED_MAP)
            op->memory = MEM_HL; /* ED ignores index prefixes. */
        else if (op->memory != MEM_HL)
            op->offset = input(ctx);
        op->byte = input(ctx);
    }
}

/** @brief Select a template with the same rules that placed it in flash.
 * @param map Effective opcode map.
 * @param opcode Final opcode byte.
 * @return Position in templates.
 */
static DISASM_INLINE uint8_t select_template(uint8_t map, uint8_t opcode)
{
    switch (map) {
    case CB_MAP:
        return CB_TEMPLATE(opcode);
    case ED_MAP:
        return ED_TEMPLATE(opcode);
    default:
        return BASE_TEMPLATE(opcode);
    }
}

/** @brief Return a fixed token or look one up in flash.
 * All three fields share this resolver. Pass 3 restricts REG_Z to operand 2.
 * See @ref disasm_ld_example for a load and store that share a template.
 * @param field Address of a field in the selected instruction template.
 * @param y Bits 5..3 of the opcode.
 * @param z Bits 2..0 of the opcode, used only for REG_Z.
 * @return Mnemonic or operand token.
 */
static DISASM_INLINE uint8_t resolve_field(const uint8_t* field, uint8_t y, uint8_t z)
{
    uint8_t value = pgm_read_byte(field);
    if (value == REG_Z) {
        value = LUT_REG8;
        y = z;
    } else if (value >= LUT_LIMIT) {
        return value;
    }

    if (value >= FIRST_LUT4)
        y &= 3;
    const uint8_t* bytes = (const uint8_t*)&opcodes.luts;
    return pgm_read_byte(&bytes[value * 4 + y]);
}

/** @brief Resolve the three template fields using the opcode's y and z digits.
 * @param op Opcode and effective map.
 * @return Instruction before IX or IY substitution.
 */
static DISASM_INLINE instruction_t decode_template(const opcode_t* op)
{
    uint8_t y = OP_Y(op->byte);
    uint8_t z = OP_Z(op->byte);
    uint8_t row = select_template(op->map, op->byte);
    uint8_t tokens[FIELD_COUNT];
    uint8_t* next = tokens;
    for (uint8_t offset = row; offset < sizeof opcodes.templates; offset += TEMPLATE_COUNT)
        *next++ = resolve_field(&opcodes.templates[offset], y, z);
    return (instruction_t){ tokens[MNEMONIC], tokens[OPERAND1], tokens[OPERAND2] };
}

/** @brief Replace HL, H or L when neither operand is (HL).
 * @param token Operand token. FIXED_HL in EX DE,HL stays unchanged.
 * @param pair IX or IY.
 * @param bias Distance from H and L to the selected index halves.
 * @return Register token after substitution.
 */
static DISASM_INLINE uint8_t substitute_register(uint8_t token, uint8_t pair, uint8_t bias)
{
    if (token == HL)
        return pair;
    if (token == H || token == L)
        return token + bias;
    return token;
}

/** @brief Apply DD or FD to the operands and read any trailing displacement.
 * Use a plain inline hint here. Forcing both this function and read_opcode()
 * inline grew the Rev 6 image by two bytes with AVR GCC 7.3.0.
 * @param inst Instruction to update.
 * @param op Prefix state and displacement.
 * @param input Byte source.
 * @param ctx Context passed to input.
 * @return Register receiving a copy of an indexed CB result, or MEM_HL if there is no copy.
 */
static inline uint8_t apply_index_prefix(instruction_t* inst, opcode_t* op,
                                         read_byte_t input, void* ctx)
{
    /* IX comes first in each token pair, followed by IY. */
    uint8_t memory = op->memory;
    uint8_t pair_index = memory - MEM_IX;
    if (op->map == CB_MAP) {
        /* Indexed CB always operates on memory. Save the register named
         * by z before replacing it with memory. BIT never copies a result,
         * and z = 6 (MEM_HL) means there is no register destination. */
        uint8_t target = inst->second;
        inst->second = memory;
        if (inst->mnemonic != BIT)
            return target;
    } else if (inst->first == MEM_HL || inst->second == MEM_HL) {
        /* Leave the other operand alone. DD 66 05 loads H from (IX+5),
         * even though DD 65 uses IXH and IXL. JP shares the spelling
         * (HL) but jumps to the register value. Its indexed forms use
         * (IX) or (IY) without consuming a displacement. */
        if (inst->mnemonic == JP)
            memory = JP_IX + pair_index;
        else
            op->offset = input(ctx);
        if (inst->first == MEM_HL)
            inst->first = memory;
        else
            inst->second = memory;
    } else {
        /* IXH, IXL, IYH, IYL are consecutive. Both halves use the
         * same offset from H and L for a given index register. */
        uint8_t bias = IXH - H + 2 * pair_index;
        inst->first = substitute_register(inst->first, IX + pair_index, bias);
        inst->second = substitute_register(inst->second, IX + pair_index, bias);
    }
    return MEM_HL;
}

/* Formatting -------------------------------------------------------------- */

/** @brief Write one character and advance the output cursor.
 * Separating the store from the increment lets AVR GCC use a single
 * post-increment store in the literal loop and several operand paths.
 * @param output Cursor with space for one character.
 * @param value Character to write.
 * @return Cursor after the character.
 */
static DISASM_INLINE char* append_char(char* output, char value)
{
    *output = value;
    return output + 1;
}

/** @brief Append a spelling from flash without a terminator.
 * @param output Cursor with room for the spelling, at most four bytes.
 * @param token Literal token after any table lookup.
 * @return Cursor immediately after the literal.
 */
static NOINLINE char* append_literal(char* output, uint8_t token)
{
    static const uint8_t offsets[] PROGMEM = {
        offsetof(spellings_t, one), offsetof(spellings_t, two),
        offsetof(spellings_t, three), offsetof(spellings_t, four)
    };
    uint8_t length_class = token >> 6;
    uint8_t len = length_class + 1;
    /* At most 63 slots to skip, each at most four bytes. */
    uint8_t slot_offset = (token & 0x3f) * len;
    const char* table = (const char*)&literals + pgm_read_byte(&offsets[length_class]);
    const char* src = table + slot_offset;
    /* The class counts bytes after the first. Decrementing zero wraps
     * to UINT8_MAX, outside the four valid classes. */
    do {
        output = append_char(output, pgm_read_byte(src++));
    } while (--length_class < sizeof offsets);
    return output;
}

/* Immediate tokens are two consecutive pairs. The odd member of
 * each pair prints in parentheses. */
_Static_assert((BYTE & 1) == 0 && PORT_BYTE == BYTE + 1 &&
               WORD == BYTE + 2 && MEM_WORD == WORD + 1,
               "expected BYTE, PORT_BYTE, WORD, MEM_WORD in order");

/** @brief Append a hexadecimal byte or little-endian word.
 * @param output Current output cursor, after any opening parenthesis.
 * @param token BYTE, PORT_BYTE, WORD or MEM_WORD.
 * @param input Byte callback for the immediate value.
 * @param ctx Context passed to input.
 * @return Cursor immediately after the hexadecimal suffix.
 */
static DISASM_INLINE char* append_immediate(char* output, uint8_t token,
                                            read_byte_t input, void* ctx)
{
    uint8_t low = input(ctx);
    /* Read low byte first, print high byte first. Sharing one call to
     * append_hex_byte() keeps the word and byte cases small on AVR. */
    uint8_t byte = token >= WORD ? input(ctx) : low;
    /* Prefix a hex number starting with a letter so the assembler
     * won't interpret it as a symbol. */
    if (byte >= 0xa0)
        output = append_char(output, '0');
    do {
        output = append_hex_byte(output, byte, HEX_LOWER);
        byte = low;
        /* WORD and MEM_WORD become BYTE and PORT_BYTE for the low byte.
         * Both byte tokens fall below BYTE and end the loop. */
        token -= WORD - BYTE;
    } while (token >= BYTE);
    return append_char(output, 'h');
}

/** @brief Append a signed decimal displacement, including a minus sign if needed.
 * @param output Current output cursor, after any explicit plus sign.
 * @param offset Signed byte from the instruction.
 * @return Cursor immediately after the digits.
 */
static DISASM_INLINE char* append_displacement(char* output, int8_t offset)
{
    /* Negating -128 gives 128, which needs an unsigned byte. */
    uint8_t magnitude = offset;
    if (offset < 0) {
        output = append_char(output, '-');
        magnitude = -offset;
    }
    if (magnitude >= 10) {
        if (magnitude >= 100) {
            output = append_char(output, '1');
            magnitude -= 100;
        }
        /* After the hundreds digit, at most nine subtractions take the
         * place of decimal division on the AVR. */
        char tens = '0';
        while (magnitude >= 10) {
            tens++;
            magnitude -= 10;
        }
        output = append_char(output, tens);
    }
    return append_char(output, '0' + magnitude);
}

/** @brief Append an operand and consume immediate bytes when needed.
 * On Rev 6, keeping this helper out of line lets both operand slots
 * share one copy of the inlined append_immediate() code.
 * @param output Current output cursor with enough space for the operand.
 * @param token Nonempty operand token.
 * @param offset Signed displacement already read for MEM_IX or MEM_IY.
 * @param input Byte callback used for immediate operands.
 * @param ctx Context passed to input.
 * @return Cursor immediately after the operand.
 */
static NOINLINE char* append_operand(char* output, uint8_t token, int8_t offset,
                                     read_byte_t input, void* ctx)
{
    output = append_char(output, ' ');

    bool indexed = token == MEM_IX || token == MEM_IY;
    bool wrap_in_parens = indexed || (token >= BYTE && (token & 1));
    if (wrap_in_parens)
        output = append_char(output, '(');

    /* JR and DJNZ print the signed byte itself, so zero prints as "0".
     * Indexed memory always shows a sign, including "(ix+0)". */
    bool relative = token == REL;
    bool literal = token < FIRST_SPECIAL;
    if (relative) {
        offset = (int8_t)input(ctx);
    } else if (literal) {
        output = append_literal(output, token);
        if (!indexed)
            return output;
        if (offset >= 0)
            output = append_char(output, '+');
    }

    /* Only indexed memory gets past the early return for literals.
     * Share the decimal formatter with relative branches. */
    if (literal || relative)
        output = append_displacement(output, offset);
    else
        output = append_immediate(output, token, input, ctx);

    if (wrap_in_parens)
        output = append_char(output, ')');
    return output;
}

/* Single-instruction interface -------------------------------------------- */

uint8_t disasm_ctx(char* output, uint8_t (*input)(void*), void* ctx)
{
    const char* start = output;
    opcode_t op;
    /* For DD 36 80 FF, read_opcode() takes DD 36, apply_index_prefix()
     * reads the displacement 80h and append_operand() reads the immediate FFh.
     * This keeps immediate values out of instruction_t. */
    read_opcode(&op, input, ctx);
    instruction_t inst = decode_template(&op);

    /* REG8 already encodes a memory-only CB target as MEM_HL. */
    uint8_t copy_to = MEM_HL;
    if (op.memory != MEM_HL)
        copy_to = apply_index_prefix(&inst, &op, input, ctx);

    /* A leading LD shows the extra destination of one indexed CB
     * instruction, as in "ld h, res 7, (iy-128)". */
    if (copy_to != MEM_HL) {
        output = append_literal(output, LD);
        output = append_char(output, ' ');
        output = append_literal(output, copy_to);
        output = append_char(output, ',');
        output = append_char(output, ' ');
    }

    /* An instruction with one operand can use either slot. For example,
     * INC B uses the first and XOR B uses the second. */
    output = append_literal(output, inst.mnemonic);
    for (;;) {
        if (inst.first != _) {
            output = append_operand(output, inst.first, op.offset, input, ctx);
            if (inst.second != _)
                output = append_char(output, ',');
        }
        if (inst.second == _)
            break;
        /* Shift the remaining operand into the same formatting path. */
        inst.first = inst.second;
        inst.second = _;
    }
    *output = '\0';
    return output - start;
}

/** @brief Adapt a context-free byte source to disasm_ctx().
 * @param ctx Pointer to the original byte callback pointer.
 * @return Next byte from the original callback.
 */
static uint8_t disasm_plain_input(void* ctx)
{
    /* disasm() passes the address of its callback variable so the
     * function pointer itself never needs a cast to void*. */
    uint8_t (*const* fn)(void) = ctx;
    return (*fn)();
}

uint8_t disasm(char* output, uint8_t (*input)(void))
{
    return disasm_ctx(output, disasm_plain_input, &input);
}

/* Memory listing ---------------------------------------------------------- */

/** @brief Buffered byte source and ASCII column for the memory disassembler. */
typedef struct {
    uint8_t window_pos;     /**< Offset in the window, zero for a refill. */
    uint8_t instr_len;      /**< Count of instruction bytes recorded. */
    uint16_t addr;          /**< Bus address of the first instruction byte. */
    uint8_t window[4];      /**< Fixed 4-byte refill; covers 1-4 byte ops, refills for 5-7 byte prefixes. */
    char ascii[8];          /**< Up to seven printable characters and a NUL. */
} disasm_state_t;

/** @brief Fetch a byte, print its hex value and append its ASCII character.
 * @param ctx Pointer to the active disasm_state_t.
 * @return Next Z80 memory byte.
 */
static NOINLINE uint8_t disasm_next_byte(void* ctx)
{
    disasm_state_t* state = ctx;
    /* A refill can fall in the middle of an instruction. */
    if (state->window_pos == 0)
        mem_read16(state->addr + state->instr_len, state->window, sizeof state->window);

    uint8_t byte = state->window[state->window_pos];
    if (++state->window_pos == sizeof state->window)
        state->window_pos = 0;
    char hex[4];
    append_hex_byte(hex, byte, HEX_LOWER);
    hex[2] = ' ';
    hex[3] = '\0';
    fputs(hex, stdout);
    char* dest = &state->ascii[state->instr_len++];
    *dest++ = printable_char(byte, '.');
    *dest = '\0';
    return byte;
}

void disasm_mem(uint32_t start, uint32_t end)
{
    char text[DISASM_TEXT_SIZE];
    disasm_state_t state;
    state.window_pos = 0;

    /* The last instruction may extend past end. Check for 32-bit wrap
     * against the previous instruction, even when the listing starts at 0. */
    uint32_t previous = start;
    while (previous <= start && start <= end && !term_cancelled) {
        previous = start;
        state.addr = (uint16_t)start;
        state.instr_len = 0;
        char buf[16];
        char* p = buf + sizeof buf;
        *--p = '\0';
        *--p = ' ';
        uint32_t v = start;
        uint8_t digits = 0;
        do {
            uint8_t nib = (uint8_t)v & 0x0fu;
            *--p = nib < 10 ? (char)('0' + nib) : (char)('a' - 10 + nib);
            v >>= 4;
            digits++;
        } while (v != 0 || digits < 5);
        fputs(p, stdout);
        disasm_ctx(text, disasm_next_byte, &state);

        /* Each printed byte replaces three spaces in the four-byte
         * hex column. Longer instructions need no padding. */
        uint8_t length = state.instr_len;
        p = buf;
        for (uint8_t i = length; i < 4; i++) {
            *p++ = ' ';
            *p++ = ' ';
            *p++ = ' ';
        }
        for (uint8_t i = 0; i < length; i++)
            *p++ = state.ascii[i];
        for (uint8_t i = length; i < 4; i++)
            *p++ = ' ';
        *p++ = ' ';
        *p = '\0';
        fputs(buf, stdout);
        fputs(text, stdout);
        putchar('\n');
        start += length;
    }
}
