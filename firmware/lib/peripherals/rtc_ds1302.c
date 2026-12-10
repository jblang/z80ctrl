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

#ifdef DS1302_RTC

#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <util/delay.h>

#include "rtc.h"
#include "rtc_bcd.h"
#include "rtc_ds1302.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief Disable hardware SPI and select the RTC for a multiplexed transaction.
 */
void rtc_begin()
{
    miso_multiplex_begin();
    cs_activate(CS_RTC);
    _delay_us(4);
}

/** @brief Release the RTC and return the pins to hardware SPI.
 */
void rtc_end()
{
    cs_activate(CS_IDLE);
    miso_multiplex_end();
}

/** @brief Shift a byte onto the bidirectional RTC data line.
 * @param value Byte sent least significant bit first.
 */
void rtc_byte_out(uint8_t value)
{
    miso_multiplex_out(value);
}

/** @brief Read a byte from the RTC data line.
 * @return Byte received least significant bit first.
 */
uint8_t rtc_byte_in()
{
    return miso_multiplex_in();
}

/** @brief Read a DS1302 burst using the bidirectional GPIO data line.
 * @param addr Burst command address before adding the read bit.
 * @param len Number of bytes to clock in.
 * @param[out] values Destination for len bytes.
 */
void rtc_read_burst(uint8_t addr, uint8_t len, uint8_t* values)
{
    rtc_begin();
    rtc_byte_out(addr | RTC_READ);
    /* i counts the bytes exchanged in this DS1302 burst. */
    for (uint8_t i = 0; i < len; i++)
        *values++ = rtc_byte_in();
    rtc_end();
}

/** @brief Write a DS1302 burst using the bidirectional GPIO data line.
 * @param addr Burst command address before clearing the read bit.
 * @param len Number of bytes to clock out.
 * @param values Source of len bytes.
 */
void rtc_write_burst(uint8_t addr, uint8_t len, uint8_t* values)
{
    rtc_begin();
    rtc_byte_out(addr & ~RTC_READ);
    /* i counts the bytes exchanged in this DS1302 burst. */
    for (uint8_t i = 0; i < len; i++)
        rtc_byte_out(*values++);
    rtc_end();
}

uint8_t rtc_read(uint8_t reg)
{
    /* Byte read from the specified register. */
    uint8_t value;
    rtc_begin();
    rtc_byte_out(reg | RTC_READ);
    value = rtc_byte_in();
    rtc_end();
    return value;
}

void rtc_write(uint8_t reg, uint8_t value)
{
    rtc_begin();
    rtc_byte_out(reg & ~RTC_READ);
    rtc_byte_out(value);
    rtc_end();
}

/** @brief Calendar-field positions and hour mode bits for the DS1302 driver. */
static const rtc_reg_map_t ds1302_map = {
    .sec = 0, .min = 1, .hour = 2, .mday = 3, .mon = 4, .wday = 5, .year = 6,
    .bit_1224 = 1 << RTC_1224, .bit_ampm = 1 << RTC_AMPM, .sec_mask = 0x7f
};

void rtc_get_date(struct tm* date)
{
    /* Raw calendar bytes staged for a burst transfer. */
    uint8_t data[RTC_CLKSIZE];
    rtc_read_burst(RTC_CLKBURST, RTC_CLKSIZE, data);
    rtc_unpack_tm(data, &ds1302_map, date);
}

void rtc_set_date(struct tm* date)
{
    /* Raw calendar bytes staged for a burst transfer. */
    uint8_t data[RTC_CLKSIZE];
    rtc_pack_tm(date, &ds1302_map, data);
    data[7] = 0; // Keep write protection off after setting the clock.
    rtc_write(RTC_WPREG, 0);
    rtc_write_burst(RTC_CLKBURST, RTC_CLKSIZE, data);
}

uint8_t rtc_nvram_size(void)
{
    return RTC_RAMSIZE;
}

uint8_t rtc_nvram_read(uint8_t idx)
{
    if (idx >= RTC_RAMSIZE)
        return 0xff;
    return rtc_read(RTC_RAMBASE + (idx << 1));
}

void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx >= RTC_RAMSIZE)
        return;
    rtc_write(RTC_WPREG, 0);
    rtc_write(RTC_RAMBASE + (idx << 1), value);
}

#endif
