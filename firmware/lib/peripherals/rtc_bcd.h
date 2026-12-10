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
 * @brief Shared BCD/tm conversion helpers for RTC drivers.
 */

#ifndef PERIPHERALS_RTC_BCD_H
/** @brief Include guard for RTC calendar packing helpers. */
#define PERIPHERALS_RTC_BCD_H

#include <stdint.h>
#include <time.h>

/** @brief Mapping from hardware clock layout to decoded calendar fields. */
typedef struct {
    uint8_t sec; /**< Index of the seconds byte. */
    uint8_t min; /**< Index of the minutes byte. */
    uint8_t hour; /**< Index of the hours byte. */
    uint8_t mday; /**< Index of the day of the month. */
    uint8_t mon; /**< Index of the month byte. */
    uint8_t wday; /**< Index of the weekday byte. */
    uint8_t year; /**< Index of the two-digit year. */
    uint8_t bit_1224; /**< Mask selecting the chip's 12-hour display mode. */
    uint8_t bit_ampm; /**< Mask selecting PM in 12-hour mode. */
    uint8_t sec_mask; /**< Mask for the seconds value bits in the source byte. */
} rtc_reg_map_t;

/** @brief Convert a packed two-digit decimal field to binary.
 * @param value Packed BCD byte.
 * @return Decimal value obtained from the two nibbles.
 */
static inline uint8_t rtc_from_bcd(uint8_t value)
{
    return ((value >> 4) * 10) + (value & 0x0f);
}

/** @brief Encode a decimal value in two BCD nibbles.
 * @param value Decimal value from 0 to 99.
 * @return Packed BCD value.
 */
static inline uint8_t rtc_to_bcd(uint8_t value)
{
    return (uint8_t)(((value / 10u) << 4) | (value % 10u));
}

/** @brief Decode RTC fields and translate the hour to 24-hour form.
 * @param data Raw RTC register bytes.
 * @param map Indices and format bits for the chip.
 * @param [out] date Decoded calendar fields.
 */
static inline void rtc_unpack_tm(const uint8_t* data, const rtc_reg_map_t* map, struct tm* date)
{
    date->tm_year = rtc_from_bcd(data[map->year]);
    date->tm_mon = rtc_from_bcd(data[map->mon]);
    date->tm_mday = rtc_from_bcd(data[map->mday]);
    date->tm_wday = data[map->wday];
    /* Raw hour register with mode, time and AM/PM bits. */
    uint8_t hr = data[map->hour];
    if (hr & map->bit_1224) {
        date->tm_hour = rtc_from_bcd(hr & 0x1f);
        if (hr & map->bit_ampm)
            date->tm_hour += 12;
    } else {
        date->tm_hour = rtc_from_bcd(hr);
    }
    date->tm_min = rtc_from_bcd(data[map->min]);
    date->tm_sec = rtc_from_bcd(data[map->sec] & map->sec_mask);
}

/** @brief Encode the chip's calendar fields in 24-hour form.
 * @param date Decimal calendar fields in their RTC ranges.
 * @param map Indices for the chip layout.
 * @param [out] data Destination for each mapped register byte.
 */
static inline void rtc_pack_tm(const struct tm* date, const rtc_reg_map_t* map, uint8_t* data)
{
    data[map->year] = rtc_to_bcd(date->tm_year);
    data[map->mon] = rtc_to_bcd(date->tm_mon);
    data[map->mday] = rtc_to_bcd(date->tm_mday);
    data[map->wday] = date->tm_wday;
    data[map->hour] = rtc_to_bcd(date->tm_hour);
    data[map->min] = rtc_to_bcd(date->tm_min);
    data[map->sec] = rtc_to_bcd(date->tm_sec);
}

#endif
