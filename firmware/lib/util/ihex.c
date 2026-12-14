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
#include <string.h>
#include "bus.h"
#include "memory.h"

#include "compiler.h"
#include "harvard.h"

#include "ihex.h"
#include "strutil.h"
#include "term.h"

/**
 * Record types for Intel HEX files
 */
enum ihex_rectype {
    IHEX_DATA = 0, /**< Data bytes at the record's 16-bit address. */
    IHEX_EOF, /**< End-of-file marker with zero count and address. */
    IHEX_ESA, /**< Extended segment address in 16-byte paragraphs. */
    IHEX_SSA, /**< Start segment address, validated and ignored. */
    IHEX_ELA, /**< Extended linear address in 64 KiB banks. */
    IHEX_SLA /**< Start linear address, validated and ignored. */
};

/** @brief Exclusive address limit of the selected mapper.
 * The classic register selects 16 pages of 32 KiB. The four-register
 * mapper selects 64 pages of 16 KiB.
 */
#ifdef BANK_PORT
#define IHEX_LIMIT 0x80000UL
#elif defined(BANK_BASE)
#define IHEX_LIMIT 0x100000UL
#else
#define IHEX_LIMIT 0x10000UL
#endif

/** @brief Last bank explicitly selected by the base command, initially zero. */
static uint8_t prompt_bank;
/** @brief Suppress writes after a rejected prompt address until resynchronized. */
static bool prompt_blocked;

void ihex_remember_base(void)
{
    prompt_bank = base_addr >> 16;
    prompt_blocked = false;
}

/** @brief Recognize a base change even if its payload or checksum is missing.
 * @param line Record prefix containing at least nine characters.
 * @return True for an extended segment or linear address header.
 */
static bool address_header(const char* line)
{
    return line[0] == ':' && line[7] == '0' && (line[8] == '2' || line[8] == '4');
}

void ihex_discard_line(const char* line)
{
    if (address_header(line))
        prompt_blocked = true;
}

/** @brief Result names and their matching program-memory messages. */
#define IHEX_RESULTS(X)                                  \
    X(IHEX_OK, "") /**< Record is valid. */ \
    X(IHEX_END, "") /**< Valid end-of-file marker. */ \
    X(IHEX_FORMAT, "invalid record format") /**< Invalid syntax or record fields. */ \
    X(IHEX_COUNT, "byte count mismatch") /**< Payload count disagrees with record length. */ \
    X(IHEX_CKSUM, "checksum mismatch") /**< Record checksum does not sum to zero. */ \
    X(IHEX_RANGE, "address out of range") /**< Address exceeds the available mapping. */ \
    X(IHEX_NOBASE, "need valid base address") /**< A previous address record failed. */ \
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
static const char ihex_rc_text[] PROGMEM =
#define IHEX_RC_TEXT(id, text) text "\0"
    IHEX_RESULTS(IHEX_RC_TEXT)
#undef IHEX_RC_TEXT
    ;
_Static_assert(IHEX_RECTYPE + 1 == IHEX_RC_COUNT, "ihex_rc enum");

/** @brief Decode one case-insensitive hexadecimal digit.
 * @param hex ASCII character to decode.
 * @return Value 0–15, or 255 for an invalid digit.
 */
static NOINLINE uint8_t fromhex(uint8_t hex)
{
    if ('0' <= hex && hex <= '9')
        return hex - '0';
    hex |= 0x20; /* Fold ASCII A–F to lowercase. */
    if ('a' <= hex && hex <= 'f')
        return hex - 'a' + 10;
    return 255;
}

/** @brief Decode one record and write its data only after validation.
 * Keep the header checks shared by the prompt and loadhex on AVR.
 * @param[in,out] ihex Record characters, optionally ending in LF or CRLF.
 * @param len Number of characters, excluding any NUL.
 * @param[in,out] blocked Reject data after a bad address until a valid address arrives.
 * @param[in,out] result Accumulate physical write bounds and totals for a stream, or NULL at the prompt.
 * @return IHEX_OK, IHEX_END or a diagnostic code.
 */
static NOINLINE uint8_t load_record(char* ihex, size_t len, bool* blocked, ihex_res* result)
{
    if (len < 9 || ihex[0] != ':')
        return IHEX_FORMAT;
    if (address_header(ihex))
        *blocked = true;
    if (ihex[len - 1] == '\n') {
        len--;
        if (ihex[len - 1] == '\r')
            len--;
    }
    if (len < IHEX_RECORD_OVERHEAD)
        return IHEX_FORMAT;

    /* Decode header, payload and checksum over the consumed text. The first
     * digit is at index 1, so each pair at i and i+1 produces byte i/2. */
    uint8_t* bin = (uint8_t*)ihex;
    uint8_t sum = 0;
    for (size_t i = 1; i < len; i += 2) {
        uint8_t hi = fromhex(ihex[i]);
        if (hi > 15)
            return IHEX_FORMAT;
        if (i + 1 == len)
            return IHEX_COUNT;
        uint8_t lo = fromhex(ihex[i + 1]);
        if (lo > 15)
            return IHEX_FORMAT;
        uint8_t value = (hi << 4) | lo;
        bin[i / 2] = value;
        sum += value;
    }
    uint8_t count = bin[0];
    if (len != IHEX_RECORD_OVERHEAD + 2u * count)
        return IHEX_COUNT;
    if (sum)
        return IHEX_CKSUM;

    uint16_t addr = (uint16_t)bin[1] << 8 | bin[2];
    uint8_t type = bin[3];
    if (type == IHEX_DATA) {
        if (*blocked)
            return IHEX_NOBASE;
        if (!count)
            return IHEX_OK;
        uint32_t start = base_addr + addr;
        uint32_t end = start + count - 1;
        /* The last byte must fit both the record's 16-bit window and the mapper. */
        if (addr > UINT16_MAX - (count - 1u) || end >= IHEX_LIMIT)
            return IHEX_RANGE;
        mem_write_banked(addr, bin + 4, count);
        if (result) {
            result->total += count;
            if (start < result->min)
                result->min = start;
            if (end > result->max)
                result->max = end;
        }
        return IHEX_OK;
    }
    /* All standard non-data records require offset zero. */
    if (type > IHEX_SLA)
        return IHEX_RECTYPE;
    if (addr)
        return IHEX_FORMAT;
    if (type == IHEX_EOF)
        return count ? IHEX_FORMAT : IHEX_END;
    if (type == IHEX_SSA || type == IHEX_SLA)
        return count == 4 ? IHEX_OK : IHEX_FORMAT;

    /* Only extended segment and linear addresses change the base. */
    if (count != 2)
        return IHEX_FORMAT;
    uint32_t value = (uint16_t)bin[4] << 8 | bin[5];
    uint32_t base = type == IHEX_ESA ? value << 4 : value << 16;
    if (base >= IHEX_LIMIT)
        return IHEX_RANGE;
    base_addr = base;
    *blocked = false;
    return IHEX_OK;
}

void load_ihex_line(char* line)
{
    uint8_t rc = load_record(line, strlen(line), &prompt_blocked, NULL);
    if (rc == IHEX_END) {
        base_addr = (uint32_t)prompt_bank << 16;
        prompt_blocked = false;
    } else if (rc != IHEX_OK)
        printf_P(PSTR("error: %S\n"), skip_strings(ihex_rc_text, rc));
}

/** @brief Read a file line through LF or stream exhaustion.
 * @param file Open input stream.
 * @param line Record buffer with capacity IHEX_MAX_LINE.
 * @return Stored byte count, zero at end of input, or -1 on a file error.
 */
static int read_ihex_line(FILE* file, char line[IHEX_MAX_LINE])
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
    return ferror(file) ? -1 : (int)len;
}

void load_ihex(FILE* file, ihex_res* result)
{
    /* A nested load may start in the middle of a pasted HEX sequence. */
    uint32_t previous = base_addr;
    bool blocked = false;
    /* Only file input needs room for a 255-byte record. */
    bool console = file == stdin;
    char ihex[console ? TERM_LINE_SIZE : IHEX_MAX_LINE];
    /* One-based line number for diagnostics. */
    uint16_t line = 0;
    /* Write bounds, accepted byte count and rejected record count. */
    *result = (ihex_res){ .min = UINT32_MAX };
    for (;;) {
        /* Characters retained for this record. */
        int len = console ? term_readline(file, ihex) : read_ihex_line(file, ihex);
        if (len == -1) {
            if (!console) {
                printf_P(PSTR("error reading file\n"));
                result->errors++;
            }
            break;
        }
        if (!len)
            break;
        line++;
        if (len == TERM_OVERFLOW) {
            if (address_header(ihex))
                blocked = true;
            printf_P(PSTR("error: line %u is too long\n"), line);
            result->errors++;
            continue;
        }
        uint8_t rc = load_record(ihex, len, &blocked, result);
        if (rc == IHEX_END)
            break;
        if (rc != IHEX_OK) {
            printf_P(PSTR("error: %S on line %u\n"), skip_strings(ihex_rc_text, rc), line);
            result->errors++;
        }
    }
    base_addr = previous;
}

/** @brief Maximum data bytes per record emitted by save_ihex(). */
#define BYTESPERLINE 16

/** @brief Format one Intel HEX record with a trailing LF and NUL.
 * @param bin Input payload of count bytes.
 * @param ihex Destination with room for 13 plus twice count bytes.
 * @param addr 16-bit address. Use zero for a count of zero.
 * @param count Payload length, or zero to emit EOF.
 */
static void bin_to_ihex(const uint8_t* bin, char* ihex, uint16_t addr, uint8_t count)
{
    /* Data versus EOF record type. */
    uint8_t type = count > 0 ? IHEX_DATA : IHEX_EOF;
    /* Sum of all record bytes before forming the two's-complement checksum. */
    uint8_t check = count + (addr >> 8) + (addr & 0xff) + type;
    /* Current output cursor. */
    char* p = ihex;

    *p++ = ':';
    p = append_hex_byte(p, count, HEX_UPPER);
    p = append_hex_byte(p, addr >> 8, HEX_UPPER);
    p = append_hex_byte(p, addr & 0xff, HEX_UPPER);
    p = append_hex_byte(p, type, HEX_UPPER);
    /* Zero-based payload offset in the binary buffer. */
    for (uint8_t i = 0; i < count; i++) {
        p = append_hex_byte(p, bin[i], HEX_UPPER);
        check += bin[i];
    }
    p = append_hex_byte(p, -check, HEX_UPPER);
    *p++ = '\n';
    *p = '\0';
}

NOINLINE int save_ihex(uint32_t start, uint16_t end, FILE* file)
{
    /* Memory bytes for the next record. */
    uint8_t bin[BYTESPERLINE];
    /* Encoded record, LF and NUL terminator. */
    char ihex[BYTESPERLINE * 2 + IHEX_RECORD_OVERHEAD + 2];
    uint16_t addr = start;
    uint8_t count = BYTESPERLINE; /* Zero selects the final EOF record. */
    while (!term_cancelled) {
        /* The distance to the last byte fits in 16 bits even for all 64 KiB. */
        uint16_t span = end - addr;
        if (count) {
            if (span < BYTESPERLINE)
                count = span + 1;
            mem_read_banked(addr, bin, count);
        }
        bin_to_ihex(bin, ihex, addr, count);
        for (char* p = ihex; *p; ++p)
            if (fputc(*p, file) == EOF)
                return EOF;
        if (!count)
            break;
        if (span < BYTESPERLINE) {
            count = 0;
            addr = 0;
        } else
            addr += count;
    }
    return 0;
}
