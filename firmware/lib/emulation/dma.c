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
 * @ingroup guest
 * @brief Native program launch arguments.
 */
#include <stdio.h>
#include <string.h>
#include "dma.h"
#include "bus.h"
#include "harvard.h"
#include "memory.h"
#include "memstream.h"

/** @brief Load a native program and deliver arguments into its declared RAM buffer. */
uint32_t dma_load_prg(const char* filename, uint8_t argc, char* const argv[], uint8_t* banks)
{
    FIL file;
    uint8_t scratch[512];
    if (f_open(&file, filename, FA_READ) != FR_OK) {
        printf_P(PSTR("cannot open PRG '%s'\n"), filename);
        return UINT32_MAX;
    }

    uint32_t size = f_size(&file);
    UINT prefix = size < sizeof scratch ? (UINT)size : sizeof scratch;
    UINT got;
    if (prefix <= PRG_HEADER_SIZE || ffw_read(&file, scratch, prefix, &got) != FR_OK || got != prefix ||
        scratch[0] != PRG_MAGIC)
        goto invalid;

    uint8_t mapping = scratch[1];
    uint16_t start = scratch[2] | ((uint16_t)scratch[3] << 8);
    uint16_t dst = scratch[4] | ((uint16_t)scratch[5] << 8);
    if (mem_type == MEM_NONE || (mem_type == MEM_64K && mapping != 0x10) ||
        (start && start < 3) || size - PRG_HEADER_SIZE > 0x10000UL - start)
        goto invalid;

    if (dst) {
        if ((start && dst < 3) || dst > 0xffffu - PRG_ARG_BYTES || !argc)
            goto invalid;

        uint16_t length = 0;
        for (uint8_t i = 0; i < argc; i++) {
            size_t len = strlen(argv[i]) + 1;
            if (len > PRG_ARG_BYTES - length)
                goto invalid;
            length += len;
        }
    }

    mem_bank_native(mapping);
    mem_write(start, scratch + PRG_HEADER_SIZE, prefix - PRG_HEADER_SIZE);
    FRESULT fr = mem_stream_from_file(&file, mem_write,
        (uint32_t)start + prefix - PRG_HEADER_SIZE, size - prefix,
        scratch, sizeof scratch, true, true, NULL);
    FRESULT closed = ffw_close(&file);
    if (fr != FR_OK || closed != FR_OK) {
        puts_P(PSTR("incomplete PRG load"));
        return UINT32_MAX;
    }

    if (dst) {
        /* The validated argument span fits in 16 bits. Only the unused final
         * cursor can wrap when the last token ends at FFFFh. */
        uint16_t address = dst + 1;
        for (uint8_t i = 0; i < argc; i++) {
            size_t len = strlen(argv[i]) + 1;
            mem_write(address, argv[i], len);
            address += len;
        }
        /* Publish only after the arguments and entire image are in RAM. */
        mem_write(dst, &argc, 1);
    }
    *banks = mapping;
    return start;

invalid:
    ffw_close(&file);
    puts_P(PSTR("invalid PRG image or launch arguments"));
    return UINT32_MAX;
}
