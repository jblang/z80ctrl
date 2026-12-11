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
 * @brief File-to-memory streaming and transfer callback contracts.
 *
 * Both streaming functions operate synchronously in caller-sized chunks.
 *
 * - The caller owns the file and scratch buffer. The file stays open.
 * - I/O starts at the current file position and leaves it where the transfer
 *   reached, including any progress before failure.
 * - Callbacks consume or fill scratch before returning.
 * - Hold the bus throughout calls that access Z80 RAM and keep the required
 *   mapping available. Other devices require their own callback setup.
 *
 * The transferred count describes completed work at the destination.
 * Read failures exclude the rejected chunk. Write failures include bytes
 * already written from the final chunk.
 */

#ifndef BUS_MEMSTREAM_H
/** @brief Include guard for the memory streaming interface. */
#define BUS_MEMSTREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ffwrap.h"
#include "memory.h"

/** @brief Load a fixed-size SD-card asset, reporting failures on the monitor.
 * @param path Absolute FAT filename in program memory, up to 63 bytes.
 * @param writefn Memory or VRAM writer.
 * @param addr First destination address.
 * @param size Required file length in bytes.
 * @return True after the entire file was transferred and closed.
 */
bool mem_load_asset(const char* path, mem_writefunc_t writefn, uint16_t addr, uint16_t size);

/** @brief Copy from an open file to a memory device in caller-sized chunks.
 *
 * Follow the file overview's ownership and bus requirements.
 *
 * | Successful short read | Writer receives | Result |
 * | --- | --- | --- |
 * | require_exact is false | Available bytes | FR_OK |
 * | require_exact is true | No bytes from this chunk | FR_INT_ERR |
 *
 * @param fp Open file to read, left open on return.
 * @param writefn Callback that consumes each accepted chunk from scratch.
 * @param addr First destination address passed to the writer.
 * @param max_len Maximum number of bytes to copy. Zero skips the transfer.
 * @param scratch Caller-owned AVR RAM, used for each read.
 * @param scratch_len Scratch capacity in bytes, positive for a nonzero transfer.
 * @param require_exact Select short-read handling as shown above.
 * @param log_errors Use the reporting wrapper for FatFs read errors.
 * @param[out] transferred Optional count of bytes passed to the writer.
 * On error it counts only earlier accepted chunks, even if the failed or
 * short read advanced the file position.
 * @return FR_OK, the FatFs read error, or FR_INT_ERR for an exact short read.
 */
FRESULT mem_stream_from_file(
    FIL* fp, mem_writefunc_t writefn, uint32_t addr, uint32_t max_len,
    uint8_t* scratch, UINT scratch_len, bool require_exact, bool log_errors,
    uint32_t* transferred);

/** @brief Copy a fixed number of bytes from a device into an open file.
 *
 * Follow the file overview's ownership and bus requirements.
 *
 * @param fp Open destination file to write at its current position.
 * @param readfn Callback that fills the requested part of scratch.
 * @param addr First source address passed to the reader.
 * @param len Number of bytes to copy. Zero skips the transfer.
 * @param scratch Caller-owned AVR RAM for staged bytes.
 * @param scratch_len Scratch capacity in bytes, positive for a nonzero transfer.
 * @param log_errors Report FatFs write errors to the console.
 * @param[out] transferred Optional count of bytes written, including any
 * partial final write before the error.
 * @return FR_OK on completion, FR_DENIED on a successful short write,
 * or the FatFs write error.
 */
FRESULT mem_stream_to_file(
    FIL* fp, mem_readfunc_t readfn, uint32_t addr, uint32_t len,
    uint8_t* scratch, UINT scratch_len, bool log_errors,
    uint32_t* transferred);

/** @brief Read a NUL-terminated string from 16-bit Z80 memory.
 * Hold the bus and keep the guest mapping while reading.
 * @param addr Guest address of the first byte. Reads stop by FFFFh.
 * @param[out] dst AVR RAM buffer. The last chunk can include bytes after the NUL.
 * @param cap Destination capacity in bytes, including the NUL.
 * @return True if a NUL was found. On false, dst may contain an unterminated prefix.
 */
bool mem_read_cstr(uint16_t addr, char* dst, size_t cap);
/** @brief Write a NUL-terminated string to 16-bit Z80 memory.
 * Hold the bus and keep the guest mapping while writing.
 * @param addr Guest destination address.
 * @param maxlen Reserved guest capacity, including the NUL. It must fit below 10000h.
 * @param src NUL-terminated AVR RAM string.
 * @param[out] out_len Optional output length excluding the NUL, set on success.
 * @return FR_OK on success or FR_INVALID_PARAMETER if the buffer or string is too large.
 */
FRESULT mem_write_cstr(uint16_t addr, uint16_t maxlen, const char* src, uint16_t* out_len);

#endif
