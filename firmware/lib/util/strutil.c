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
 * @brief String parsing, formatting and bounded filename extension helpers.
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include "strutil.h"
#include "compiler.h"
#include "harvard.h"

/** @brief Format one hexadecimal digit.
 * @param n Nibble value from 0 to 15.
 * @param letter_offset HEX_UPPER or HEX_LOWER.
 * @return ASCII digit or letter.
 */
static char hex_digit(uint8_t n, uint8_t letter_offset)
{
    return n + (n < 10 ? '0' : letter_offset);
}

/* Keep one writer even when only the disassembler needs it. */
NOINLINE char* append_hex_byte(char* output, uint8_t value, uint8_t letter_offset)
{
    *output++ = hex_digit(value >> 4, letter_offset);
    *output++ = hex_digit(value & 0x0f, letter_offset);
    return output;
}

/* The suffix lives in program memory on AVR. */
uint8_t filename_with_suffix(char* dest, size_t capacity, const char* name, PGM_P suffix)
{
    /* Filename length before adding a suffix. */
    size_t len = strlen(name);
    /* Suffix bytes to append, reduced to zero for an existing suffix. */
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

const char* skip_strings(const char* str, uint32_t count)
{
    /* Program-memory cursor through the packed entries. */
    const char* p;
    /* Number of entries skipped. */
    uint32_t i;
    for (p = str, i = 0; i < count; i++)
        while (pgm_read_byte(p++))
            ;
    return p;
}

bool parse_uint(const char* text, uint8_t base, uint32_t max, uint32_t* out)
{
    while (isspace((unsigned char)*text))
        text++;
    if (*text == '+')
        text++;
    if (base == 16 ? !isxdigit((unsigned char)*text) : !isdigit((unsigned char)*text))
        return false;

    /* First character left by strtoul, then the first non-space trailing character. */
    char* end;
    errno = 0;
    /* Candidate prior to the maximum and overflow checks. */
    unsigned long value = strtoul(text, &end, base);
    while (isspace((unsigned char)*end))
        end++;
    if (*end != '\0' || errno == ERANGE || value > max)
        return false;
    *out = value;
    return true;
}

bool parse_uint_err(const char* text, uint8_t base, uint32_t max, uint32_t* out)
{
    if (!parse_uint(text, base, max, out)) {
        puts_P(PSTR("invalid argument"));
        return false;
    }
    return true;
}

bool parse_addr_range(const char* s1, const char* s2, uint32_t max, uint32_t* start, uint32_t* end)
{
    if (!parse_hex(s1, max, start) || !parse_hex(s2, max, end)) {
        puts_P(PSTR("invalid address"));
        return false;
    }
    if (*end < *start) {
        puts_P(PSTR("end address is before start address"));
        return false;
    }
    return true;
}

int8_t find_pgm_string(const char* text, PGM_P packed_list, uint8_t count)
{
    /* Current entry in the program-memory string table. */
    PGM_P p = packed_list;
    /* Index of the entry at p. */
    for (uint8_t i = 0; i < count; i++) {
        if (strcasecmp_P(text, p) == 0)
            return (int8_t)i;
        p += strlen_P(p) + 1;
    }
    return -1;
}

int parse_unix_opts(int argc, char* argv[], opt_unix_fn match, void* ctx)
{
    int out = 1;
    bool end_opts = false;
    for (int i = 1; i < argc; i++) {
        char* arg = argv[i];
        if (!end_opts && strcmp_P(arg, PSTR("--")) == 0) {
            end_opts = true;
            continue;
        }
        if (!end_opts && arg[0] == '-' && arg[1] != '\0') {
            for (const char* p = arg + 1; *p; p++) {
                if (!match(*p, ctx)) {
                    printf_P(PSTR("invalid option: -%c\n"), *p);
                    return -1;
                }
            }
            continue;
        }
        argv[out++] = arg;
    }
    argv[out] = NULL;
    return out;
}

int parse_dos_opts(int argc, char* argv[], opt_dos_fn match, void* ctx)
{
    int out = 1;
    bool end_opts = false;
    for (int i = 1; i < argc; i++) {
        char* arg = argv[i];
        if (!end_opts && strcmp_P(arg, PSTR("--")) == 0) {
            end_opts = true;
            continue;
        }
        if (!end_opts && arg[0] == '/' && arg[1] != '\0' &&
            !strpbrk_P(arg + 1, PSTR("/\\.*?")) && match(arg + 1, ctx)) {
            continue;
        }
        argv[out++] = arg;
    }
    argv[out] = NULL;
    return out;
}
