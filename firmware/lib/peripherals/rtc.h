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
 * @brief Clock and nonvolatile RAM interface shared by the RTC backends.
 *
 * The selected backend owns SPI for each transaction. Call with the bus
 * idle and chip selects initialized. Packed BCD fields use a two-digit year,
 * month 1–12, and weekday 1–7.
 */
#ifndef HARDWARE_RTC_H
/** @brief Include guard for the selected real-time clock interface. */
#define HARDWARE_RTC_H
#include <stdint.h>
#include <stdbool.h>

/** @brief RTC fields in guest order, with a two-digit year and 24-hour time. */
typedef struct {
    uint8_t year;    /**< Year within 2000–2099. */
    uint8_t month;   /**< Month from 01 to 12. */
    uint8_t day;     /**< Day of the month. */
    uint8_t hour;    /**< Hour from 00 to 23. */
    uint8_t minute;  /**< Minute from 00 to 59. */
    uint8_t second;  /**< Second from 00 to 59. */
    uint8_t weekday; /**< Weekday from 1 to 7. */
} rtc_time_t;
_Static_assert(sizeof(rtc_time_t) == 7, "RTC clock layout");

/** @brief Read normalized BCD fields in one burst.
 * @param[out] time Calendar in guest field order.
 */
void rtc_get(rtc_time_t* time);
/** @brief Write a packed-BCD calendar in 24-hour mode.
 * @param time Calendar to write to the chip.
 */
void rtc_set(const rtc_time_t* time);

/** @brief Report capacity of the selected RTC's byte-addressable NVRAM.
 * @return Capacity in bytes, 31 for DS1302 or 96 for DS1306.
 */
uint8_t rtc_nvram_size(void);
/** @brief Read one RTC NVRAM byte.
 * @param idx Zero-based index below rtc_nvram_size().
 * @return Stored byte, or FFh for an out-of-range index.
 */
uint8_t rtc_nvram_read(uint8_t idx);
/** @brief Write one RTC NVRAM byte, clearing chip write protection as needed.
 * @param idx Zero-based index below rtc_nvram_size(). Out-of-range indices are ignored.
 * @param value Byte to store.
 */
void rtc_nvram_write(uint8_t idx, uint8_t value);
/** @brief Convert a packed two-digit decimal field to binary.
 * @param value Packed BCD byte.
 * @return Decimal value obtained from the two nibbles.
 */
uint8_t rtc_to_decimal(uint8_t value);

/** @brief Encode a decimal value in two BCD nibbles.
 * @param value Decimal value from 0 to 99.
 * @return Packed BCD value.
 */
uint8_t rtc_from_decimal(uint8_t value);

/** @brief Validate packed fields for the RTC's 2000–2099 calendar. Weekday is optional.
 * @param time Normalized clock fields.
 * @return True for a valid date and time of day.
 */
bool rtc_valid_time(const rtc_time_t* time);
#endif
