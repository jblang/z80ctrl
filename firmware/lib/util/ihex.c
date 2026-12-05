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
 * @file ihex.c Functions for loading and saving Intel HEX files
 */

#include <stdint.h>
#include "memory.h"

#include "harvard.h"

#include "ihex.h"
#include "strutil.h"

/**
 * Record types for Intel HEX files
 */
enum ihex_rectype {
    IHEX_DATA = 0,
    IHEX_EOF,
    IHEX_ESA,
    IHEX_SSA,
    IHEX_ELA,
    IHEX_SLA
};

#define IHEX_RESULTS(X)                                  \
    X(IHEX_OK, "ok")                                     \
    X(IHEX_FORMAT, "invalid record format")              \
    X(IHEX_COUNT, "byte count mismatch")                 \
    X(IHEX_CKSUM, "checksum mismatch")                   \
    X(IHEX_RECTYPE, "unsupported record type")

enum ihex_rc {
#define IHEX_RC_ENUM(id, text) id,
    IHEX_RESULTS(IHEX_RC_ENUM)
#undef IHEX_RC_ENUM
    IHEX_RC_COUNT
};

/**
 * Error text corresponding to result codes
 */
const char ihex_rc_text[] PROGMEM =
#define IHEX_RC_TEXT(id, text) text "\0"
    IHEX_RESULTS(IHEX_RC_TEXT)
#undef IHEX_RC_TEXT
    ;
_Static_assert(IHEX_RECTYPE + 1 == IHEX_RC_COUNT, "ihex_rc enum");

/**
 * Decoded Intel HEX record
 */
typedef struct {
    uint8_t count;
    uint16_t addr;
    uint8_t type;
    uint8_t rc;
} ihex_rec;

#define IHEX_RECORD_OVERHEAD 11
#define IHEX_MAX_LINE (IHEX_RECORD_OVERHEAD + 2 * UINT8_MAX + 2) // Includes CRLF.

/**
 * Convert from a hex digit to a binary nybble
 */
uint8_t fromhex(char hex)
{
    if ('0' <= hex && hex <= '9')
        return hex - '0';
    else if ('A' <= hex && hex <= 'F')
        return hex - 'A' + 10;
    else if ('a' <= hex && hex <= 'f')
        return hex - 'a' + 10;
    else
        return 255;
}

/**
 * Convert a binary nybble to a hex digit
 */
uint8_t tohex(uint8_t nyb)
{
    if (nyb <= 9)
        return '0' + nyb;
    else if (0xa <= nyb && nyb <= 0xf)
        return 'A' + nyb - 10;
    else
        return 0;
}

static uint8_t hex_byte(const char* digits)
{
    return fromhex(digits[0]) << 4 | fromhex(digits[1]);
}

/**
 * Parse a single Intel HEX record and convert it to binary
 */
static ihex_rec ihex_to_bin(const char* ihex, size_t len, uint8_t* bin)
{
    ihex_rec record = { .rc = IHEX_FORMAT };
    if (len > 0 && ihex[len - 1] == '\n') {
        len--;
        if (len > 0 && ihex[len - 1] == '\r')
            len--;
    }
    if (len < IHEX_RECORD_OVERHEAD || ihex[0] != ':')
        return record;

    for (size_t i = 1; i < len; i++)
        if (fromhex(ihex[i]) > 0xf)
            return record;

    record.count = hex_byte(ihex + 1);
    if (len != IHEX_RECORD_OVERHEAD + 2u * record.count) {
        record.rc = IHEX_COUNT;
        return record;
    }
    record.addr = (uint16_t)hex_byte(ihex + 3) << 8 | hex_byte(ihex + 5);
    record.type = hex_byte(ihex + 7);
    uint8_t sum = record.count + (record.addr >> 8) + (record.addr & 0xff) + record.type;
    for (uint8_t i = 0; i < record.count; i++) {
        bin[i] = hex_byte(ihex + 9 + 2u * i);
        sum += bin[i];
    }
    sum += hex_byte(ihex + len - 2);
    if (sum != 0) {
        record.rc = IHEX_CKSUM;
        return record;
    }

    if (record.type == IHEX_DATA) {
        if ((uint32_t)record.addr + record.count <= 0x10000UL)
            record.rc = IHEX_OK;
    } else if (record.type == IHEX_EOF) {
        if (record.count == 0 && record.addr == 0)
            record.rc = IHEX_OK;
    } else {
        record.rc = IHEX_RECTYPE;
    }
    return record;
}

static size_t read_ihex_line(FILE* file, char line[IHEX_MAX_LINE])
{
    size_t len = 0;
    int c;
    // Consume the whole line even if it is too long to fit in the buffer.
    while ((c = fgetc(file)) != EOF) {
        if (len < IHEX_MAX_LINE)
            line[len++] = c;
        if (c == '\n')
            break;
    }
    return len;
}

/**
 * Load an Intel HEX file into memory
 */
ihex_res load_ihex(FILE* file)
{
    char ihex[IHEX_MAX_LINE];
    uint8_t bin[UINT8_MAX];
    uint16_t line = 0;
    ihex_res result;
    result.min = 0xffff;
    result.max = 0;
    result.total = 0;
    result.errors = 0;
    for (;;) {
        size_t len = read_ihex_line(file, ihex);
        if (len == 0)
            break;
        line++;
        ihex_rec record = ihex_to_bin(ihex, len, bin);
        if (record.rc != IHEX_OK) {
            printf_P(PSTR("error: %S on line %d\n"), skip_strings(ihex_rc_text, record.rc), line);
            result.errors++;
            continue;
        }
        if (record.type == IHEX_EOF)
            break;
        if (record.count == 0)
            continue;

        mem_write_banked(record.addr, bin, record.count);
        result.total += record.count;
        if (record.addr < result.min)
            result.min = record.addr;
        uint16_t end = record.addr + (record.count - 1);
        if (end > result.max)
            result.max = end;
    }
    return result;
}

#define BYTESPERLINE 16

/**
 * Encode a byte array to a single Intel HEX record
 */
void bin_to_ihex(uint8_t* bin, char* ihex, uint16_t addr, uint8_t count)
{
    uint8_t check = count + (addr >> 8) + (addr & 0xff);
    int i;

    ihex[0] = ':';
    ihex[1] = tohex(count >> 4);
    ihex[2] = tohex(count & 0xf);
    ihex[3] = tohex((addr >> 12) & 0xf);
    ihex[4] = tohex((addr >> 8) & 0xf);
    ihex[5] = tohex((addr >> 4) & 0xf);
    ihex[6] = tohex(addr & 0xf);
    ihex[7] = '0';
    if (count > 0) {
        ihex[8] = '0';
    } else {
        check += 1;
        ihex[8] = '1';
    }
    for (i = 0; i < count; i++) {
        ihex[i * 2 + 9] = tohex(bin[i] >> 4);
        ihex[i * 2 + 10] = tohex(bin[i] & 0xf);
        check += bin[i];
    }
    check = ~check + 1;
    ihex[count * 2 + 9] = tohex(check >> 4);
    ihex[count * 2 + 10] = tohex(check & 0xf);
    ihex[count * 2 + 11] = '\0';
}

/**
 * Save a range of memory to an Intel HEX file
 */
int save_ihex(uint32_t start, uint16_t end, FILE* file)
{
    uint8_t count;
    uint8_t bin[BYTESPERLINE];
    char ihex[BYTESPERLINE * 2 + 12];
    for (;;) {
        if (end - start + 1 > BYTESPERLINE)
            count = BYTESPERLINE;
        else
            count = end - start + 1;
        mem_read_banked(start, bin, count);
        bin_to_ihex(bin, ihex, start, count);
        if (fprintf_P(file, PSTR("%s\n"), ihex) == EOF)
            return EOF;
        start += count;
        if (start > end) {
            bin_to_ihex(bin, ihex, 0, 0);
            if (fprintf_P(file, PSTR("%s\n"), ihex) == EOF)
                return EOF;
            break;
        }
    }
    return 0;
}