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
 * @brief Functions for loading and saving Intel HEX files.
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
    IHEX_DATA = 0, /**< Data bytes at the record's 16-bit address. */
    IHEX_EOF, /**< End-of-file marker with zero count and address. */
    IHEX_ESA, /**< Extended segment address record, unsupported. */
    IHEX_SSA, /**< Start segment address record, unsupported. */
    IHEX_ELA, /**< Extended linear address record, unsupported. */
    IHEX_SLA /**< Start linear address record, unsupported. */
};

/** @brief Result names and their matching program-memory messages. */
#define IHEX_RESULTS(X)                                  \
    X(IHEX_OK, "ok") /**< Record is valid. */ \
    X(IHEX_FORMAT, "invalid record format") /**< Invalid syntax, address range, or EOF record. */ \
    X(IHEX_COUNT, "byte count mismatch") /**< Payload count disagrees with record length. */ \
    X(IHEX_CKSUM, "checksum mismatch") /**< Record checksum does not sum to zero. */ \
    X(IHEX_RECTYPE, "unsupported record type") /**< Record type is unsupported. */

/** @brief Result of checking an Intel HEX record. */
enum ihex_rc {
/** @brief Emit a result enum entry from the result table. */
#define IHEX_RC_ENUM(id, text) id,
    IHEX_RESULTS(IHEX_RC_ENUM)
#undef IHEX_RC_ENUM
    IHEX_RC_COUNT /**< Number of parser results. */
};

/** @def IHEX_RC_TEXT
 * @brief Emit a NUL-terminated message from the result table.
 */

/** @brief Error text corresponding to result codes. */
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
    uint8_t count; /**< Payload length in bytes. */
    uint16_t addr; /**< Record address from the two-byte header. */
    uint8_t type; /**< Record type byte. */
    uint8_t rc; /**< Validation result. */
} ihex_rec;

/** @brief Characters in a record before payload digits and line ending. */
#define IHEX_RECORD_OVERHEAD 11
/** @brief Characters in a maximum-size record including CRLF. */
#define IHEX_MAX_LINE (IHEX_RECORD_OVERHEAD + 2 * UINT8_MAX + 2)

/** @brief Decode one case-insensitive hexadecimal digit.
 * @param hex ASCII character to decode.
 * @return Value 0–15, or 255 for an invalid digit.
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

/** @brief Encode a nibble as one uppercase hexadecimal digit.
 * @param nyb Value 0–15.
 * @return ASCII digit, or zero for an out-of-range value.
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

/** @brief Decode two already-validated hexadecimal digits.
 * @param digits Two readable characters, high digit first.
 * @return Decoded byte.
 */
static uint8_t hex_byte(const char* digits)
{
    return fromhex(digits[0]) << 4 | fromhex(digits[1]);
}

/** @brief Parse a data or EOF record and verify its checksum.
 * @param ihex Record characters, optionally ending in LF or CRLF.
 * @param len Number of characters, excluding any NUL.
 * @param bin Destination with room for 255 bytes. Discard on a rejected record.
 * @return Decoded header and status.
 */
static ihex_rec ihex_to_bin(const char* ihex, size_t len, uint8_t* bin)
{
    /* Decoded header under construction, defaulting to a format error. */
    ihex_rec record = { .rc = IHEX_FORMAT };
    if (len > 0 && ihex[len - 1] == '\n') {
        len--;
        if (len > 0 && ihex[len - 1] == '\r')
            len--;
    }
    if (len < IHEX_RECORD_OVERHEAD || ihex[0] != ':')
        return record;

    /* Character offset during digit validation. */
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
    /* Running record checksum including the decoded header. */
    uint8_t sum = record.count + (record.addr >> 8) + (record.addr & 0xff) + record.type;
    /* Zero-based payload offset in the binary buffer. */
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

/** @brief Read through LF or stream exhaustion, keeping only the prefix that fits.
 * @param file Open input stream.
 * @param line Record buffer with capacity IHEX_MAX_LINE.
 * @return Stored byte count, or zero when no input remains.
 */
static size_t read_ihex_line(FILE* file, char line[IHEX_MAX_LINE])
{
    /* Characters retained in the line buffer. */
    size_t len = 0;
    /* Stream byte or EOF sentinel. */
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

ihex_res load_ihex(FILE* file)
{
    /* Input record text, without a required terminator. */
    char ihex[IHEX_MAX_LINE];
    /* Decoded record payload. */
    uint8_t bin[UINT8_MAX];
    /* One-based line number for diagnostics. */
    uint16_t line = 0;
    /* Write bounds, accepted byte count and rejected record count. */
    ihex_res result;
    result.min = 0xffff;
    result.max = 0;
    result.total = 0;
    result.errors = 0;
    for (;;) {
        /* Characters retained for this record. */
        size_t len = read_ihex_line(file, ihex);
        if (len == 0)
            break;
        line++;
        /* Decoded header under construction, defaulting to a format error. */
        /* Decoded record and validation status. */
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
        /* Last address written by this record. */
        uint16_t end = record.addr + (record.count - 1);
        if (end > result.max)
            result.max = end;
    }
    return result;
}

/** @brief Maximum data bytes per record emitted by save_ihex(). */
#define BYTESPERLINE 16

/** @brief Append one byte as two uppercase hexadecimal characters.
 * @param dst Output cursor with room for two characters.
 * @param val Byte to encode.
 * @return Updated output cursor.
 */
static char* put_hex_byte(char* dst, uint8_t val)
{
    *dst++ = tohex(val >> 4);
    *dst++ = tohex(val & 0xf);
    return dst;
}

/** @brief Format a byte array as one Intel HEX record without a line ending.
 * @param bin Input payload of count bytes.
 * @param ihex Destination with room for 12 plus twice count bytes.
 * @param addr 16-bit address. Use zero for a count of zero.
 * @param count Payload length, or zero to emit EOF.
 */
void bin_to_ihex(uint8_t* bin, char* ihex, uint16_t addr, uint8_t count)
{
    /* Data versus EOF record type. */
    uint8_t type = count > 0 ? IHEX_DATA : IHEX_EOF;
    /* Sum of all record bytes before forming the two's-complement checksum. */
    uint8_t check = count + (addr >> 8) + (addr & 0xff) + type;
    /* Current output cursor. */
    char* p = ihex;

    *p++ = ':';
    p = put_hex_byte(p, count);
    p = put_hex_byte(p, addr >> 8);
    p = put_hex_byte(p, addr & 0xff);
    p = put_hex_byte(p, type);
    /* Zero-based payload offset in the binary buffer. */
    for (uint8_t i = 0; i < count; i++) {
        p = put_hex_byte(p, bin[i]);
        check += bin[i];
    }
    p = put_hex_byte(p, ~check + 1);
    *p = '\0';
}

int save_ihex(uint32_t start, uint16_t end, FILE* file)
{
    /* Payload size of the next record. */
    uint8_t count;
    /* Memory bytes for the next record. */
    uint8_t bin[BYTESPERLINE];
    /* Encoded record and its NUL terminator. */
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
