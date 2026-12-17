#if !defined(DISASM_LITERALS) && !defined(DISASM_OPCODE_MAP)

/**
 * @file
 * @ingroup utilities
 * @brief Z80 spellings, special tokens, opcode groups and instruction tables.
 *
 * BASE is the default opcode map. CB and ED select alternate maps.
 * DD and FD select IX or IY for operand substitution in the BASE and
 * CB maps. ED ignores them.
 *
 * For example, `2A 34 12` and `DD 2A 34 12` share the same
 * BASE template. The first prints as `ld hl, (1234h)` and the second
 * as `ld ix, (1234h)`.
 *
 * BASE_OP, CB_OP and ED_OP take a group, a mnemonic and two operands.
 * Each GROUP_ constant gives the group's first opcode in octal.
 * Read the three octal digits of the final opcode byte as x, y and z.
 *
 * Map and range | Select the group by | Use the other bits for
 * ------------- | ---------------------- | ----------------------
 * Base 00h–3Fh  | z | y selects the operation or operands
 * Base 40h–7Fh  | GROUP_LD_REG except HALT at 76h | y selects the destination and z the source
 * Base 80h–BFh  | GROUP_ALU_REG | y selects the operation and z the source
 * Base C0h–FFh  | z | y selects the operation or operands
 * CB 00h–FFh    | x | y selects the operation or bit number and z the target
 * ED 40h–7Fh    | z | y selects the operation or operands
 * ED block      | z (0–3) | y (4–7) selects direction and repetition
 * Remaining ED  | ED_DEFAULT_OP(NOP8) | None
 *
 * For example, CAh is 312 in octal. Conditional jumps differ only in y.
 * Set the middle digit to zero to find GROUP_JP_CONDITIONAL (C2h).
 * @code
 * BASE_OP(GROUP_JP_CONDITIONAL, JP, Y_LOOKUP(CONDITION), WORD)
 * @endcode
 * JP and WORD are fixed tokens. The lookup selects Z at y = 1,
 * so CA 34 12 prints as `jp z, 1234h`.
 *
 * Groups can appear in any order. The opcode determines the template's
 * position in flash. Put each lookup table (LUT) just before its first
 * use. Moving a table updates its offset automatically. The order of
 * entries within a table matters.
 *
 * Y_LOOKUP(name) selects entry y in a LUT8 or y & 3 in a LUT4.
 * LUT2 repeats a pair to fill a LUT4. REG_Z selects REG8 by z.
 * Use REG_Z only as a direct second operand, as in GROUP_LD_REG.
 * LUTs and OP_LIST tuples hold resolved tokens, so a lookup inside
 * either would never run.
 *
 * Use `_` for an absent operand. Every reachable mnemonic must be a
 * literal. Only prefix placeholders can have `_` in the mnemonic slot.
 * Trailing underscores in SP_, ADC_ and HALT_ avoid AVR and bus macros.
 *
 * Use OP_LIST when the instructions in a group have little in common.
 * Write one (mnemonic, operand1, operand2) tuple for each y from 0 to 7.
 * OP_LIST_1ARG saves eight bytes by omitting the second operand table
 * when every instruction takes at most one operand.
 *
 * Use LD_SYMMETRIC when two LD instructions differ only in the order
 * of their operands. List the memory operand first and the register
 * second. For example, `MEM_WORD, HL` defines both `ld (nn), hl` (22h)
 * and `ld hl, (nn)` (2Ah).
 *
 * MEM_HL and MEM_WORD mean (HL) and (nn). PORT_C and PORT_BYTE mean (C)
 * and (n). FIXED_HL is the HL in EX DE,HL that ignores index prefixes.
 *
 * disasm.c first includes this file for the special tokens and group
 * constants. DISASM_LITERALS selects the spellings for six passes.
 * DISASM_OPCODE_MAP selects the instruction tables for four passes.
 *
 * @section disasm_spellings Literal spellings
 * L1 through L4 give the number of characters to print. Keep the
 * register groups in the order checked by the assertions in disasm.c.
 * Reserve the lowest slots for LUT-only spellings so fixed tokens
 * stay at or above LUT_LIMIT. Opcode map pass 3 checks this boundary.
 * @snippet disasm_opcodes.h literal-lists
 *
 * @section disasm_rows Instruction tables
 * @snippet disasm_opcodes.h opcode-table
 */

/** @brief Tokens that require special handling in the decoder or formatter. */
enum {
    FIRST_SPECIAL = 0xf8, /**< Reserve the last eight tokens for special handling. */
    _ = FIRST_SPECIAL, /**< Absent operand or unreachable prefix placeholder. */
    REL, /**< Signed relative displacement byte, printed in decimal. */
    BYTE, /**< Eight-bit immediate, printed in hexadecimal. */
    PORT_BYTE, /**< Immediate port number in parentheses. */
    WORD, /**< Little-endian 16-bit immediate, printed in hexadecimal. */
    MEM_WORD, /**< Absolute memory address in parentheses. */
    REG_Z /**< Direct template field for operand 2. Selects REG8 by z. */
};

/* Each constant names the first opcode of a group in the map below.
 * The leading zero denotes octal. Read the next three digits as x, y, z.
 * The same byte can start different groups in different maps. */
/** @brief Base opcode groups. */
enum {
    GROUP_BRANCH_MISC      = 0000, /**< 00h. */
    GROUP_LD_ADD_16        = 0001, /**< 01h. */
    GROUP_LD_INDIRECT      = 0002, /**< 02h. */
    GROUP_INC_DEC_16       = 0003, /**< 03h. */
    GROUP_INC_8            = 0004, /**< 04h. */
    GROUP_DEC_8            = 0005, /**< 05h. */
    GROUP_LD_IMMEDIATE_8   = 0006, /**< 06h. */
    GROUP_ACCUMULATOR_MISC = 0007, /**< 07h. */
    GROUP_LD_REG           = 0100, /**< 40h. */
    GROUP_HALT             = 0166, /**< 76h. */
    GROUP_ALU_REG          = 0200, /**< 80h. */
    GROUP_RET_CONDITIONAL  = 0300, /**< C0h. */
    GROUP_POP_MISC         = 0301, /**< C1h. */
    GROUP_JP_CONDITIONAL   = 0302, /**< C2h. */
    GROUP_CONTROL_MISC     = 0303, /**< C3h. */
    GROUP_CALL_CONDITIONAL = 0304, /**< C4h. */
    GROUP_PUSH_CALL        = 0305, /**< C5h. */
    GROUP_ALU_IMMEDIATE    = 0306, /**< C6h. */
    GROUP_RESTART          = 0307, /**< C7h. */
};

/** @brief CB opcode groups. */
enum {
    GROUP_ROTATE_SHIFT     = 0000, /**< CB 00h. */
    GROUP_BIT_TEST         = 0100, /**< CB 40h. */
    GROUP_BIT_RESET        = 0200, /**< CB 80h. */
    GROUP_BIT_SET          = 0300, /**< CB C0h. */
};

/** @brief ED opcode groups. */
enum {
    GROUP_IN_PORT_C        = 0100, /**< ED 40h. */
    GROUP_OUT_PORT_C       = 0101, /**< ED 41h. */
    GROUP_SBC_ADC_16       = 0102, /**< ED 42h. */
    GROUP_LD_PAIR_INDIRECT = 0103, /**< ED 43h. */
    GROUP_NEGATE           = 0104, /**< ED 44h. */
    GROUP_INTERRUPT_RETURN = 0105, /**< ED 45h. */
    GROUP_INTERRUPT_MODE   = 0106, /**< ED 46h. */
    GROUP_ED_MISC          = 0107, /**< ED 47h. */
    GROUP_BLOCK_TRANSFER   = 0240, /**< ED A0h. */
    GROUP_BLOCK_COMPARE    = 0241, /**< ED A1h. */
    GROUP_BLOCK_INPUT      = 0242, /**< ED A2h. */
    GROUP_BLOCK_OUTPUT     = 0243, /**< ED A3h. */
};

#elif defined(DISASM_LITERALS)

// [literal-lists]
/* Bit numbers and interrupt modes */
L1(N0, "0")
L1(N1, "1")
L1(N2, "2")
L1(N3, "3")
L1(N4, "4")
L1(N5, "5")
L1(N6, "6")
L1(N7, "7")

/* Single-letter registers */
L1(B, "b")
L1(C, "c")
L1(D, "d")
L1(E, "e")
L1(H, "h")
L1(L, "l")
L1(A, "a")
L1(I, "i")
L1(R, "r")

/* Arithmetic and comparison */
L3(ADD, "add")
L3(ADC_, "adc")
L3(SUB, "sub")
L3(SBC, "sbc")
L2(CP, "cp")
L3(INC, "inc")
L3(DEC, "dec")
L3(NEG, "neg")

/* Interrupt enable and disable */
L2(DI, "di")
L2(EI, "ei")

/* Register exchange */
L2(EX, "ex")
L3(EXX, "exx")

/* Conditions (C also names a register) */
L2(NZ, "nz")
L1(Z, "z")
L2(NC, "nc")
L2(PO, "po")
L2(PE, "pe")
L1(P, "p")
L1(M, "m")

/* Load and stack operations
 * CP, DI, EI, EX and the four two-letter conditions occur only in LUTs.
 * They fill the first eight L2 slots so LD starts at LUT_LIMIT (72). */
L2(LD, "ld")
L4(PUSH, "push")
L3(POP, "pop")

/* Block transfers and searches */
L3(LDI, "ldi")
L3(LDD, "ldd")
L4(LDIR, "ldir")
L4(LDDR, "lddr")
L3(CPI, "cpi")
L3(CPD, "cpd")
L4(CPIR, "cpir")
L4(CPDR, "cpdr")

/* Logical operations */
L3(AND, "and")
L3(XOR, "xor")
L2(OR, "or")
L3(CPL, "cpl")

/* Decimal adjust and carry flag */
L3(DAA, "daa")
L3(SCF, "scf")
L3(CCF, "ccf")

/* Accumulator rotates */
L4(RLCA, "rlca")
L4(RRCA, "rrca")
L3(RLA, "rla")
L3(RRA, "rra")

/* Rotates and shifts */
L3(RLC, "rlc")
L3(RRC, "rrc")
L2(RL, "rl")
L2(RR, "rr")
L3(SLA, "sla")
L3(SRA, "sra")
L3(SLL, "sll")
L3(SRL, "srl")

/* Digit rotates */
L3(RLD, "rld")
L3(RRD, "rrd")

/* Bit operations */
L3(BIT, "bit")
L3(RES, "res")
L3(SET, "set")

/* Jumps, calls and returns */
L2(JP, "jp")
L2(JR, "jr")
L4(DJNZ, "djnz")
L4(CALL, "call")
L3(RET, "ret")
L3(RST, "rst")

/* Interrupt mode and returns */
L2(IM, "im")
L4(RETI, "reti")
L4(RETN, "retn")

/* CPU control */
L4(HALT_, "halt")
L3(NOP, "nop")
L4(NOP8, "nop8")

/* Port input and output */
L2(IN, "in")
L3(OUT, "out")

/* Block input and output */
L3(INI, "ini")
L3(IND, "ind")
L4(INIR, "inir")
L4(INDR, "indr")
L4(OUTI, "outi")
L4(OUTD, "outd")
L4(OTIR, "otir")
L4(OTDR, "otdr")

/* Register pairs and stack pointer */
L2(BC, "bc")
L2(DE, "de")
L2(HL, "hl")
L2(FIXED_HL, "hl")
L2(SP_, "sp")
L2(AF, "af")
L3(AF_ALT, "af'")

/* Index registers and their halves */
L2(IX, "ix")
L2(IY, "iy")
L3(IXH, "ixh")
L3(IXL, "ixl")
L3(IYH, "iyh")
L3(IYL, "iyl")

/* Indexed memory and indirect jumps */
L2(MEM_IX, "ix")
L2(MEM_IY, "iy")
L4(JP_IX, "(ix)")
L4(JP_IY, "(iy)")

/* Indirect port and memory operands */
L3(PORT_C, "(c)")
L4(MEM_BC, "(bc)")
L4(MEM_DE, "(de)")
L4(MEM_HL, "(hl)")
L4(MEM_SP, "(sp)")

/* Restart vectors */
L3(H00, "00h")
L3(H08, "08h")
L3(H10, "10h")
L3(H18, "18h")
L3(H20, "20h")
L3(H28, "28h")
L3(H30, "30h")
L3(H38, "38h")
// [literal-lists]

#else /* DISASM_OPCODE_MAP */

/** @cond */
//! [opcode-table]
/* BASE instructions */

OP_LIST(BASE_OP, GROUP_BRANCH_MISC,
    (NOP,  _,   _),
    (EX,   AF,  AF_ALT),
    (DJNZ, REL, _),
    (JR,   REL, _),
    (JR,   NZ,  REL),
    (JR,   Z,   REL),
    (JR,   NC,  REL),
    (JR,   C,   REL))

/* Read each pair of columns as LD rr,nn (even y) then ADD HL,rr (odd y).
 * LUT2 saves four bytes over an eight-entry mnemonic table. */
LUT2(PAIR_OP, LD, ADD)
LUT8(PAIR_DST, BC,   HL,  DE,   HL,  HL,   HL,  SP_,  HL)
LUT8(PAIR_SRC, WORD, BC,  WORD, DE,  WORD, HL,  WORD, SP_)
BASE_OP(GROUP_LD_ADD_16, Y_LOOKUP(PAIR_OP), Y_LOOKUP(PAIR_DST), Y_LOOKUP(PAIR_SRC))

LD_SYMMETRIC(BASE_OP, GROUP_LD_INDIRECT,
    MEM_BC, A,
    MEM_DE, A,
    MEM_WORD, HL,
    MEM_WORD, A)

/* The low bit of y selects the operation, so each register pair
 * appears twice. The ED instructions SBC and ADC reuse REG_PAIR. */
LUT2(INC_DEC, INC, DEC)
LUT8(REG_PAIR, BC, BC, DE, DE, HL, HL, SP_, SP_)
BASE_OP(GROUP_INC_DEC_16, Y_LOOKUP(INC_DEC), Y_LOOKUP(REG_PAIR), _)

LUT8(REG8, B, C, D, E, H, L, MEM_HL, A)
BASE_OP(GROUP_INC_8, INC, Y_LOOKUP(REG8), _)
BASE_OP(GROUP_DEC_8, DEC, Y_LOOKUP(REG8), _)
BASE_OP(GROUP_LD_IMMEDIATE_8, LD, Y_LOOKUP(REG8), BYTE)
/* The encoding for LD (HL), (HL) is reserved for HALT. */
BASE_OP(GROUP_LD_REG, LD, Y_LOOKUP(REG8), REG_Z)
BASE_OP(GROUP_HALT, HALT_, _, _)

LUT8(ACC_OP, RLCA, RRCA, RLA, RRA, DAA, CPL, SCF, CCF)
BASE_OP(GROUP_ACCUMULATOR_MISC, Y_LOOKUP(ACC_OP), _, _)

LUT8(CONDITION, NZ, Z, NC, C, PO, PE, P, M)
BASE_OP(GROUP_RET_CONDITIONAL, RET, Y_LOOKUP(CONDITION), _)
BASE_OP(GROUP_JP_CONDITIONAL, JP, Y_LOOKUP(CONDITION), WORD)
BASE_OP(GROUP_CALL_CONDITIONAL, CALL, Y_LOOKUP(CONDITION), WORD)

OP_LIST(BASE_OP, GROUP_POP_MISC,
    (POP, BC,     _),
    (RET, _,      _),
    (POP, DE,     _),
    (EXX, _,      _),
    (POP, HL,     _),
    (JP,  MEM_HL, _),
    (POP, AF,     _),
    (LD,  SP_,    HL))

/* read_opcode() consumes prefixes. Keep their slots in y order. */
OP_LIST(BASE_OP, GROUP_CONTROL_MISC,
    (JP,  WORD,      _),
    (_,   _,         _), /* CB */
    (OUT, PORT_BYTE, A),
    (IN,  A,         PORT_BYTE),
    (EX,  MEM_SP,    HL),
    (EX,  DE,        FIXED_HL),
    (DI,  _,         _),
    (EI,  _,         _))

OP_LIST_1ARG(BASE_OP, GROUP_PUSH_CALL,
    (PUSH, BC),
    (CALL, WORD),
    (PUSH, DE),
    (_,    _), /* DD */
    (PUSH, HL),
    (_,    _), /* ED */
    (PUSH, AF),
    (_,    _)) /* FD */

/* Immediate and register ALU instructions share the same y values.
 * Only ADD, ADC and SBC print the accumulator before the source. */
LUT8(ALU_OP, ADD, ADC_, SUB, SBC, AND, XOR, OR, CP)
LUT8(ALU_ACC, A, A, _, A, _, _, _, _)
BASE_OP(GROUP_ALU_IMMEDIATE, Y_LOOKUP(ALU_OP), Y_LOOKUP(ALU_ACC), BYTE)
BASE_OP(GROUP_ALU_REG, Y_LOOKUP(ALU_OP), Y_LOOKUP(ALU_ACC), REG_Z)

LUT8(RST_VECTOR, H00, H08, H10, H18, H20, H28, H30, H38)
BASE_OP(GROUP_RESTART, RST, Y_LOOKUP(RST_VECTOR), _)

/* ED instructions for I/O, arithmetic, interrupts and block operations */

/* At y = 6, IN omits the destination and OUT sends zero. */
LUT8(IN_DST, B, C, D, E, H, L, _, A)
LUT8(OUT_SRC, B, C, D, E, H, L, N0, A)
ED_OP(GROUP_IN_PORT_C, IN, Y_LOOKUP(IN_DST), PORT_C)
ED_OP(GROUP_OUT_PORT_C, OUT, PORT_C, Y_LOOKUP(OUT_SRC))

LUT2(SBC_ADC, SBC, ADC_)
ED_OP(GROUP_SBC_ADC_16, Y_LOOKUP(SBC_ADC), HL, Y_LOOKUP(REG_PAIR))

LD_SYMMETRIC(ED_OP, GROUP_LD_PAIR_INDIRECT,
    MEM_WORD, BC,
    MEM_WORD, DE,
    MEM_WORD, HL,
    MEM_WORD, SP_)

ED_OP(GROUP_NEGATE, NEG, _, _)

LUT8(INT_RETURN, RETN, RETI, RETN, RETN, RETN, RETN, RETN, RETN)
LUT4(INT_MODE, N0, N0, N1, N2)
ED_OP(GROUP_INTERRUPT_RETURN, Y_LOOKUP(INT_RETURN), _, _)
ED_OP(GROUP_INTERRUPT_MODE, IM, Y_LOOKUP(INT_MODE), _)

OP_LIST(ED_OP, GROUP_ED_MISC,
    (LD,   I, A),
    (LD,   R, A),
    (LD,   A, I),
    (LD,   A, R),
    (RRD,  _, _),
    (RLD,  _, _),
    (NOP8, _, _),
    (NOP8, _, _))

/* LUT4 ignores the high bit of y, so IS_ED_BLOCK must exclude
 * y < 4 before selecting a block instruction. */
LUT4(BLOCK_LD, LDI, LDD, LDIR, LDDR)
LUT4(BLOCK_CP, CPI, CPD, CPIR, CPDR)
LUT4(BLOCK_IN, INI, IND, INIR, INDR)
LUT4(BLOCK_OUT, OUTI, OUTD, OTIR, OTDR)
ED_OP(GROUP_BLOCK_TRANSFER, Y_LOOKUP(BLOCK_LD), _, _)
ED_OP(GROUP_BLOCK_COMPARE, Y_LOOKUP(BLOCK_CP), _, _)
ED_OP(GROUP_BLOCK_INPUT, Y_LOOKUP(BLOCK_IN), _, _)
ED_OP(GROUP_BLOCK_OUTPUT, Y_LOOKUP(BLOCK_OUT), _, _)

ED_DEFAULT_OP(NOP8)

/* CB rotates, shifts and bit operations */

/* For DD CB and FD CB, apply_index_prefix() replaces the target
 * selected by z with indexed memory. */
LUT8(ROTATE, RLC, RRC, RL, RR, SLA, SRA, SLL, SRL)
LUT8(BIT_NUM, N0, N1, N2, N3, N4, N5, N6, N7)
CB_OP(GROUP_ROTATE_SHIFT, Y_LOOKUP(ROTATE), _, REG_Z)
CB_OP(GROUP_BIT_TEST, BIT, Y_LOOKUP(BIT_NUM), REG_Z)
CB_OP(GROUP_BIT_RESET, RES, Y_LOOKUP(BIT_NUM), REG_Z)
CB_OP(GROUP_BIT_SET, SET, Y_LOOKUP(BIT_NUM), REG_Z)
//! [opcode-table]
/** @endcond */

#endif
