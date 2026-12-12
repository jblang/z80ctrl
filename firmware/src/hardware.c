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

/** @brief Parse a GPIO selector, excluding SPI functions.
 * @param arg Hexadecimal selector argument.
 * @param[out] selector Packed address and GPIO offset.
 * @return True for a valid selector.
 */
static bool parse_iox_selector(const char* arg, uint8_t* selector)
{
    uint32_t value;
    if (!parse_hex(arg, UINT8_MAX, &value) || !iox_selector_valid(value, IOX_PUEB)) {
        printf_P(PSTR("invalid IOX GPIO selector\n"));
        return false;
    }
    *selector = value;
    return true;
}

void cli_ioxread(int argc, char* argv[])
{
    (void)argc;
    uint8_t selector;
    if (parse_iox_selector(argv[1], &selector))
        printf_P(PSTR("IOX %02x = %02x\n"), selector, iox_data_read(2, selector));
}

void cli_ioxwrite(int argc, char* argv[])
{
    (void)argc;
    uint8_t selector;
    uint32_t value;
    if (parse_iox_selector(argv[1], &selector) && parse_hex_err(argv[2], UINT8_MAX, &value))
        iox_data_write(2, selector, value);
}
