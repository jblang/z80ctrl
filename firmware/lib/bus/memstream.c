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
 * @file memstream.c Shared chunked FatFS <-> Z80 memory transfer helpers
 */

#include <string.h>

#include "memstream.h"

#if defined(__GNUC__) && !defined(__clang__)
#define MEMSTREAM_NOINLINE __attribute__((noinline, noclone))
#else
#define MEMSTREAM_NOINLINE __attribute__((noinline))
#endif

MEMSTREAM_NOINLINE FRESULT mem_stream_from_file(
    FIL* fp, mem_writefunc_t writefn, uint32_t addr, uint32_t max_len,
    uint8_t* scratch, UINT scratch_len, bool require_exact, bool log_errors,
    uint32_t* transferred)
{
    FRESULT fr = FR_OK;
    uint32_t total = 0;
    while (max_len > 0) {
        UINT req = max_len < scratch_len ? (UINT)max_len : scratch_len;
        UINT got = 0;
        fr = log_errors ? ffw_read(fp, scratch, req, &got) : f_read(fp, scratch, req, &got);
        if (fr != FR_OK)
            break;
        if (require_exact && got != req) {
            fr = FR_INT_ERR;
            break;
        }
        if (got == 0)
            break;
        writefn(addr, scratch, got);
        total += got;
        addr += got;
        max_len -= got;
        if (got < req)
            break;
    }
    if (transferred != NULL)
        *transferred = total;
    return fr;
}

MEMSTREAM_NOINLINE FRESULT mem_stream_to_file(
    FIL* fp, mem_readfunc_t readfn, uint32_t addr, uint32_t len,
    uint8_t* scratch, UINT scratch_len, bool log_errors,
    uint32_t* transferred)
{
    FRESULT fr = FR_OK;
    uint32_t total = 0;
    while (len > 0) {
        UINT req = len < scratch_len ? (UINT)len : scratch_len;
        UINT put = 0;
        readfn(addr, scratch, req);
        fr = log_errors ? ffw_write(fp, scratch, req, &put) : ffw_write_exact(fp, scratch, req, &put);
        total += put;
        if (fr != FR_OK)
            break;
        addr += put;
        len -= put;
    }
    if (transferred != NULL)
        *transferred = total;
    return fr;
}

bool mem_read_cstr(uint16_t addr, char* dst, size_t cap)
{
    uint32_t avail = 0x10000UL - addr;
    size_t limit = avail < cap ? (size_t)avail : cap;
    size_t pos = 0;
    while (pos < limit) {
        size_t chunk = limit - pos;
        if (chunk > 32)
            chunk = 32;
        mem_read((uint32_t)addr + pos, dst + pos, chunk);
        if (memchr(dst + pos, '\0', chunk) != NULL)
            return true;
        pos += chunk;
    }
    return false;
}

FRESULT mem_write_cstr(uint16_t addr, uint16_t maxlen, const char* src, uint16_t* out_len)
{
    if (maxlen == 0 || (uint32_t)addr + maxlen > 0x10000UL)
        return FR_INVALID_PARAMETER;
    uint16_t slen = (uint16_t)strlen(src);
    if (slen + 1u > maxlen)
        return FR_INVALID_PARAMETER;
    mem_write(addr, src, slen + 1u);
    if (out_len)
        *out_len = slen;
    return FR_OK;
}
