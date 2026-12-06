/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @file memstream.h Shared chunked FatFS <-> Z80 memory transfer helpers
 */

#ifndef BUS_MEMSTREAM_H
#define BUS_MEMSTREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ffwrap.h"
#include "memory.h"

FRESULT mem_stream_from_file(
    FIL* fp, mem_writefunc_t writefn, uint32_t addr, uint32_t max_len,
    uint8_t* scratch, UINT scratch_len, bool require_exact, bool log_errors,
    uint32_t* transferred);

FRESULT mem_stream_to_file(
    FIL* fp, mem_readfunc_t readfn, uint32_t addr, uint32_t len,
    uint8_t* scratch, UINT scratch_len, bool log_errors,
    uint32_t* transferred);

/* Read/write a NUL-terminated string from/to 16-bit Z80 RAM without wrapping past 0xFFFF. */
bool mem_read_cstr(uint16_t addr, char* dst, size_t cap);
FRESULT mem_write_cstr(uint16_t addr, uint16_t maxlen, const char* src, uint16_t* out_len);

#endif
