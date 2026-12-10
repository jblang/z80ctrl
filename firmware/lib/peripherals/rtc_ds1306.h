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
 * @brief DS1306+ RTC functions.
 */

#ifndef HARDWARE_RTC_DS1306_H
/** @brief Include guard for the DS1306 register definitions. */
#define HARDWARE_RTC_DS1306_H

#include <stdint.h>
#include <time.h>

/** @brief Direction bit ORed into a register address to write. */
#define RTC_WRITE 0x80

/** @brief Seconds register address. */
#define RTC_SEC 0x0
/** @brief Minutes register address. */
#define RTC_MIN 0x1
/** @brief Hour register address. */
#define RTC_HOUR 0x2
/** @brief Day-of-week register address. */
#define RTC_WEEKDAY 0x3
/** @brief Day-of-month register address. */
#define RTC_DAY 0x4
/** @brief Month register address. */
#define RTC_MONTH 0x5
/** @brief Two-digit year register address. */
#define RTC_YEAR 0x6
/** @brief Start address of alarm zero. */
#define RTC_ALARM0 0x7
/** @brief Start address of alarm one. */
#define RTC_ALARM1 0xB
/** @brief RTC control register address. */
#define RTC_CONTROL 0xF
/** @brief RTC interrupt status register address. */
#define RTC_STATUS 0x10
/** @brief Trickle charger configuration register address. */
#define RTC_CHARGE 0x11

/** @brief Address of NVRAM byte zero. */
#define RTC_RAM_BASE 0x20
/** @brief Number of DS1306 NVRAM bytes. */
#define RTC_RAM_SIZE 96

/** @brief Alarm zero interrupt-enable bit number. */
#define RTC_AIE0 0
/** @brief Alarm one interrupt-enable bit number. */
#define RTC_AIE1 1
/** @brief 1 Hz output enable bit number. */
#define RTC_HZ 2
/** @brief Control register write-protection bit number. */
#define RTC_WP 6

/** @brief Alarm zero interrupt flag bit number. */
#define RTC_IRQF0 0
/** @brief Alarm one interrupt flag bit number. */
#define RTC_IRQF1 1

/** @brief Hour mode bit number. */
#define RTC_1224 6
/** @brief PM indicator bit number in 12-hour mode. */
#define RTC_AMPM 5

/** @brief Legacy alias for the RTC select route. */
#define RTC_SEL AUX1_SEL
/** @brief Legacy alias for the RTC deselect route. */
#define RTC_DESEL AUX2_SEL

#endif