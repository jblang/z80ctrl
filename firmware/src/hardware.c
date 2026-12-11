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
 * @brief Monitor commands for buses, expansion I/O, RTC, and optional flash.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "mcp23s17.h"
#include "rtc.h"
#include "avr_uart.h"

#include "harvard.h"
#include "strutil.h"

void cli_baud(int argc, char* argv[])
{
    (void)argc;
    uint32_t uart, baud; /* Physical UART index and requested bits per second. */
    if (!parse_dec(argv[1], 1, &uart) || !parse_dec(argv[2], UINT32_MAX, &baud) || baud == 0) {
        printf_P(PSTR("invalid baud rate\n"));
        return;
    }
    uart_flush();
    if (!uart_init(uart, baud))
        printf_P(PSTR("invalid baud rate\n"));
}

#ifdef USE_RTC
/** @brief Pack the decimal digits of a monitor argument into an RTC field.
 * @param text Token containing decimal digits with an optional leading plus.
 * @return Packed BCD, or 0xff for an invalid argument.
 */
static uint8_t parse_date_field(const char* text)
{
    if (*text == '+')
        ++text;
    uint8_t value = 0;
    do {
        uint8_t digit = *text++ - '0';
        if (digit > 9 || value > 9)
            return 0xff;
        value = (value << 4) | digit;
    } while (*text);
    return value;
}

void cli_date(int argc, char* argv[])
{
    rtc_time_t date;
    if (argc < 8) {
        rtc_get(&date);
        /* Hex formatting prints the two decimal nibbles directly. */
        printf_P(PSTR("The time is %x:%02x:%02x on %x/%x/%02x\n"),
                 date.hour, date.minute, date.second, date.month, date.day, date.year);
        printf_P(PSTR("usage: date <yy mm dd wd hh mm ss>\n"));
        return;
    }

    /* The monitor takes weekday before the time of day. */
    uint8_t fields[7];
    for (uint8_t i = 0; i < sizeof fields; ++i)
        fields[i] = parse_date_field(argv[i + 1]);
    date = (rtc_time_t){
        .year = fields[0], .month = fields[1], .day = fields[2], .weekday = fields[3],
        .hour = fields[4], .minute = fields[5], .second = fields[6]
    };
    if (date.weekday < 1 || date.weekday > 7 || !rtc_valid_time(&date)) {
        printf_P(PSTR("invalid argument\n"));
        return;
    }
    rtc_set(&date);
}
#endif

/** Validate the shared expander arguments for register reads and writes.
 * @param argv Command vector with hexadecimal address and register operands.
 * @param[out] addr Expander chip address, 1 through 7.
 * @param[out] reg Register number, 00h through 1Fh.
 * @return Whether both operands parsed. Outputs are assigned together on success.
 */
static bool parse_iox_args(char* argv[], uint8_t* addr, uint8_t* reg)
{
    uint32_t a, r; /* Parsed chip address and register before narrowing. */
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
    uint8_t addr, reg; /* Expander and register selected for reading. */
    if (!parse_iox_args(argv, &addr, &reg))
        return;
    uint8_t value = iox_read(addr, reg); /* Byte returned by the expander. */
    printf_P(PSTR("Read %02x from io expander %x register %02x\n"), value, addr, reg);
}

void cli_ioxwrite(int argc, char* argv[])
{
    (void)argc;
    uint8_t addr, reg; /* Expander and register selected for writing. */
    uint32_t value;    /* Parsed register byte, checked before narrowing. */
    if (!parse_iox_args(argv, &addr, &reg) || !parse_hex_err(argv[3], UINT8_MAX, &value))
        return;
    iox_write(addr, reg, value);
}
