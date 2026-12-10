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
 * idle and chip selects initialized. Calendar fields use a two-digit year,
 * month 1–12, and weekday 1–7 in struct tm.

 */
#ifndef HARDWARE_RTC_H
/** @brief Include guard for the selected real-time clock interface. */
#define HARDWARE_RTC_H
#include <stdint.h>
#include <time.h>

/** @brief Read multiple RTC bytes with a single chip select.
 * @param start DS1302 burst opcode or DS1306 first register.
 * @param end Byte count on DS1302 or inclusive last register on DS1306.
 * @param [out] values Destination with space for the selected byte count.
 */
void rtc_read_burst(uint8_t start, uint8_t end, uint8_t values[]);
/** @brief Write multiple RTC bytes with a single chip select.
 * @param start DS1302 burst opcode or DS1306 first register.
 * @param end Byte count on DS1302 or inclusive last register on DS1306.
 * @param values Source of the selected bytes.
 */
void rtc_write_burst(uint8_t start, uint8_t end, uint8_t values[]);

/** @brief Read one register from the selected RTC.
 * @param reg Backend-specific register number or command address.
 * @return Byte returned by the chip.
 */
uint8_t rtc_read(uint8_t reg);
/** @brief Write one register on the selected RTC.
 * @param reg Backend-specific register number or command address.
 * @param value Byte to send.
 */
void rtc_write(uint8_t reg, uint8_t value);

/** @brief Read the calendar and convert BCD fields to decimal.
 * @param [out] date Output for the supported calendar fields, including 24-hour time.
 */
void rtc_get_date(struct tm* date);
/** @brief Write the calendar in 24-hour mode.
 * @param date Valid decimal calendar fields. The backend encodes them for the chip.
 */
void rtc_set_date(struct tm* date);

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
#endif
