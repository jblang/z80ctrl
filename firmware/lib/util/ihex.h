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

/** @brief Summary of data records written to Z80 memory. */
typedef struct {
    uint16_t min; /**< Lowest byte address written, or FFFFh if no data was written. */
    uint16_t max; /**< Highest byte address written, or zero if no data was written. */
    uint16_t total; /**< Bytes written, including overlaps, counted modulo 65536. */
    uint8_t errors; /**< Rejected records, counted modulo 256. */
} ihex_res;

/** @brief Write an inclusive 16-bit Z80 memory range as Intel HEX data and EOF records.
 * @param start First address. The caller ensures start is at most end and the AVR can
 * access the bus.
 * @param end Last address, inclusive.
 * @param file Open output stream owned by the caller.
 * @return Zero on success or Ctrl+C, or EOF on a stream failure. A partial HEX stream may remain.
 */
int save_ihex(uint32_t start, uint16_t end, FILE* file);
/** @brief Load valid Intel HEX data records into banked Z80 memory.
 *
 * Reads through a valid Intel HEX EOF record, Ctrl+C or the end of the stream. Reports and skips
 * malformed records and unsupported types, and preserves earlier writes. Only 16-bit data
 * addresses are supported.
 * @param file Open input stream owned by the caller. The caller ensures the AVR can access
 * the bus.
 * @return Counts and inclusive address bounds of writes already performed.
 */
ihex_res load_ihex(FILE* file);

#endif
