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
#include <stdio.h>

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

const char* skip_strings(const char* str, uint8_t count)
{
    /* Program-memory cursor through the packed entries. */
    const char* p;
    /* Number of entries skipped. */
    uint8_t i;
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
    if (base == 16 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;

    uint32_t value = 0;
    bool have_digit = false;
    for (; *text; text++) {
        uint8_t c = (uint8_t)*text;
        uint8_t d;
        if (c >= '0' && c <= '9')
            d = c - '0';
        else if (base == 16 && (c | 0x20) >= 'a' && (c | 0x20) <= 'f')
            d = (uint8_t)((c | 0x20) - 'a' + 10);
        else
            break;
        if (d > max || value > (max - d) / base)
            return false;
        value = value * base + d;
        have_digit = true;
    }
    if (!have_digit)
        return false;
    while (isspace((unsigned char)*text))
        text++;
    if (*text != '\0')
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

bool parse_hex(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint(text, 16, max, out);
}

bool parse_dec(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint(text, 10, max, out);
}

bool parse_hex_err(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint_err(text, 16, max, out);
}

bool parse_dec_err(const char* text, uint32_t max, uint32_t* out)
{
    return parse_uint_err(text, 10, max, out);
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

/** @brief Partition argv into option flags and positional arguments in place.
 * @param argc Argument count including the command name.
 * @param[in,out] argv Argument vector compacted to command name plus non-option entries.
 * @param dos True for DOS `/` option syntax, false for Unix `-` option syntax.
 * @param ufn Callback invoked for each Unix flag character (when dos is false).
 * @param dfn Callback invoked for each DOS option token (when dos is true).
 * @param ctx Caller-owned state passed to ufn or dfn.
 * @return Remaining argument count, or -1 on an unrecognized Unix option.
 */
static int parse_opts_core(int argc, char* argv[], bool dos,
                           opt_unix_fn ufn, opt_dos_fn dfn, void* ctx)
{
    int out = 1;
    bool end_opts = false;
    char prefix = dos ? '/' : '-';
    for (int i = 1; i < argc; i++) {
        char* arg = argv[i];
        if (!end_opts && strcmp_P(arg, PSTR("--")) == 0) {
            end_opts = true;
            continue;
        }
        if (!end_opts && arg[0] == prefix && arg[1] != '\0') {
            if (dos) {
                if (!strpbrk_P(arg + 1, PSTR("/\\.*?")) && dfn(arg + 1, ctx))
                    continue;
            } else {
                for (const char* p = arg + 1; *p; p++) {
                    if (!ufn(*p, ctx)) {
                        printf_P(PSTR("invalid option: -%c\n"), *p);
                        return -1;
                    }
                }
                continue;
            }
        }
        argv[out++] = arg;
    }
    argv[out] = NULL;
    return out;
}

int parse_unix_opts(int argc, char* argv[], opt_unix_fn match, void* ctx)
{
    return parse_opts_core(argc, argv, false, match, NULL, ctx);
}

int parse_dos_opts(int argc, char* argv[], opt_dos_fn match, void* ctx)
{
    return parse_opts_core(argc, argv, true, NULL, match, ctx);
}

/** @brief Context used by @ref parse_flag_opts callbacks. */
typedef struct {
    PGM_P flags;   /**< Program-memory string of accepted single-character flags. */
    uint8_t* mask; /**< Output bitmask indexed by position in flags. */
} flag_opt_ctx_t;

/** @brief Match a Unix single-character option flag and set its bit in ctx.
 * @param flag Option character without the leading `-`.
 * @param ctx Pointer to @ref flag_opt_ctx_t.
 * @return True if flag matched an entry in flags, otherwise false.
 */
static bool match_flag_unix(char flag, void* ctx)
{
    flag_opt_ctx_t* fc = ctx;
    for (uint8_t i = 0;; i++) {
        char c = (char)pgm_read_byte(fc->flags + i);
        if (!c)
            return false;
        if (c == flag) {
            *fc->mask |= (uint8_t)(1u << i);
            return true;
        }
    }
}

/** @brief Match a single-character DOS option token (case-insensitive).
 * @param spec Option text without the leading `/`.
 * @param ctx Pointer to @ref flag_opt_ctx_t.
 * @return True if spec matched a single allowed flag, otherwise false.
 */
static bool match_flag_dos(const char* spec, void* ctx)
{
    if (spec[1] != '\0')
        return false;
    return match_flag_unix((char)tolower((unsigned char)spec[0]), ctx);
}

int parse_flag_opts(int argc, char* argv[], bool dos, PGM_P flags, uint8_t* mask)
{
    *mask = 0;
    flag_opt_ctx_t fc = { flags, mask };
    return parse_opts_core(argc, argv, dos, match_flag_unix, match_flag_dos, &fc);
}
