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
 * @ingroup peripherals
 * @brief DS1302+ RTC functions.
 */

#ifndef HARDWARE_RTC_DS1302_H
/** @brief Include guard for the DS1302 register definitions. */
#define HARDWARE_RTC_DS1302_H

#include <stdint.h>
#include <time.h>

/** @brief Direction bit ORed into a DS1302 command to read. */
#define RTC_READ 1

/** @brief Seconds register address. */
#define RTC_SEC 0x80
/** @brief Minutes register address. */
#define RTC_MIN 0x82
/** @brief Hour register address. */
#define RTC_HOUR 0x84
/** @brief Day-of-month register address. */
#define RTC_DAY 0x86
/** @brief Month register address. */
#define RTC_MONTH 0x88
/** @brief Day-of-week register address. */
#define RTC_WEEKDAY 0x8A
/** @brief Two-digit year register address. */
#define RTC_YEAR 0x8C
/** @brief Write-protection register command address. */
#define RTC_WPREG 0x8E
/** @brief Trickle charger configuration register address. */
#define RTC_CHARGE 0x90
/** @brief Clock-burst command address. */
#define RTC_CLKBURST 0xBE
/** @brief Bytes in a clock burst, including write protection. */
#define RTC_CLKSIZE 8

/** @brief Command address of NVRAM byte zero. */
#define RTC_RAMBASE 0xC0
/** @brief Number of DS1302 NVRAM bytes. */
#define RTC_RAMSIZE 31
/** @brief RAM-burst command address. */
#define RTC_RAMBURST 0xFE

/** @brief Clock halt bit number in the seconds register. */
#define RTC_CHBIT 7
/** @brief Write-protection bit number. */
#define RTC_WPBIT 7
/** @brief Hour mode bit number. */
#define RTC_1224 7
/** @brief PM indicator bit number in 12-hour mode. */
#define RTC_AMPM 5

/** @brief Legacy alias for the RTC select route. */
#define RTC_SEL AUX1_SEL
/** @brief Legacy alias for the RTC deselect route. */
#define RTC_DESEL AUX2_SEL

#endif