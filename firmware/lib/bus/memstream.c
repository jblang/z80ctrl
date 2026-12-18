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
 * @file
 * @ingroup bus
 * @brief Chunked transfers between FatFs files and Z80 memory.
 */

#include <string.h>

#include "memstream.h"
#include "compiler.h"
#include "harvard.h"

#if defined(__GNUC__) && !defined(__clang__)
/** @brief Keep a single out-of-line stream routine in GCC builds. */
#define MEMSTREAM_NOINLINE NOINLINE __attribute__((noclone))
#else
/** @brief Keep stream routines out of line on compilers without noclone. */
#define MEMSTREAM_NOINLINE NOINLINE
#endif

bool mem_load_asset(const char* path, mem_writefunc_t writefn, uint16_t addr, uint16_t size)
{
    FIL file;
    uint8_t scratch[64];
    if (strlen_P(path) >= sizeof scratch)
        return false;
    strcpy_P((char*)scratch, path);
    FRESULT fr = f_open(&file, (char*)scratch, FA_READ);
    if (fr == FR_OK) {
        fr = f_size(&file) == size
            ? mem_stream_from_file(&file, writefn, addr, size, scratch, sizeof scratch, true, false, NULL)
            : FR_INVALID_OBJECT;
        FRESULT closed = f_close(&file);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        printf_P(PSTR("cannot load %S (expected %u bytes): %S\n"), path, size, ffw_error(fr));
    return fr == FR_OK;
}

MEMSTREAM_NOINLINE FRESULT mem_stream_from_file(
    FIL* fp, mem_writefunc_t writefn, uint32_t addr, uint32_t max_len,
    uint8_t* scratch, UINT scratch_len, bool require_exact, bool log_errors,
    uint32_t* transferred)
{
    FRESULT fr = FR_OK;  /* Final read status or exact-length failure. */
    uint32_t total = 0; /* Bytes already passed to the destination writer. */
    while (max_len > 0) {
        /* req is the next requested chunk size. got is the actual count
         * FatFs supplied, which can be smaller at EOF. */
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
    FRESULT fr = FR_OK;  /* Final write status, including short-write detection. */
    uint32_t total = 0; /* Bytes FatFs accepted, even from a failed final write. */
    while (len > 0) {
        /* req is the chunk staged by the reader. put is the recorded write count. */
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
    uint32_t avail = 0x10000UL - addr;                /* Bytes before guest address wrap. */
    size_t limit = avail < cap ? (size_t)avail : cap; /* Bound imposed by both address spaces. */
    size_t pos = 0;                                  /* Bytes searched so far. */
    while (pos < limit) {
        size_t chunk = limit - pos; /* Bytes to read before the next terminator search. */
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
    uint16_t slen = (uint16_t)strlen(src); /* Source bytes before the terminator. */
    if (slen + 1u > maxlen)
        return FR_INVALID_PARAMETER;
    mem_write(addr, src, slen + 1u);
    if (out_len)
        *out_len = slen;
    return FR_OK;
}
