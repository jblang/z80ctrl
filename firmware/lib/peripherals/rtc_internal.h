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
 * @brief Calendar burst interface between the shared RTC code and the selected chip.
 */
#ifndef RTC_INTERNAL_H
/** @brief Include guard for the RTC backend interface. */
#define RTC_INTERNAL_H

#include <stdint.h>

/** @brief Number of calendar registers, from seconds through year. */
#define RTC_CLOCK_BYTES 7

/** @brief Read the seven calendar registers under one chip select.
 * @param[out] regs Calendar bytes in chip order, including hardware flags.
 */
void rtc_read_clock(uint8_t regs[RTC_CLOCK_BYTES]);
/** @brief Write the seven calendar registers under one chip select.
 * @param regs Calendar in chip order, encoded for 24-hour operation.
 */
void rtc_write_clock(const uint8_t regs[RTC_CLOCK_BYTES]);

#endif
