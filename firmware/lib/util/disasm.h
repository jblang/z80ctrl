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

/** @brief Decode and format one Z80 instruction from a caller-supplied byte source.
 * Consumes up to four consecutive DDh or FDh bytes. A run of four such prefixes is printed
 * as nop.
 * @param input Callback that returns the next byte and advances the source. It must supply
 * up to seven readable bytes and has no EOF result.
 * @param ctx Caller-owned context passed unchanged to input.
 * @param output Writable output buffer. Provide the 64 bytes used by disasm_mem().
 * @return Formatted instruction length in bytes excluding the trailing NUL.
 */
uint8_t disasm_ctx(uint8_t (*input)(void*), void* ctx, char* output);
/** @brief Decode one instruction using a byte callback without context.
 * @param input Callback with the same byte consumption contract as disasm_ctx().
 * @param output Writable 64-byte output buffer.
 * @return Length of the formatted instruction excluding the NUL.
 */
uint8_t disasm(uint8_t (*input)(void), char* output);
/** @brief Print addresses, instruction bytes, ASCII, and mnemonics from Z80 memory.
 * @param start First instruction address. The caller controls the memory bus.
 * @param end Last allowed instruction start address, inclusive. Fetches occur in 256-byte
 * chunks and can read beyond end.
 */
void disasm_mem(uint32_t start, uint32_t end);

#endif
