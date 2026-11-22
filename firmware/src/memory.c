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
 * @file memory.c memory-related commands
 */

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io.h"
#include "memory.h"
#include "tms9918.h"

#include "harvard.h"

#include "z80ctrl.h"

#define MAX_MEMORY_ADDRESS 0xfffffUL

static uint8_t parse_hex(const char* text, uint32_t max, uint32_t* result)
{
    while (isspace((unsigned char)*text))
        text++;
    if (*text == '+')
        text++;
    if (!isxdigit((unsigned char)*text))
        return 0;

    char* end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 16);
    while (isspace((unsigned char)*end))
        end++;
    if (*end != '\0' || errno == ERANGE || value > max)
        return 0;
    *result = value;
    return 1;
}

#if defined(BANK_PORT) || defined(BANK_BASE)
/**
 * Set the base address in memory
 */
void cli_base(int argc, char* argv[])
{
    if (argc == 2) {
        uint32_t addr;
        if (!parse_hex(argv[1], MAX_MEMORY_ADDRESS, &addr))
            printf_P(PSTR("base address must be hexadecimal and within 00000-FFFFF\n"));
        else if ((addr & 0xffff) != 0)
            printf_P(PSTR("base address must be a multiple of 0x10000\n"));
        else
            base_addr = addr;
    } else {
        printf_P(PSTR("current base address is %05lX\n"), base_addr);
    }
}
#endif

/**
 * Generate a hex dump from memory
 */
void cli_dump(int argc, char* argv[])
{
    uint8_t tms = (strcmp_P(argv[0], PSTR("tmsdump")) == 0);
    if (argc < 2) {
        printf_P(PSTR("usage: %s [start] [end]\n"), argv[0]);
    }

    static uint32_t start = 0;
    uint32_t end = 0;
    if (argc >= 2)
        start = strtoul(argv[1], NULL, 16);
    if (argc >= 3)
        end = strtoul(argv[2], NULL, 16);

    uint8_t buf[16];

    uint8_t buflen = 16;
    if (screenwidth < 80)
        buflen = 8;

    if (end == 0)
        end = start + (screenheight - 3) * buflen;

    printf_P(PSTR("ADDR   "));
    for (uint8_t j = 0; j < buflen; j++) {
        printf("+%X ", j);
        if (j % 4 == 3 && screenwidth > 41)
            printf_P(PSTR(" "));
    }
    if (screenwidth > 40)
        printf_P(PSTR(" "));
    for (uint8_t j = 0; j < buflen; j++)
        printf_P(PSTR("%X"), j);
    printf_P(PSTR("\n"));

    for (uint32_t i = start; i <= end;) {
        printf_P(PSTR("%05lX  "), base_addr + i);
#ifdef TMS_BASE
        if (tms)
            tms_read(i, buf, buflen);
        else
#endif
            mem_read_banked(i, buf, buflen);
        for (uint8_t j = 0; j < buflen; j++) {
            printf_P(PSTR("%02X "), buf[j]);
            if (j % 4 == 3 && screenwidth > 41)
                printf_P(PSTR(" "));
        }
        if (screenwidth > 40)
            printf_P(PSTR(" "));
        for (uint8_t j = 0; j < buflen; j++, i++) {
            if (0x20 <= buf[j] && buf[j] <= 0x7e)
                printf_P(PSTR("%c"), buf[j]);
            else
                printf_P(PSTR("."));
        }
        printf_P(PSTR("\n"));
    }
    start = end + buflen;
}

/**
 * Fill memory with a specified byte for a specified range
 */
void cli_fill(int argc, char* argv[])
{
    if (argc != 4) {
        printf_P(PSTR("usage: fill <start> <end> <value>\n"));
        return;
    }
    uint32_t start, end;
    if (!parse_hex(argv[1], MAX_MEMORY_ADDRESS, &start) ||
        !parse_hex(argv[2], MAX_MEMORY_ADDRESS, &end)) {
        printf_P(PSTR("invalid fill address\n"));
        return;
    }
    if (end < start) {
        printf_P(PSTR("end address is before start address\n"));
        return;
    }
#ifdef TMS_BASE
    uint8_t tms = (strcmp_P(argv[0], PSTR("tmsfill")) == 0);
#endif
    uint8_t buf[256];
    if (strcasecmp_P(argv[3], PSTR("asc")) == 0) {
        for (uint16_t i = 0; i < 256; i++)
            buf[i] = i;
    } else if (strcasecmp_P(argv[3], PSTR("desc")) == 0) {
        for (uint16_t i = 0; i < 256; i++)
            buf[i] = 255 - i;
    } else {
        uint32_t value;
        if (!parse_hex(argv[3], UINT8_MAX, &value)) {
            printf_P(PSTR("invalid fill byte\n"));
            return;
        }
        memset(buf, value, sizeof buf);
    }

    uint32_t remaining = end - start + 1;
    while (remaining > 0) {
        uint16_t chunk = remaining < sizeof buf ? remaining : sizeof buf;
#ifdef TMS_BASE
        if (tms)
            tms_write(start, buf, chunk);
        else
#endif
            mem_write_banked(start, buf, chunk);
        start += chunk;
        remaining -= chunk;
    }
}

/**
 * Poke values into memory
 */
void cli_poke(int argc, char* argv[])
{
    if (argc < 2 || argc > MAXARGS) {
        printf_P(PSTR("usage: poke <start> [value...]\n"));
        return;
    }
    uint32_t addr;
    if (!parse_hex(argv[1], MAX_MEMORY_ADDRESS, &addr) ||
        (argc >= 3 && (uint32_t)(argc - 3) > MAX_MEMORY_ADDRESS - addr)) {
        printf_P(PSTR("invalid poke address range\n"));
        return;
    }
    if (argc >= 3) {
        uint8_t bytes[MAXARGS - 2];
        for (int i = 2; i < argc; i++) {
            uint32_t value;
            if (!parse_hex(argv[i], UINT8_MAX, &value)) {
                printf_P(PSTR("invalid poke byte\n"));
                return;
            }
            bytes[i - 2] = value;
        }
        for (int i = 2; i < argc; i++, addr++)
            mem_write_banked(addr, &bytes[i - 2], 1);
        return;
    }
    printf_P(PSTR("enter valid hex to replace; blank to leave unchanged; 'x' to exit.\n"));
    for (; addr <= MAX_MEMORY_ADDRESS; addr++) {
        char buf[16];
        uint8_t value;
        mem_read_banked(addr, &value, 1);
        printf_P(PSTR("%05lX=%02X : "), addr + base_addr, value);
        if (cli_readline(stdin, buf, sizeof buf) <= 0)
            break;
        if (*buf == '\n' || *buf == '\r' || *buf == '\0')
            continue;
        uint32_t parsed;
        if (!parse_hex(buf, UINT8_MAX, &parsed))
            break;
        value = parsed;
        mem_write_banked(addr, &value, 1);
    }
}

#ifdef SST_FLASH
/**
 * Erase a flash sector or entire chip
 */
void cli_erase(int argc, char* argv[])
{
    if (argc < 2) {
        printf_P(PSTR("usage: erase <addr> | erase all\n"));
        return;
    }
    uint32_t addr;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0)
        addr = 0x80000;
    else
        addr = strtoul(argv[1], NULL, 16);
    sst_erase(addr);
}
#endif