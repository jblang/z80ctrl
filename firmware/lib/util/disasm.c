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
 * This disassembler decodes Z80 instructions using techniques described
 * in http://www.z80.info/decoding.htm.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "memory.h"

#include "harvard.h"
#include "strutil.h"

#include "disasm.h"

/*
 Tokens for each assembly mnemonic and operand are defined as follows:

 - Tokens between 0 and 077 (octal) are one character literals
 - Tokens between 0100 and 0177 are two character literals
 - Tokens between 0200 and 0277 are three character literals
 - Tokens between 0300 and 0367 are four character literals
 - Tokens between 0370 and 0377 are special non-literal values

 Thus the top 2 bits encode the literal's length and the bottom 6 bits
 encode the index of the literal within its respective length class.

 Literals are grouped by length so that all literals of the same length can
 be packed into a single PROGMEM string and the position of a literal within
 the string can be calculated by multiplying the index times the length.

 If the literals weren't grouped by length, they would each have to be
 stored in a separate PROGMEM string, which is verbose and ugly, and wastes
 an extra byte per literal for the terminating null character.

 The `literal` function is provided to copy the literal string associated
 with the specified token into a buffer.
*/

// Starting values for each token class.
enum {
    LIT1 = 0, /**< First one-character literal token. */
    LIT2 = 0100, /**< First two-character literal token. */
    LIT3 = 0200, /**< First three-character literal token. */
    LIT4 = 0300, /**< First four-character literal token. */
    NONLIT = 0370 /**< First token that needs special decoding. */
};

// 1-character literals
enum {
    // numbers
    N0, /**< Numeric operand 0. */
    N1, /**< Numeric operand 1. */
    N2, /**< Numeric operand 2. */
    N3, /**< Numeric operand 3. */
    N4, /**< Numeric operand 4. */
    N5, /**< Numeric operand 5. */
    N6, /**< Numeric operand 6. */
    N7, /**< Numeric operand 7. */
    // registers
    B, /**< Register operand b. */
    C, /**< Register C operand, also used for the carry-set condition. */
    D, /**< Register operand d. */
    E, /**< Register operand e. */
    H, /**< Register operand h. */
    L, /**< Register operand l. */
    A, /**< Register operand a. */
    I, /**< Register operand i. */
    R, /**< Register operand r. */
    // condition codes
    Z, /**< Condition code for zero. */
    P, /**< Condition code for positive or zero. */
    M, /**< Condition code for negative. */
};

/** @brief Consecutive single-character literals indexed from LIT1. */
const char lit1[] PROGMEM = 
    "01234567"
    "bcdehlair"
    "zpm";

// 2-character literals
enum {
    // instructions
    CP = LIT2, /**< Mnemonic `cp`. */
    DI, /**< Mnemonic `di`. */
    EI, /**< Mnemonic `ei`. */
    EX, /**< Mnemonic `ex`. */
    IM, /**< Mnemonic `im`. */
    IN, /**< Mnemonic `in`. */
    JP, /**< Mnemonic `jp`. */
    JR, /**< Mnemonic `jr`. */
    LD, /**< Mnemonic `ld`. */
    OR, /**< Mnemonic `or`. */
    RL, /**< Mnemonic `rl`. */
    RR, /**< Mnemonic `rr`. */
    // registers
    BC, /**< Register operand bc. */
    DE, /**< Register operand de. */
    HL, /**< Register operand hl. */
    NSHL, /**< HL register operand that is immune to IX/IY substitution. */
    SP_, /**< Stack pointer operand (sp). */
    AF, /**< Primary accumulator and flags register pair. */
    IX, /**< Register operand ix. */
    IY, /**< Register operand iy. */
    IXI, /**< Indirect IX operand with displacement. */
    IYI, /**< Indirect IY operand with displacement. */
    // condition codes
    NZ, /**< Condition code for nonzero. */
    NC, /**< Condition code for carry clear. */
    PO, /**< Condition code for parity odd. */
    PE /**< Condition code for parity even. */
};

/** @brief Consecutive two-character literals indexed from LIT2. */
const char lit2[] PROGMEM = 
    "cp" "di" "ei" "ex" "im" "in" "jp" "jr" "ld" "or" "rl" "rr"
    "bc" "de" "hl" "hl" "sp" "af" "ix" "iy" "ix" "iy"
    "nz" "nc" "po" "pe";

// 3-character literals
enum {
    // instructions
    ADC_ = LIT3, /**< Mnemonic `adc`. */
    ADD, /**< Mnemonic `add`. */
    AND, /**< Mnemonic `and`. */
    BIT, /**< Mnemonic `bit`. */
    CCF, /**< Mnemonic `ccf`. */
    CPD, /**< Mnemonic `cpd`. */
    CPI, /**< Mnemonic `cpi`. */
    CPL, /**< Mnemonic `cpl`. */
    DAA, /**< Mnemonic `daa`. */
    DEC, /**< Mnemonic `dec`. */
    EXX, /**< Mnemonic `exx`. */
    INC, /**< Mnemonic `inc`. */
    IND, /**< Mnemonic `ind`. */
    INI, /**< Mnemonic `ini`. */
    LDD, /**< Mnemonic `ldd`. */
    LDI, /**< Mnemonic `ldi`. */
    NEG, /**< Mnemonic `neg`. */
    NOP, /**< Mnemonic `nop`. */
    OUT, /**< Mnemonic `out`. */
    POP, /**< Mnemonic `pop`. */
    RES, /**< Mnemonic `res`. */
    RET, /**< Mnemonic `ret`. */
    RLA, /**< Mnemonic `rla`. */
    RLC, /**< Mnemonic `rlc`. */
    RLD, /**< Mnemonic `rld`. */
    RRA, /**< Mnemonic `rra`. */
    RRC, /**< Mnemonic `rrc`. */
    RRD, /**< Mnemonic `rrd`. */
    RST, /**< Mnemonic `rst`. */
    SBC, /**< Mnemonic `sbc`. */
    SCF, /**< Mnemonic `scf`. */
    SET, /**< Mnemonic `set`. */
    SLA, /**< Mnemonic `sla`. */
    SRA, /**< Mnemonic `sra`. */
    SRL, /**< Mnemonic `srl`. */
    SLL, /**< Mnemonic `sll`. */
    SUB, /**< Mnemonic `sub`. */
    XOR, /**< Mnemonic `xor`. */
    // registers
    IXH, /**< Register operand ixh. */
    IXL, /**< Register operand ixl. */
    IYH, /**< Register operand iyh. */
    IYL, /**< Register operand iyl. */
    AFP, /**< Alternate accumulator and flags pair (af'). */
    CI, /**< Indirect I/O port operand (c). */
    // reset addresses
    H00, /**< Restart vector 00h. */
    H08, /**< Restart vector 08h. */
    H10, /**< Restart vector 10h. */
    H18, /**< Restart vector 18h. */
    H20, /**< Restart vector 20h. */
    H28, /**< Restart vector 28h. */
    H30, /**< Restart vector 30h. */
    H38 /**< Restart vector 38h. */
};

/** @brief Consecutive three-character literals indexed from LIT3. */
const char lit3[] PROGMEM = 
    "adc" "add" "and" "bit" "ccf" "cpd" "cpi" "cpl"
    "daa" "dec" "exx" "inc" "ind" "ini" "ldd" "ldi"
    "neg" "nop" "out" "pop" "res" "ret" "rla" "rlc"
    "rld" "rra" "rrc" "rrd" "rst" "sbc" "scf" "set"
    "sla" "sra" "srl" "sll" "sub" "xor"
    "ixh" "ixl" "iyh" "iyl" "af'" "(c)"
    "00h" "08h" "10h" "18h" "20h" "28h" "30h" "38h";

// 4-character literals
enum {
    // instructions
    CALL = LIT4, /**< Mnemonic `call`. */
    CPDR, /**< Mnemonic `cpdr`. */
    CPIR, /**< Mnemonic `cpir`. */
    DJNZ, /**< Mnemonic `djnz`. */
    HALT_, /**< Mnemonic `halt`. */
    INDR, /**< Mnemonic `indr`. */
    INIR, /**< Mnemonic `inir`. */
    LDDR, /**< Mnemonic `lddr`. */
    LDIR, /**< Mnemonic `ldir`. */
    OTDR, /**< Mnemonic `otdr`. */
    OTIR, /**< Mnemonic `otir`. */
    OUTD, /**< Mnemonic `outd`. */
    OUTI, /**< Mnemonic `outi`. */
    PUSH, /**< Mnemonic `push`. */
    RETI, /**< Mnemonic `reti`. */
    RETN, /**< Mnemonic `retn`. */
    RLCA, /**< Mnemonic `rlca`. */
    RRCA, /**< Mnemonic `rrca`. */
    NOP8, /**< Undefined ED-prefixed instruction rendered as an eight-cycle NOP. */
    // registers
    BCI, /**< Indirect register operand (bc). */
    DEI, /**< Indirect register operand (de). */
    HLI, /**< Indirect register operand (hl). */
    JPIX, /**< Jump through IX without a displacement. */
    JPIY, /**< Jump through IY without a displacement. */
    SPI /**< Indirect register operand (sp). */
};

/** @brief Consecutive four-character literals indexed from LIT4. */
const char lit4[] PROGMEM = 
    "call" "cpdr" "cpir" "djnz" "halt" "indr" "inir" "lddr" "ldir"
    "otdr" "otir" "outd" "outi" "push" "reti" "retn" "rlca" "rrca" "nop8"
    "(bc)" "(de)" "(hl)" "(ix)" "(iy)" "(sp)";

// nonliteral tokens
enum {
    _ = NONLIT, /**< Absent operand or no mnemonic. */
    REL, /**< Signed relative displacement byte, printed in decimal. */
    BYTE, /**< Eight-bit immediate, printed in hexadecimal. */
    BYTEI, /**< Eight-bit immediate in parentheses. */
    WORD, /**< Little-endian 16-bit immediate, printed in hexadecimal. */
    WORDI /**< Little-endian 16-bit immediate in parentheses. */
};

/*
 Lookup table for registers and opcodes.  Instructions that are highly 
 regular such as `aluop reg` and `ld reg, reg` are handled specially
 to reduce the size of the lookup tables.  Some columns in the lookup
 table are regular and could be encoded more compactly if special cased
 but doing so would add more bytes of code than it would save in the
 lookup tables.
*/

// Misc ops from 0x00 to 0x3F
/** @brief Mnemonic and two operands for each base opcode 00h through 3Fh. */
const uint8_t x0ops[] PROGMEM = {
    NOP, _, _,          LD, BC, WORD,       LD, BCI, A,         INC, BC, _,         INC, B, _,          DEC, B, _,          LD, B, BYTE,        RLCA, _, _,
    EX, AF, AFP,        ADD, HL, BC,        LD, A, BCI,         DEC, BC, _,         INC, C, _,          DEC, C, _,          LD, C, BYTE,        RRCA, _, _,
    DJNZ, REL, _,       LD, DE, WORD,       LD, DEI, A,         INC, DE, _,         INC, D, _,          DEC, D, _,          LD, D, BYTE,        RLA, _, _,
    JR, REL, _,         ADD, HL, DE,        LD, A, DEI,         DEC, DE, _,         INC, E, _,          DEC, E, _,          LD, E, BYTE,        RRA, _, _,
    JR, NZ, REL,        LD, HL, WORD,       LD, WORDI, HL,      INC, HL, _,         INC, H, _,          DEC, H, _,          LD, H, BYTE,        DAA, _, _,
    JR, Z, REL,         ADD, HL, HL,        LD, HL, WORDI,      DEC, HL, _,         INC, L, _,          DEC, L, _,          LD, L, BYTE,        CPL, _, _,
    JR, NC, REL,        LD, SP_, WORD,      LD, WORDI, A,       INC, SP_, _,        INC, HLI, _,        DEC, HLI, _,        LD, HLI, BYTE,      SCF, _, _,
    JR, C, REL,         ADD, HL, SP_,       LD, A, WORDI,       DEC, SP_, _,        INC, A, _,          DEC, A, _,          LD, A, BYTE,        CCF, _, _

};

// Misc ops from 0xC0 to 0xFF
/** @brief Mnemonic and two operands for each base opcode C0h through FFh. Prefix entries are decoded separately. */
const uint8_t x3ops[] PROGMEM = {
    RET, NZ, _,         POP, BC, _,         JP, NZ, WORD,       JP, WORD, _,        CALL, NZ, WORD,     PUSH, BC, _,        ADD, A, BYTE,       RST, H00, _,
    RET, Z, _,          RET, _, _,          JP, Z, WORD,        _, _, _,            CALL, Z, WORD,      CALL, WORD, _,      ADC_, A, BYTE,      RST, H08, _,
    RET, NC, _,         POP, DE, _,         JP, NC, WORD,       OUT, BYTEI, A,      CALL, NC, WORD,     PUSH, DE, _,        SUB, BYTE, _,       RST, H10, _,
    RET, C, _,          EXX, _, _,          JP, C, WORD,        IN, A, BYTEI,       CALL, C, WORD,      _, _, _,            SBC, A, BYTE,       RST, H18, _,
    RET, PO, _,         POP, HL, _,         JP, PO, WORD,       EX, SPI, HL,        CALL, PO, WORD,     PUSH, HL, _,        AND, BYTE, _,       RST, H20, _,
    RET, PE, _,         JP, HLI, _,         JP, PE, WORD,       EX, DE, NSHL,       CALL, PE, WORD,     _, _, _,            XOR, BYTE, _,       RST, H28, _,
    RET, P, _,          POP, AF, _,         JP, P, WORD,        DI, _, _,           CALL, P, WORD,      PUSH, AF, _,        OR, BYTE, _,        RST, H30, _,
    RET, M, _,          LD, SP_, HL,        JP, M, WORD,        EI, _, _,           CALL, M, WORD,      _, _, _,            CP, BYTE, _,        RST, H38, _
};

// Misc ED-prefixed ops from 0x40 to 0x7F
/** @brief Mnemonic and two operands for each ED-prefixed opcode 40h through 7Fh. */
const uint8_t edx1ops[] PROGMEM = {
    IN, B, CI,          OUT, CI, B,         SBC, HL, BC,        LD, WORDI, BC,      NEG, _, _,          RETN, _, _,         IM, N0, _,         LD, I, A, 
    IN, C, CI,          OUT, CI, C,         ADC_, HL, BC,       LD, BC, WORDI,      NEG, _, _,          RETI, _, _,         IM, N0, _,         LD, R, A,
    IN, D, CI,          OUT, CI, D,         SBC, HL, DE,        LD, WORDI, DE,      NEG, _, _,          RETN, _, _,         IM, N1, _,         LD, A, I, 
    IN, E, CI,          OUT, CI, E,         ADC_, HL, DE,       LD, DE, WORDI,      NEG, _, _,          RETN, _, _,         IM, N2, _,         LD, A, R, 
    IN, H, CI,          OUT, CI, H,         SBC, HL, HL,        LD, WORDI, HL,      NEG, _, _,          RETN, _, _,         IM, N0, _,         RRD, _, _, 
    IN, L, CI,          OUT, CI, L,         ADC_, HL, HL,       LD, HL, WORDI,      NEG, _, _,          RETN, _, _,         IM, N0, _,         RLD, _, _,
    IN, _, CI,          OUT, CI, N0,        SBC, HL, SP_,       LD, WORDI, SP_,     NEG, _, _,          RETN, _, _,         IM, N1, _,         NOP8, _, _,
    IN, A, CI,          OUT, CI, A,         ADC_, HL, SP_,      LD, SP_, WORDI,     NEG, _, _,          RETN, _, _,         IM, N2, _,         NOP8, _, _
};

// Registers
/** @brief Register tokens ordered by the three-bit register field. */
const uint8_t reg[] PROGMEM = {B, C, D, E, H, L, HLI, A};

// ALU operations
/** @brief ALU mnemonic tokens ordered by the three-bit ALU field. */
const uint8_t aluops[] PROGMEM = {ADD, ADC_, SUB, SBC, AND, XOR, OR, CP};

// Extended rotation operations
/** @brief CB rotate and shift mnemonics ordered by the y field. */
const uint8_t rotops[] PROGMEM = {RLC, RRC, RL, RR, SLA, SRA, SLL, SRL};

// Bit operations
/** @brief CB bit-test, reset, and set mnemonics ordered by the x field. */
const uint8_t bitops[] PROGMEM = {_, BIT, RES, SET};

// Block operations
/** @brief ED block-operation mnemonics grouped by increment/decrement and repeat. */
const uint8_t blockops[] PROGMEM = {
    LDI, CPI, INI, OUTI, 
    LDD, CPD, IND, OUTD, 
    LDIR, CPIR, INIR, OTIR, 
    LDDR, CPDR, INDR, OTDR, 
};

/** @brief Copy the characters associated with an assigned literal token.
 * @param token Literal token code or special token at or above NONLIT.
 * @param output Writable buffer with at least four bytes. Characters are written without a
 * terminator.
 * @return Number of characters copied, or zero for a special token.
 */
uint8_t literal(uint8_t token, char* output)
{
    if (token >= NONLIT)
        return 0;
    /* Four program-memory literal tables, ordered by literal length. */
    static const char* const literals[] PROGMEM = { lit1, lit2, lit3, lit4 };
    /* Token length class from the upper two bits. */
    uint8_t group = token >> 6;
    /* Number of characters in this literal. */
    uint8_t len = group + 1;
    /* Address of the first character of the selected literal. */
    const char* input = (const char*)pgm_read_ptr(&literals[group]) + (token & 077) * len;
    /* Characters remaining to copy. */
    uint8_t i = len;
    while (i--)
        *output++ = pgm_read_byte(input++);
    return len;
}

/** @brief Append an operand and consume immediate bytes when needed.
 * @param op Operand token.
 * @param offset Signed displacement for IXI and IYI. Other operands ignore it.
 * @param input Byte callback used for immediate operands.
 * @param ctx Context passed to input.
 * @param output Current output cursor with enough space for the operand.
 * @return Length appended, excluding any temporary NUL.
 */
static uint8_t operand(uint8_t op, int8_t offset, uint8_t (*input)(void*), void* ctx, char* output)
{
    /* Initial cursor before advancing through the formatted result. */
    char* start = output;

    // Return if no operand
    if (op == _)
        return 0;

    // Skip space
    *output++ = ' ';

    /* Whether to wrap the formatted operand in parentheses. */
    uint8_t paren = (op == WORDI || op == BYTEI || op == IXI || op == IYI);
    if (paren)
        *output++ = '(';

    if (op == BYTE || op == BYTEI) {
        // Retrieve and output immediate operand if specified
        /* One-byte immediate operand. */
        uint8_t imm = input(ctx);
        if (imm >= 0xa0)
            *output++ = '0';
        output += sprintf_P(output, PSTR("%02xh"), imm);
    } else if (op == WORD || op == WORDI) {
        /* Two-byte little-endian immediate operand. */
        uint16_t imm = input(ctx);
        imm |= (uint16_t)input(ctx) << 8;
        if (imm >= 0xa000)
            *output++ = '0';
        output += sprintf_P(output, PSTR("%04xh"), imm);
    } else if (op == REL) {
        // Output relative jump in signed decimal
        /* Signed relative displacement byte. */
        int8_t imm = input(ctx);
        output += sprintf_P(output, PSTR("%d"), imm);
    } else if (op == IXI || op == IYI) {
        // Indirect IX or IY with offset
        output += literal(op, output);
        if (offset >= 0)
            *output++ = '+';
        output += sprintf_P(output, PSTR("%d"), offset);
    } else {
        // Literal
        output += literal(op, output);
    }

    // Closing parentheses
    if (paren)
        *output++ = ')';

    // Return length
    return output - start;
}

// Substitute IX or IY for HL as appropriate
/** @brief Apply the current IX or IY prefix to a substitutable HL-family operand.
 * @param r Register or other operand token.
 * @param submode HL, IX, or IY token selected by prefixes.
 * @return Operand token after substitution.
 */
static uint8_t regsub(uint8_t r, uint8_t submode)
{
    if (submode != IX && submode != IY)
        return r;
    /* Whether the selected index register is IY. */
    bool iy = submode == IY;
    switch (r) {
    case HL:
        return iy ? IY : IX;
    case HLI:
        return iy ? IYI : IXI;
    case H:
        return iy ? IYH : IXH;
    case L:
        return iy ? IYL : IXL;
    default:
        return r;
    }
}

/** @brief Read a token from a program-memory table.
 * @param table Token table in program memory.
 * @param index Valid zero-based token index.
 */
#define LOOKUP(table, index) pgm_read_byte(&table[index])

/** @brief Read one mnemonic and two operand tokens from program memory.
 * @param table Opcode triples in program memory.
 * @param index Byte offset of the first token.
 * @param instr Destination for the mnemonic token.
 * @param op1 Destination for the first operand token.
 * @param op2 Destination for the second operand token.
 */
static void decode_triple(const uint8_t* table, uint8_t index, uint8_t* instr, uint8_t* op1, uint8_t* op2)
{
    *instr = LOOKUP(table, index);
    *op1 = LOOKUP(table, index + 1);
    *op2 = LOOKUP(table, index + 2);
}

// Disassemble an instruction
uint8_t disasm_ctx(uint8_t (*input)(void*), void* ctx, char* output)
{
    /* Initial cursor used to calculate the final instruction length. */
    const char* start = output;
    // Consume up to 4 0xDD/0xFD prefix bytes and set IX/IY substitution
    // mode according to the last byte encountered.
    /* Current opcode byte after consuming relevant prefixes. */
    uint8_t opcode = 0;
    /* Register family selected for HL-family substitutions. */
    uint8_t submode = HL;
    /* Number of opcode fetches attempted while scanning DD/FD prefixes. */
    for (uint8_t n = 0; n < 4; n++) {
        opcode = input(ctx);
        if (opcode == 0xDD)
            submode = IX;
        else if (opcode == 0xFD)
            submode = IY;
        else
            break;
    }
    if (opcode == 0xDD || opcode == 0xFD) {
        output += literal(NOP, output);
        *output = '\0';
        return output - start;
    }

    // Handle 0xED/0xCB prefix
    /* ED or CB opcode map, or zero for the base map. */
    uint8_t prefix = 0;
    /* Only displaced operands use this byte. */
    int8_t offset = 0;
    if (opcode == 0xED) {
        prefix = 0xED;
        submode = HL; // Address register for 0xED prefix is always HL
        opcode = input(ctx);
    } else if (opcode == 0xCB) {
        prefix = 0xCB;
        // 0xDDCB and 0xFDCB instructions have a displacement byte before the opcode
        if (submode != HL)
            offset = input(ctx);
        opcode = input(ctx);
    }

    // Slice the opcode into xxyyyzzz (see http://www.z80.info/decoding.htm)
    uint8_t x = opcode >> 6; // x = opcode[7:6]
    uint8_t y = (opcode >> 3) & 7; // y = opcode[5:3]
    uint8_t z = opcode & 7; // z = opcode[2:0]
    /* Register token selected by the low opcode bits. */
    uint8_t rz = LOOKUP(reg, z);

    // Initialize instruction and operands to blank
    /* Mnemonic token. */
    uint8_t instr = _;
    /* First operand token, initially absent. */
    uint8_t op1 = _;
    /* Second operand token, initially absent. */
    uint8_t op2 = _;

    // Decode opcode into instruction and operand tokens
    if (prefix == 0xCB) {
        /* Indexed CB always targets memory. The register field can also
         * select a copy destination, but BIT never writes a result. */
        uint8_t target = submode == HL ? rz : HLI;
        if (x == 0) {
            // Rotate/shift ops
            instr = LOOKUP(rotops, y);
            op1 = target;
        } else {
            // Bit ops
            instr = LOOKUP(bitops, x);
            op1 = y;
            op2 = target;
        }
    } else if (prefix == 0xED) {
        // ED-prefixed opcodes
        if (x == 1) {
            // misc instructions
            decode_triple(edx1ops, (opcode - 0x40) * 3, &instr, &op1, &op2);
        } else if (x == 2 && z <= 3 && y >= 4) {
            // block operations
            instr = LOOKUP(blockops, z + (y - 4) * 4);
        } else {
            // Undocumented 8 T-state nop
            instr = NOP8;
        }
    } else {
        // un-prefixed opcodes
        if (x == 0) {
            // misc instructions
            decode_triple(x0ops, opcode * 3, &instr, &op1, &op2);
        } else if (x == 1) {
            // ld reg, reg instructions
            if (opcode == 0x76) {
                instr = HALT_;
            } else {
                instr = LD;
                op1 = LOOKUP(reg, y);
                op2 = rz;
            }
        } else if (x == 2) {
            // alu reg instructions
            instr = LOOKUP(aluops, y);
            if (y <= 3 && y != 2)
                op1 = A;
            op2 = rz;
        } else if (x == 3) {
            // misc instructions
            decode_triple(x3ops, (opcode - 0xC0) * 3, &instr, &op1, &op2);
        }
    }

    // Handle IX/IY register substitution
    if (submode != HL && instr == JP && op1 == HLI)
        op1 = submode == IX ? JPIX : JPIY;
    else if (prefix == 0 && submode != HL && (op1 == HLI || op2 == HLI))
        offset = input(ctx);
    if (op2 != HLI)
        op1 = regsub(op1, submode);
    if (op1 != IXI && op1 != IYI)
        op2 = regsub(op2, submode);

    // Handle undocumented load + bit/rotate instructions
    if (prefix == 0xCB && submode != HL && x != 1 && z != 6) {
        output += literal(LD, output);
        *output++ = ' ';
        output += literal(rz, output);
        *output++ = ',';
        *output++ = ' ';
    }

    // Output instruction mnemonic
    output += literal(instr, output);
    output += operand(op1, offset, input, ctx, output);
    if (op1 != _ && op2 != _)
        *output++ = ',';
    output += operand(op2, offset, input, ctx, output);
    *output = '\0';
    return output - start;
}

/** @brief Adapt a context-free byte source to disasm_ctx().
 * @param ctx Pointer to the original byte callback pointer.
 * @return Next byte from the original callback.
 */
static uint8_t disasm_plain_input(void* ctx)
{
    /* Context-free byte callback stored in the caller's context. */
    uint8_t (*const* fn)(void) = ctx;
    return (*fn)();
}

uint8_t disasm(uint8_t (*input)(void), char* output)
{
    return disasm_ctx(disasm_plain_input, &input, output);
}

/** @brief Buffered byte source and trace for the memory disassembler. */
typedef struct {
    uint8_t buf[256];       /**< Memory window refilled when the index wraps. */
    /* Mnemonic token. */
    uint8_t instr_bytes[8]; /**< Bytes consumed for the current instruction. */
    uint32_t addr;          /**< Address of the next byte to consume. */
    uint8_t index;          /**< Offset in the window, wrapping at 256. */
    /* Mnemonic token. */
    uint8_t instr_len;      /**< Count of instruction bytes recorded. */
} disasm_state_t;

/** @brief Fetch and record the next byte from the debugger's memory window.
 * @param ctx Pointer to the active disasm_state_t.
 * @return Next Z80 memory byte.
 */
static uint8_t disasm_next_byte(void* ctx)
{
    /* State for the memory window and instruction trace. */
    disasm_state_t* s = ctx;
    if (s->index == 0)
        mem_read(s->addr, s->buf, sizeof s->buf);
    s->addr++;
    /* Byte from the current window position. */
    uint8_t b = s->buf[s->index++];
    if (s->instr_len < sizeof s->instr_bytes)
        s->instr_bytes[s->instr_len++] = b;
    return b;
}

void disasm_mem(uint32_t start, uint32_t end)
{
    /* Formatted instruction buffer including terminator. */
    char mnemonic[64];
    /* Memory read cursor and byte trace for this disassembly range. */
    disasm_state_t state = { .addr = start };

    /* The last instruction may extend past end. Check for 32-bit wrap
     * against the previous instruction, even when the listing starts at 0. */
    uint32_t previous = start;
    while (previous <= state.addr && state.addr <= end) {
        previous = state.addr;
        state.instr_len = 0;
        printf_P(PSTR("%05lx "), (unsigned long)state.addr);
        disasm_ctx(disasm_next_byte, &state, mnemonic);
        /* Column index within the instruction trace or its padding. */
        for (uint8_t i = 0; i < state.instr_len; i++)
            printf_P(PSTR("%02x "), state.instr_bytes[i]);
        /* Column index within the instruction trace or its padding. */
        for (uint8_t i = state.instr_len; i < 4; i++)
            printf_P(PSTR("   "));
        /* Column index within the instruction trace or its padding. */
        for (uint8_t i = 0; i < state.instr_len; i++)
            printf_P(PSTR("%c"), printable_char(state.instr_bytes[i], '.'));
        /* Column index within the instruction trace or its padding. */
        for (uint8_t i = state.instr_len; i < 4; i++)
            printf_P(PSTR(" "));
        printf_P(PSTR(" %s\n"), mnemonic);
    }
}
