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
 * @file hardware.c commands for interacting with hardware
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "mcp23s17.h"
#include "rtc.h"
#include "avr_uart.h"

#include "harvard.h"
#include "strutil.h"

/**
 * Set the baud rate for the UART
 */
void cli_baud(int argc, char* argv[])
{
    (void)argc;
    uint32_t uart, baud;
    if (!parse_dec(argv[1], 1, &uart) || !parse_dec(argv[2], UINT32_MAX, &baud) || baud == 0) {
        printf_P(PSTR("invalid baud rate\n"));
        return;
    }
    uart_flush();
    if (!uart_init(uart, baud))
        printf_P(PSTR("invalid baud rate\n"));
}

#ifdef USE_RTC
/**
 * Display or set the date on the RTC
 */
void cli_date(int argc, char* argv[])
{
    struct tm date;
    if (argc < 8) {
        rtc_get_date(&date);
        printf_P(PSTR("The time is %d:%02d:%02d on %d/%d/%02d\n"), date.tm_hour, date.tm_min, date.tm_sec, date.tm_mon, date.tm_mday, date.tm_year);
        printf_P(PSTR("usage: date <yy mm dd wd hh mm ss>\n"));
        return;
    }

    uint32_t fields[7];
    static const uint8_t max_fields[7] PROGMEM = { 99, 12, 31, 7, 23, 59, 59 };
    for (uint8_t i = 0; i < 7; i++) {
        if (!parse_dec_err(argv[i + 1], pgm_read_byte(&max_fields[i]), &fields[i]))
            return;
    }
    date.tm_year = fields[0];
    date.tm_mon = fields[1];
    date.tm_mday = fields[2];
    date.tm_wday = fields[3];
    date.tm_hour = fields[4];
    date.tm_min = fields[5];
    date.tm_sec = fields[6];
    rtc_set_date(&date);
}
#endif

static bool parse_iox_args(char* argv[], uint8_t* addr, uint8_t* reg)
{
    uint32_t a, r;
    if (!parse_hex(argv[1], 7, &a) || a < 1) {
        printf_P(PSTR("invalid address. must be between 1 and 7\n"));
        return false;
    }
    if (!parse_hex_err(argv[2], 0x1F, &r))
        return false;
    *addr = a;
    *reg = r;
    return true;
}

void cli_ioxread(int argc, char* argv[])
{
    (void)argc;
    uint8_t addr, reg;
    if (!parse_iox_args(argv, &addr, &reg))
        return;
    uint8_t value = iox_read(addr, reg);
    printf_P(PSTR("Read %02x from io expander %x register %02x\n"), value, addr, reg);
}

void cli_ioxwrite(int argc, char* argv[])
{
    (void)argc;
    uint8_t addr, reg;
    uint32_t value;
    if (!parse_iox_args(argv, &addr, &reg) || !parse_hex_err(argv[3], UINT8_MAX, &value))
        return;
    iox_write(addr, reg, value);
}
