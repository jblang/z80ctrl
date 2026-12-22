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
 * @ingroup guest
 * @brief CP/M FCB and directory entry formatting/matching helpers.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "harvard.h"
#include "strutil.h"

#include "fcb.h"
#include "ff.h"

/** @brief Compute the record count of one logical extent.
 * @param bytes File length remaining from the extent start.
 * @return The rounded-up record count, capped at 128.
 */
static uint8_t extent_records(uint32_t bytes)
{
    if (bytes >= EXTSIZ)
        return RECCNT;
    return ((uint16_t)bytes + (uint16_t)(RECSIZ - 1)) / (uint16_t)RECSIZ;
}

/** @brief Write eight little-endian allocation words, with zero for unused blocks.
 * @param out Destination for the sixteen allocation bytes.
 * @param position Byte position within the physical extent.
 * @param size File size in bytes.
 */
static void fill_allocation(uint8_t* out, uint32_t position, uint32_t size)
{
    uint16_t word = BDOS_DIR_BLOCKS +
        ((position / BDOS_PHYSICAL_EXTENT * BDOS_PHYSICAL_EXTENT) >> BDOS_BLOCK_SHIFT);
    uint16_t end = BDOS_DIR_BLOCKS + ((size + BDOS_BLOCK_SIZE - 1) >> BDOS_BLOCK_SHIFT);
    if (end > BDOS_TOTAL_BLOCKS)
        end = BDOS_TOTAL_BLOCKS;
    for (uint8_t i = 0; i < 8; i++, word++) {
        uint16_t entry = word < end ? word : 0;
        *out++ = (uint8_t)entry;
        *out++ = entry >> 8;
    }
}

/** @brief Refresh record count and allocation words for an FCB position.
 * @param fcb FCB to update.
 * @param position Byte position within the file.
 * @param size Current file size in bytes.
 */
void fcb_update_extent(fcb_t* fcb, uint32_t position, uint32_t size)
{
    uint32_t extent_start = position - position % EXTSIZ;
    fcb->rc = extent_start < size ? extent_records(size - extent_start) : 0;
    fill_allocation(fcb->al, position, size);
}

/** @brief Encode the extent number, record count and allocation of a directory entry.
 * @param[out] entry Directory slot with its user and name already set.
 * @param physical Zero-based physical extent within the file.
 * @param size Current file size in bytes.
 */
void fcb_dir_extent(dir_t* entry, uint8_t physical, uint32_t size)
{
    uint32_t offset = (uint32_t)physical * BDOS_PHYSICAL_EXTENT;
    uint32_t remaining = size - offset;
    /* EX and RC describe the last occupied 128-byte record within this entry. */
    uint16_t last_record = remaining >= BDOS_PHYSICAL_EXTENT ? BDOS_PHYSICAL_EXTENT / RECSIZ - 1 :
        remaining ? (remaining - 1) / RECSIZ : 0;
    uint16_t last_logical = physical * BDOS_EXTENTS_PER_ENTRY + last_record / RECCNT;
    entry->ex = last_logical % EXTCNT;
    entry->s1 = 0;
    entry->s2 = last_logical / EXTCNT;
    entry->rc = remaining ? last_record % RECCNT + 1 : 0;
    fill_allocation((uint8_t*)entry->al, offset, size);
}

bool fcb_fatname(char* fatname, const uint8_t* fcbname)
{
    /* Output cursor. field selects the basename or extension. */
    char* next = fatname;
    for (uint8_t field = 0; field < 2; field++) {
        /* Whether trailing spaces have started in this field. start and end bound its input bytes. */
        bool padding = false;
        uint8_t start = field == 0 ? 0 : 8;
        uint8_t end = field == 0 ? 8 : 11;
        for (uint8_t i = start; i < end; i++) {
            /* Character at index i with its top attribute bit cleared. */
            uint8_t c = fcbname[i] & 0x7f;
            if (c == ' ') {
                padding = true;
                continue;
            }
            if (padding || c <= ' ' || c == 0x7f || strchr_P(PSTR(".:/\\*?\"<>|+,;=[]"), c))
                return false;
            if (i == 8)
                *next++ = '.';
            *next++ = toupper(c);
        }
        if (next == fatname)
            return false;
    }
    *next = '\0';
    return true;
}

void fcb_setname(uint8_t* fcbname, const char* fatname)
{
    /* Destination index i and source index j, advanced independently for padding. */
    uint8_t i = 0, j = 0;
    while (i < 8)
        if (fatname[j] == '.' || fatname[j] == 0)
            fcbname[i++] = ' ';
        else if (fatname[j] == '*')
            fcbname[i++] = '?';
        else
            fcbname[i++] = toupper(fatname[j++] & 0x7f);
    /* Leave an extension wildcard for the second field. */
    while (fatname[j] == '*')
        j++;
    if (fatname[j] == '.')
        j++;
    while (i < 11)
        if (fatname[j] == 0)
            fcbname[i++] = ' ';
        else if (fatname[j] == '*')
            fcbname[i++] = '?';
        else
            fcbname[i++] = toupper(fatname[j++] & 0x7f);
}

bool fcb_short_name(const char* fatname, uint8_t name[11], char canonical[13])
{
    fcb_setname(name, fatname);
    return fcb_fatname(canonical, name) && strcasecmp(canonical, fatname) == 0;
}

void fcb_setdrivename(uint8_t* drive, uint8_t* filename, char* arg)
{
    if (arg[0] != '\0' && arg[1] == ':') {
        if (arg[0] >= 'a' && arg[0] <= 'p')
            *drive = arg[0] - 'a' + 1;
        else if (arg[0] >= 'A' && arg[0] <= 'P')
            *drive = arg[0] - 'A' + 1;
        else
            *drive = 0;
        fcb_setname(filename, arg + 2);
    } else {
        fcb_setname(filename, arg);
    }
}

uint8_t fcb_match(const uint8_t* mask, const uint8_t* fcbname)
{
    /* i selects the current name byte. */
    for (uint8_t i = 0; i < 11; i++) {
        /* Pattern character with the attribute bit ignored. */
        uint8_t c = mask[i] & 0x7f;
        if (c != '?' && toupper(c) != toupper(fcbname[i] & 0x7f))
            return 0;
    }
    return 1;
}

void fcb_set_attributes(uint8_t* name, uint8_t attr)
{
    name[8] = (name[8] & 0x7f) | ((attr & AM_RDO) ? 0x80 : 0);
    name[9] = (name[9] & 0x7f) | ((attr & AM_SYS) ? 0x80 : 0);
    name[10] = (name[10] & 0x7f) | ((attr & AM_ARC) ? 0 : 0x80);
}

uint8_t fcb_attributes(const uint8_t* name)
{
    uint8_t attr = 0;
    if (name[8] & 0x80)
        attr |= AM_RDO;
    if (name[9] & 0x80)
        attr |= AM_SYS;
    if (!(name[10] & 0x80))
        attr |= AM_ARC;
    return attr;
}

#if FEAT_DEBUG_BDOS
/** @brief Print the CP/M name and extension with attribute bits masked off.
 * @param fn Eleven name bytes in FCB format.
 */
static void print_name(const uint8_t* fn)
{
    /* i selects the current name byte. */
    for (uint8_t i = 0; i < 11; i++) {
        if (i == 8)
            putchar(' ');
        putchar(printable_char(fn[i] & 0x7f, ' '));
    }
}

void fcb_dump(const fcb_t* f)
{
    puts_P(PSTR("dr filename ext   cr ex s2   r0 r1 r2   rc s1"));
    printf_P(PSTR("%02x "), f->dr);
    print_name(f->fn);
    printf_P(PSTR("   %02x %02x %02x"), f->cr, f->ex, f->s2);
    printf_P(PSTR("   %02x %02x %02x"), f->r0, f->r1, f->r2);
    printf_P(PSTR("   %02x %02x\n"), f->rc, f->s1);
}

void fcb_dir_dump(const dir_t* d)
{
    puts_P(PSTR("uu filename ext   ex s2   rc s1   alloc"));
    printf_P(PSTR("%02x "), d->uu);
    print_name(d->fn);
    printf_P(PSTR("   %02x %02x"), d->ex, d->s2);
    printf_P(PSTR("   %02x %02x   "), d->rc, d->s1);
    /* i selects each allocation word to print. */
    for (uint8_t i = 0; i < 8; i++)
        printf_P(PSTR("%04x "), d->al[i]);
    putchar('\n');
}
#endif
