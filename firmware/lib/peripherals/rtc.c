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
 * @brief Calendar conversion, validation and read/write operations for both RTCs.
 */
#include "../emulation/emulation_config.h"
#include "rtc.h"
#include "rtc_internal.h"

uint8_t rtc_to_decimal(uint8_t value)
{
    return ((value >> 4) * 10) + (value & 0x0f);
}

uint8_t rtc_from_decimal(uint8_t value)
{
    return (uint8_t)(((value / 10u) << 4) | (value % 10u));
}

/** @brief Check the digits of a packed BCD field against a BCD upper bound.
 * @param value Packed field to check.
 * @param maximum Valid packed BCD limit, inclusive.
 * @return True for a decimal field within range.
 */
static bool rtc_field_in_range(uint8_t value, uint8_t maximum)
{
    return value <= maximum && (value & 0xf) <= 9;
}

bool rtc_valid_time(const rtc_time_t* time)
{
    if (!rtc_field_in_range(time->year, 0x99) || !time->month ||
        !rtc_field_in_range(time->month, 0x12) || !time->day ||
        !rtc_field_in_range(time->day, 0x31) || !rtc_field_in_range(time->hour, 0x23) ||
        !rtc_field_in_range(time->minute, 0x59) || !rtc_field_in_range(time->second, 0x59))
        return false;
    if (time->month == 2)
        return time->day <= 0x28 || (time->day == 0x29 && !(rtc_to_decimal(time->year) & 3));
    return time->day <= 0x30 || (time->month != 4 && time->month != 6 &&
        time->month != 9 && time->month != 0x11);
}

#if FEAT_RTC_DS1302 || FEAT_RTC_DS1306
#if FEAT_RTC_DS1302
#include "rtc_ds1302.h"
#else
#include "rtc_ds1306.h"
#endif

/** @brief Convert a register address to its byte offset in a clock burst.
 * DS1302 command addresses advance by two. DS1306 register addresses advance by one.
 */
#define CLOCK_OFFSET(reg) (((reg) - RTC_SEC) / (RTC_MIN - RTC_SEC))

/** @brief Decode the chip's hour register.
 * @param raw Hour register including mode and PM bits.
 * @return Normalized BCD hour, or FFh for an invalid 12-hour reading.
 */
static uint8_t rtc_decode_hour(uint8_t raw)
{
    if (!(raw & (1 << RTC_1224)))
        return raw & 0x3f;
    uint8_t hour = raw & 0x1f;
    if (!hour || !rtc_field_in_range(hour, 0x12))
        return 0xff;
    if (hour == 0x12)
        hour = 0;
    if (raw & (1 << RTC_AMPM)) {
        /* Adding twelve in BCD carries at 08 and 09. */
        hour += hour == 8 || hour == 9 ? 0x18 : 0x12;
    }
    return hour;
}

void rtc_get(rtc_time_t* time)
{
    uint8_t regs[RTC_CLOCK_BYTES];
    rtc_read_clock(regs);
    *time = (rtc_time_t){
        .year = regs[CLOCK_OFFSET(RTC_YEAR)],
        .month = regs[CLOCK_OFFSET(RTC_MONTH)] & 0x1f,
        .day = regs[CLOCK_OFFSET(RTC_DAY)] & 0x3f,
        .hour = rtc_decode_hour(regs[CLOCK_OFFSET(RTC_HOUR)]),
        .minute = regs[CLOCK_OFFSET(RTC_MIN)] & 0x7f,
        .second = regs[CLOCK_OFFSET(RTC_SEC)] & 0x7f,
        .weekday = regs[CLOCK_OFFSET(RTC_WEEKDAY)] & 7,
    };
}

void rtc_set(const rtc_time_t* time)
{
    const uint8_t regs[RTC_CLOCK_BYTES] = {
        [CLOCK_OFFSET(RTC_YEAR)] = time->year,
        [CLOCK_OFFSET(RTC_MONTH)] = time->month,
        [CLOCK_OFFSET(RTC_DAY)] = time->day,
        [CLOCK_OFFSET(RTC_HOUR)] = time->hour,
        [CLOCK_OFFSET(RTC_MIN)] = time->minute,
        [CLOCK_OFFSET(RTC_SEC)] = time->second,
        [CLOCK_OFFSET(RTC_WEEKDAY)] = time->weekday,
    };
    rtc_write_clock(regs);
}
#endif
