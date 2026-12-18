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
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/**
 * @file
 * @ingroup utilities
 * @brief Z80 disassembler.
 */

#ifndef DISASM_H
/** @brief Include guard for the Z80 disassembler. */
#define DISASM_H

#include <stdint.h>

/** @brief Buffer size for a full instruction such as `ld h, res 7, (iy-128)`, including the NUL. */
#define DISASM_TEXT_SIZE 24

/** @brief Decode and format one Z80 instruction from a caller-supplied byte source.
 * A decode reads at most seven bytes. Three index prefixes can precede
 * a four-byte ED instruction. A fourth consecutive DD or FD ends the
 * decode as `nop` and leaves the next byte untouched. The debugger
 * follows the full prefix chain when stepping.
 * @param output Writable buffer of at least DISASM_TEXT_SIZE bytes.
 * @param input Callback that returns the next byte and advances the source.
 * Every byte value is valid, so the callback cannot signal EOF.
 * @param ctx Caller-owned context passed unchanged to input.
 * @return Number of characters written, excluding the NUL. Count calls to
 * input to determine how many instruction bytes were consumed.
 */
uint8_t disasm_ctx(char* output, uint8_t (*input)(void*), void* ctx);

/** @brief Decode one instruction using a byte callback without context.
 * @param output Writable buffer of at least DISASM_TEXT_SIZE bytes.
 * @param input Callback with the same byte consumption contract as disasm_ctx().
 * @return Length of the formatted instruction excluding the NUL.
 */
uint8_t disasm(char* output, uint8_t (*input)(void));

/** @brief Print addresses, instruction bytes, ASCII, and mnemonics from Z80 memory.
 * The displayed address continues past FFFFh while memory reads wrap to
 * 0000h in the current bank mapping.
 * @param start First instruction address. The caller controls the memory bus.
 * @param end Last allowed instruction start address, inclusive. Both the
 * final instruction and the 16-byte read window may extend past this address.
 */
void disasm_mem(uint32_t start, uint32_t end);

#endif
