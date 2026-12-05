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

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io.h"
#include "memory.h"
#ifdef SST_FLASH
#include "sst39sf0x0.h"
#endif
#include "tms9918.h"

#include "harvard.h"
#include "strutil.h"

#include "z80ctrl.h"

#define MAX_MEMORY_ADDRESS 0xfffffUL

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

static void dump_mem(int argc, char* argv[], mem_readfunc_t reader)
{
    if (argc < 2)
        printf_P(PSTR("usage: %s [start] [end]\n"), argv[0]);

    static uint32_t start = 0;
    uint32_t end = 0;
    if (argc >= 2 && !parse_hex_err(argv[1], MAX_MEMORY_ADDRESS, &start))
        return;
    if (argc >= 3 && !parse_hex_err(argv[2], MAX_MEMORY_ADDRESS, &end))
        return;

    uint8_t buf[16];
    uint8_t buflen = screenwidth < 80 ? 8 : 16;

    if (end == 0)
        end = start + (screenheight - 3) * buflen;

    printf_P(PSTR("ADDR   "));
    for (uint8_t j = 0; j < buflen; j++) {
        printf_P(PSTR("+%X "), j);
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
        reader(i, buf, buflen);
        for (uint8_t j = 0; j < buflen; j++) {
            printf_P(PSTR("%02X "), buf[j]);
            if (j % 4 == 3 && screenwidth > 41)
                printf_P(PSTR(" "));
        }
        if (screenwidth > 40)
            printf_P(PSTR(" "));
        for (uint8_t j = 0; j < buflen; j++, i++)
            printf_P(PSTR("%c"), printable_char(buf[j], '.'));
        printf_P(PSTR("\n"));
    }
    start = end + buflen;
}

void cli_dump(int argc, char* argv[])
{
    dump_mem(argc, argv, mem_read_banked);
}

#ifdef TMS_BASE
void cli_tmsdump(int argc, char* argv[])
{
    dump_mem(argc, argv, tms_read);
}
#endif

static void fill_mem(int argc, char* argv[], mem_writefunc_t writer)
{
    (void)argc;
    uint32_t start, end;
    if (!parse_addr_range(argv[1], argv[2], MAX_MEMORY_ADDRESS, &start, &end))
        return;

    uint8_t buf[256];
    if (strcasecmp_P(argv[3], PSTR("asc")) == 0) {
        for (uint16_t i = 0; i < 256; i++)
            buf[i] = i;
    } else if (strcasecmp_P(argv[3], PSTR("desc")) == 0) {
        for (uint16_t i = 0; i < 256; i++)
            buf[i] = 255 - i;
    } else {
        uint32_t value;
        if (!parse_hex_err(argv[3], UINT8_MAX, &value))
            return;
        memset(buf, value, sizeof buf);
    }

    uint32_t remaining = end - start + 1;
    while (remaining > 0) {
        uint16_t chunk = remaining < sizeof buf ? remaining : sizeof buf;
        writer(start, buf, chunk);
        start += chunk;
        remaining -= chunk;
    }
}

void cli_fill(int argc, char* argv[])
{
    fill_mem(argc, argv, mem_write_banked);
}

#ifdef TMS_BASE
void cli_tmsfill(int argc, char* argv[])
{
    fill_mem(argc, argv, tms_write);
}
#endif

/**
 * Poke values into memory
 */
void cli_poke(int argc, char* argv[])
{
    if (argc > MAXARGS) {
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
    (void)argc;
    uint32_t addr;
    if (strcasecmp_P(argv[1], PSTR("all")) == 0)
        addr = 0x80000;
    else if (!parse_hex_err(argv[1], MAX_MEMORY_ADDRESS, &addr))
        return;
    sst_erase(addr);
}
#endif