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
 * @ingroup monitor
 * @brief Monitor memory commands and file transfers to and from Z80 RAM.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io.h"
#include "memory.h"
#if FEAT_SST_FLASH
#include "sst39sf0x0.h"
#endif
#include "tms9918.h"

#include "compiler.h"
#include "harvard.h"
#include "ihex.h"
#include "strutil.h"
#include "term.h"

#include "z80ctrl.h"

/** Highest hexadecimal address accepted by monitor memory commands. */
#define MAX_MEMORY_ADDRESS 0xfffffUL

#if FEAT_BANKING
void cli_base(int argc, char* argv[])
{
    if (argc == 2) {
        uint32_t max_addr = mem_limit() - 1;
        uint32_t addr; /* Candidate 64 KiB-aligned base before validation. */
        if (!parse_hex(argv[1], max_addr, &addr))
            printf_P(PSTR("base address must be hexadecimal and within 00000-%05lX\n"), max_addr);
        else if ((addr & 0xffff) != 0)
            puts_P(PSTR("base address must be a multiple of 0x10000"));
        else {
            base_addr = addr;
#if FEAT_INTEL_HEX
            ihex_remember_base();
#endif
        }
    } else {
        printf_P(PSTR("current base address is %05lX\n"), base_addr);
    }
}
#endif

/** Print full rows of hexadecimal and ASCII data using the selected reader.
 *
 * The dump cursor is shared between the readers and persists across commands.
 * @param argc Argument count including the command name.
 * @param argv Command name and optional hexadecimal start and end addresses.
 * @param reader Callback that supplies one row from Z80 RAM or video RAM.
 */
static void dump_mem(int argc, char* argv[], mem_readfunc_t reader)
{
    if (argc < 2)
        printf_P(PSTR("usage: %s [start] [end]\n"), argv[0]);

    static uint32_t start = 0; /* Saved starting address for a later dump. */
    uint32_t end = 0;          /* Last permitted row start, or zero for a screenful. */
    if (argc >= 2 && !parse_hex_err(argv[1], MAX_MEMORY_ADDRESS, &start))
        return;
    if (argc >= 3 && !parse_hex_err(argv[2], MAX_MEMORY_ADDRESS, &end))
        return;

    uint8_t buf[16];                           /* Bytes fetched for one full row. */
    uint8_t buflen = screenwidth < 80 ? 8 : 16; /* Displayed bytes per row. */

    if (end == 0)
        end = start + (screenheight - 3) * buflen;

    /* j prints the per-byte offsets in the hexadecimal and ASCII headings. */
    term_watch_ctrl_c(true);
    fputs_P(PSTR("ADDR   "), stdout);
    for (uint8_t j = 0; j < buflen; j++) {
        printf_P(PSTR("+%X "), j);
        if (j % 4 == 3 && screenwidth > 41)
            putchar(' ');
    }
    if (screenwidth > 40)
        putchar(' ');
    for (uint8_t j = 0; j < buflen; j++)
        printf_P(PSTR("%X"), j);
    putchar('\n');

    /* i is the current row address. Each j selects a byte of the row for
     * the hex or ASCII column, and the ASCII pass advances i. */
    uint32_t i = start;
    while (i <= end && !term_cancelled) {
        printf_P(PSTR("%05lX  "), base_addr + i);
        reader(i, buf, buflen);
        for (uint8_t j = 0; j < buflen; j++) {
            printf_P(PSTR("%02X "), buf[j]);
            if (j % 4 == 3 && screenwidth > 41)
                putchar(' ');
        }
        if (screenwidth > 40)
            putchar(' ');
        for (uint8_t j = 0; j < buflen; j++, i++)
            printf_P(PSTR("%c"), printable_char(buf[j], '.'));
        putchar('\n');
    }
    term_watch_ctrl_c(false);
    start = term_cancelled ? i : end + buflen;
}

void cli_dump(int argc, char* argv[])
{
    dump_mem(argc, argv, mem_read_banked);
}

#if FEAT_TMS9918
void cli_tmsdump(int argc, char* argv[])
{
    dump_mem(argc, argv, tms_read);
}
#endif

/** @brief Prepare a pattern in the caller's buffer and write it across the range.
 * Kept NOINLINE so the 256-byte buffer stays off this frame.
 * @param argv Command name, inclusive hexadecimal bounds and pattern operand.
 * @param writer Callback that accepts each chunk at its destination address.
 * @param buf Caller-supplied 256-byte pattern buffer.
 */
static NOINLINE void fill_mem_buf(char* argv[], mem_writefunc_t writer, uint8_t buf[256])
{
    uint32_t start, end; /* Next address to write and inclusive range end. */
    if (!parse_addr_range(argv[1], argv[2], MAX_MEMORY_ADDRESS, &start, &end))
        return;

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
        memset(buf, value, 256);
    }

    uint32_t remaining = end - start + 1; /* Bytes still owed to the writer. */
    while (remaining > 0) {
        /* Next write length, capped at the pattern buffer size. */
        uint16_t chunk = remaining < 256 ? remaining : 256;
        writer(start, buf, chunk);
        start += chunk;
        remaining -= chunk;
    }
}

/** Prepare a 256-byte pattern and write it across the requested range.
 * @param argc Argument count including the command name.
 * @param argv Command name, inclusive hexadecimal bounds and pattern operand.
 * @param writer Callback that accepts each chunk at its destination address.
 */
static void fill_mem(int argc, char* argv[], mem_writefunc_t writer)
{
    (void)argc;
    uint8_t buf[256];
    fill_mem_buf(argv, writer, buf);
}

void cli_fill(int argc, char* argv[])
{
    fill_mem(argc, argv, mem_write_banked);
}

#if FEAT_TMS9918
void cli_tmsfill(int argc, char* argv[])
{
    fill_mem(argc, argv, tms_write);
}
#endif

/** @brief Validate and write batch operands for @ref cli_poke.
 * Kept NOINLINE so the byte buffer stays off the interactive poke stack frame.
 * @param addr First target address in the current 64 KiB bank.
 * @param argc Argument count including the command name (at least 3).
 * @param argv Command tokens starting at the command name.
 */
static NOINLINE void poke_batch(uint32_t addr, int argc, char* argv[])
{
    uint8_t bytes[MAXARGS - 2];
    for (int i = 2; i < argc; i++) {
        uint32_t value;
        if (!parse_hex(argv[i], UINT8_MAX, &value)) {
            puts_P(PSTR("invalid poke byte"));
            return;
        }
        bytes[i - 2] = value;
    }
    for (int i = 2; i < argc; i++, addr++)
        mem_write_banked(addr, &bytes[i - 2], 1);
}

void cli_poke(int argc, char* argv[])
{
    if (argc > MAXARGS) {
        puts_P(PSTR("usage: poke <start> [value...]"));
        return;
    }
    uint32_t addr; /* First address, then the byte currently being edited. */
    if (!parse_hex(argv[1], MAX_MEMORY_ADDRESS, &addr) ||
        (argc >= 3 && (uint32_t)(argc - 3) > MAX_MEMORY_ADDRESS - addr)) {
        puts_P(PSTR("invalid poke address range"));
        return;
    }
    if (argc >= 3) {
        poke_batch(addr, argc, argv);
        return;
    }
    puts_P(PSTR("enter valid hex to replace; blank to leave unchanged; 'x' to exit."));
    for (; addr <= MAX_MEMORY_ADDRESS; addr++) {
        char buf[16];  /* Interactive reply for this address. */
        uint8_t value; /* Current byte to print, then the replacement byte. */
        mem_read_banked(addr, &value, 1);
        printf_P(PSTR("%05lX=%02X : "), addr + base_addr, value);
        if (cli_readline(stdin, buf, sizeof buf) <= 0)
            break;
        if (*buf == '\n' || *buf == '\r' || *buf == '\0')
            continue;
        uint32_t parsed; /* Checked hexadecimal replacement before narrowing. */
        if (!parse_hex(buf, UINT8_MAX, &parsed))
            break;
        value = parsed;
        mem_write_banked(addr, &value, 1);
    }
}

#if FEAT_SST_FLASH
void cli_erase(int argc, char* argv[])
{
    (void)argc;
    if (mem_type != MEM_512K_ROM_RAM) {
        puts_P(PSTR("flash requires 512K ROM/RAM card"));
        return;
    }
    uint32_t addr; /* Sector address, or an out-of-chip address for whole-chip erase. */
    if (strcasecmp_P(argv[1], PSTR("all")) == 0)
        addr = 0x80000;
    else if (!parse_hex_err(argv[1], MAX_MEMORY_ADDRESS, &addr))
        return;
    sst_erase(addr);
}
#endif
