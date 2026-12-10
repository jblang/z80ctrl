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

#ifdef DS1306_RTC

#include <time.h>

#include "rtc.h"
#include "rtc_bcd.h"
#include "rtc_ds1306.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief Set slow phase-one SPI timing and select the RTC.
 */
void rtc_begin()
{
    spi_speed(SPI_SLOW);
    spi_phase(SPI_PHASE1);
    cs_activate(CS_RTC);
}

/** @brief Release the RTC and restore fast phase-zero SPI timing.
 */
void rtc_end()
{
    cs_activate(CS_IDLE);
    spi_phase(SPI_PHASE0);
    spi_speed(SPI_FAST);
}

void rtc_read_burst(uint8_t start, uint8_t end, uint8_t values[])
{
    rtc_begin();
    spi_exchange(start);
    /* reg counts consecutive DS1306 addresses in the transfer. */
    for (uint8_t reg = start; reg <= end; reg++)
        *values++ = spi_exchange(0);
    rtc_end();
}

void rtc_write_burst(uint8_t start, uint8_t end, uint8_t values[])
{
    rtc_begin();
    spi_exchange(start | RTC_WRITE);
    /* reg counts consecutive DS1306 addresses in the transfer. */
    for (uint8_t reg = start; reg <= end; reg++)
        spi_exchange(*values++);
    rtc_end();
}

uint8_t rtc_read(uint8_t reg)
{
    /* Byte read from the specified register. */
    uint8_t value;
    rtc_read_burst(reg, reg, &value);
    return value;
}

void rtc_write(uint8_t reg, uint8_t value)
{
    rtc_write_burst(reg, reg, &value);
}

/** @brief Calendar-field positions and hour mode bits for the DS1306 driver. */
static const rtc_reg_map_t ds1306_map = {
    .sec = RTC_SEC, .min = RTC_MIN, .hour = RTC_HOUR,
    .mday = RTC_DAY, .mon = RTC_MONTH, .wday = RTC_WEEKDAY, .year = RTC_YEAR,
    .bit_1224 = 1 << RTC_1224, .bit_ampm = 1 << RTC_AMPM, .sec_mask = 0xff
};

void rtc_get_date(struct tm* date)
{
    /* Raw calendar bytes staged for a burst transfer. */
    uint8_t data[7];
    rtc_read_burst(RTC_SEC, RTC_YEAR, data);
    rtc_unpack_tm(data, &ds1306_map, date);
}

void rtc_set_date(struct tm* date)
{
    /* Raw calendar bytes staged for a burst transfer. */
    uint8_t data[7];
    rtc_pack_tm(date, &ds1306_map, data);
    rtc_write_burst(RTC_SEC, RTC_YEAR, data);
}

uint8_t rtc_nvram_size(void)
{
    return RTC_RAM_SIZE;
}

uint8_t rtc_nvram_read(uint8_t idx)
{
    if (idx >= RTC_RAM_SIZE)
        return 0xff;
    return rtc_read(RTC_RAM_BASE + idx);
}

void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx >= RTC_RAM_SIZE)
        return;
    /* Current protection and control bits to preserve when clearing write protect. */
    uint8_t ctrl = rtc_read(RTC_CONTROL);
    if (ctrl & (1 << RTC_WP))
        rtc_write(RTC_CONTROL, ctrl & ~(1 << RTC_WP));
    rtc_write(RTC_RAM_BASE + idx, value);
}

#endif
