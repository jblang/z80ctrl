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
 * @brief Native program loading and argument delivery.
 */
#pragma once
#include <stdint.h>
#include "bdos/bdos.h"
#include "fat/fat.h"

/** @brief Magic byte identifying the six-byte native PRG header. */
#define PRG_MAGIC 0xa5
/** @brief Size of the native PRG header in bytes. */
#define PRG_HEADER_SIZE 6
/** @brief Maximum token bytes including NUL terminators, after the count byte. */
#define PRG_ARG_BYTES 256u

/** @brief Load a native PRG in the mapping specified by its header.
 * The header contains the magic byte, bank byte, little-endian load
 * address and little-endian argument address (zero to omit arguments).
 * The payload begins at the load address. The argument area contains
 * a count byte followed by up to PRG_ARG_BYTES of NUL-terminated tokens.
 * Hold the bus throughout the call.
 * @param filename Resolved program path.
 * @param argc Number of tokens including the program name.
 * @param argv NUL-terminated launch tokens, copied directly to guest RAM.
 * @param[out] banks Initial bank selection for resetting the CPU on success.
 * @return Program entry address or UINT32_MAX on failure.
 */
uint32_t dma_load_prg(const char* filename, uint8_t argc, char* const argv[], uint8_t* banks);
