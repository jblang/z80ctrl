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
 * @file string.h string utility functions
 */

#ifndef UTIL_STRING_H
#define UTIL_STRING_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "harvard.h"

uint8_t filename_with_suffix(char* dest, size_t capacity, const char* name, PGM_P suffix);
const char* skip_strings(const char* str, uint32_t count);
bool parse_uint(const char* text, uint8_t base, uint32_t max, uint32_t* out);
bool parse_uint_err(const char* text, uint8_t base, uint32_t max, uint32_t* out);
bool parse_addr_range(const char* s1, const char* s2, uint32_t max, uint32_t* start, uint32_t* end);
int8_t find_pgm_string(const char* text, PGM_P packed_list, uint8_t count);

static inline bool parse_hex(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint(text, 16, max, out);
}

static inline bool parse_dec(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint(text, 10, max, out);
}

static inline bool parse_hex_err(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint_err(text, 16, max, out);
}

static inline bool parse_dec_err(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint_err(text, 10, max, out);
}

static inline char printable_char(uint8_t c, char fallback)
{
    return (0x20 <= c && c <= 0x7e) ? (char)c : fallback;
}

#endif