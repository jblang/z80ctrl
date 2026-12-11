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
    while (fatname[j] == '*' || fatname[j] == '.')
        j++;
    while (i < 11)
        if (fatname[j] == 0)
            fcbname[i++] = ' ';
        else if (fatname[j] == '*')
            fcbname[i++] = '?';
        else
            fcbname[i++] = toupper(fatname[j++] & 0x7f);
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

#if DEBUG_BDOS
/** @brief Print a printable CP/M filename and extension.
 * @param fn Eleven name bytes in FCB format.
 */
static void printfn(const uint8_t* fn)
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
    printf_P(PSTR("dr filename ext   cr ex s2   r0 r1 r2   rc s1\n"));
    printf_P(PSTR("%02x "), f->dr);
    printfn(f->fn);
    printf_P(PSTR("   %02x %02x %02x"), f->cr, f->ex, f->s2);
    printf_P(PSTR("   %02x %02x %02x"), f->r0, f->r1, f->r2);
    printf_P(PSTR("   %02x %02x\n"), f->rc, f->s1);
}
#endif

/** @brief Test the Gregorian leap-year rule.
 * @param y Calendar year.
 * @return True for a leap year.
 */
static bool leap_year(uint16_t y)
{
    return (y % 4 == 0) && ((y % 100 != 0) || (y % 400 == 0));
}

uint16_t fcb_cpm_days(uint16_t year, uint8_t month, uint8_t day)
{
    /* Days in each Gregorian month for a non-leap year. */
    static const uint8_t month_days[12] PROGMEM = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    if (year < 1978 || month < 1 || month > 12 || day < 1)
        return 0;

    /* Days allowed in the requested month after the leap-year adjustment. */
    uint8_t mdays = pgm_read_byte(&month_days[month - 1]);
    if (month == 2 && leap_year(year))
        mdays = 29;
    if (day > mdays)
        return 0;

    /* Days accumulated from complete years y and complete months m. */
    uint16_t days = 0;
    for (uint16_t y = 1978; y < year; y++)
        days += leap_year(y) ? 366 : 365;
    for (uint8_t m = 1; m < month; m++) {
        days += pgm_read_byte(&month_days[m - 1]);
        if (m == 2 && leap_year(year))
            days++;
    }
    return days + day;
}

void fcb_fat_to_cpm_stamp(uint16_t fdate, uint16_t ftime, cpm_stamp_t* stamp)
{
    memset(stamp, 0, sizeof *stamp);
    if (fdate == 0)
        return;

    /* Decoded FAT year, month and day. days is the validated CP/M day count. */
    uint16_t year = 1980 + ((fdate >> 9) & 0x7f);
    uint8_t month = (fdate >> 5) & 0x0f;
    uint8_t day = fdate & 0x1f;
    uint16_t days = fcb_cpm_days(year, month, day);
    if (days == 0)
        return;

    /* Hour and min decoded from FAT and validated before BCD conversion. */
    uint8_t hour = (ftime >> 11) & 0x1f;
    uint8_t min = (ftime >> 5) & 0x3f;
    stamp->days = days;
    stamp->hour = hour < 24 ? rtc_from_decimal(hour) : 0;
    stamp->min = min < 60 ? rtc_from_decimal(min) : 0;
}

#if DEBUG_BDOS
void fcb_dir_dump(const dir_t* d)
{
    printf_P(PSTR("uu filename ext   ex s2   rc s1   alloc\n"));
    printf_P(PSTR("%02x "), d->uu);
    printfn(d->fn);
    printf_P(PSTR("   %02x %02x"), d->ex, d->s2);
    printf_P(PSTR("   %02x %02x   "), d->rc, d->s1);
    /* i selects each allocation word to print. */
    for (uint8_t i = 0; i < 8; i++)
        printf_P(PSTR("%04x "), d->al[i]);
    putchar('\n');
}
#endif
