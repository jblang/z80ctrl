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

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

#include "strutil.h"
#include "harvard.h"

/* The suffix lives in program memory on AVR. */
uint8_t filename_with_suffix(char* dest, size_t capacity, const char* name, PGM_P suffix)
{
    size_t len = strlen(name);
    size_t suffix_len = strlen_P(suffix);
    if (len >= suffix_len && strcasecmp_P(name + len - suffix_len, suffix) == 0)
        suffix_len = 0;
    if (len >= capacity || suffix_len >= capacity - len)
        return 0;

    memcpy(dest, name, len);
    if (suffix_len != 0)
        memcpy_P(dest + len, suffix, suffix_len);
    dest[len + suffix_len] = '\0';
    return 1;
}

/**
 * Look up a text string by index from a NULL-separated PROGMEM array
 */
const char* skip_strings(const char* str, uint32_t count)
{
    const char* p;
    uint32_t i;
    for (p = str, i = 0; i < count; i++)
        while (pgm_read_byte(p++))
            ;
    return p;
}