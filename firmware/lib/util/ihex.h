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
 * @brief Functions for loading and saving Intel HEX files.
 */

#ifndef UTIL_IHEX_H
/** @brief Include guard for the Intel HEX interface. */
#define UTIL_IHEX_H

#include <stdint.h>
#include <stdio.h>

/** @brief Record characters excluding the payload and line ending. */
#define IHEX_RECORD_OVERHEAD 11
/** @brief Capacity for a maximum-size record and CRLF. */
#define IHEX_MAX_LINE (IHEX_RECORD_OVERHEAD + 2 * UINT8_MAX + 2)

/** @brief Summary of data records written to Z80 memory. */
typedef struct {
    uint32_t min; /**< Lowest physical address written, or UINT32_MAX for no data. */
    uint32_t max; /**< Highest physical address written, or zero for no data. */
    uint32_t total; /**< Bytes written, including overlaps. */
    uint16_t errors; /**< Number of errors encountered. */
} ihex_res;

/** @brief Write an inclusive 16-bit Z80 memory range as Intel HEX data and EOF records.
 * @param start First address. The caller ensures start is at most end and the AVR can
 * access the bus.
 * @param end Last address, inclusive.
 * @param file Open output stream owned by the caller.
 * @return Zero on success or Ctrl+C, or EOF on a stream failure. A partial HEX stream may remain.
 */
int save_ihex(uint32_t start, uint16_t end, FILE* file);
/** @brief Remember the newly selected 64 KiB-aligned monitor base for prompt EOF. */
void ihex_remember_base(void);
/** @brief Block subsequent prompt data if a discarded line tried to change the base.
 * @param line Prefix of an overlong console line, at least nine characters.
 */
void ihex_discard_line(const char* line);
/** @brief Apply one monitor record to banked Z80 memory with the bus held.
 * Extended addresses change the active base. EOF restores the last explicit base.
 * Ignore valid start addresses and report invalid records without writing memory.
 * @param[in,out] line NUL-terminated Intel HEX text, decoded in place.
 */
void load_ihex_line(char* line);
/** @brief Load valid Intel HEX data records into banked Z80 memory.
 *
 * Reads through a valid Intel HEX EOF record, console cancellation (blank line or Ctrl+C),
 * or the end of the stream. Reports and skips malformed records and unsupported
 * types, preserving earlier writes. Extended addresses select absolute bases.
 * Valid start addresses are ignored. Restore the incoming base on every exit.
 * @param file stdin for edited console input, or an open file. The caller ensures the AVR can access
 * the bus.
 * @param[out] result Receives counts and inclusive address bounds of completed writes.
 */
void load_ihex(FILE* file, ihex_res* result);

#endif
