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

#include "../emulation/emulation_config.h"

#if FEAT_RTC_DS1302

#include <stdint.h>
#include <util/delay.h>

#include "rtc.h"
#include "rtc_internal.h"
#include "rtc_ds1302.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief Disable hardware SPI and select the RTC for a multiplexed transaction.
 * @param command Register or burst command byte, including direction.
 */
static void rtc_begin(uint8_t command)
{
    miso_multiplex_begin();
    cs_activate(CS_RTC);
    _delay_us(4);
    miso_multiplex_out(command);
}

/** @brief Release the RTC and return the pins to hardware SPI.
 */
static void rtc_end(void)
{
    cs_activate(CS_IDLE);
    miso_multiplex_end();
}

/** @brief Write one DS1302 register.
 * @param reg Write command address.
 * @param value Register byte.
 */
static void rtc_write(uint8_t reg, uint8_t value)
{
    rtc_begin(reg & ~RTC_READ);
    miso_multiplex_out(value);
    rtc_end();
}

void rtc_read_clock(uint8_t regs[RTC_CLOCK_BYTES])
{
    rtc_begin(RTC_CLKBURST | RTC_READ);
    for (uint8_t i = 0; i < RTC_CLOCK_BYTES; ++i)
        regs[i] = miso_multiplex_in();
    miso_multiplex_in(); /* Final burst byte holds write protection. */
    rtc_end();
}

void rtc_write_clock(const uint8_t regs[RTC_CLOCK_BYTES])
{
    rtc_write(RTC_WPREG, 0);
    rtc_begin(RTC_CLKBURST);
    for (uint8_t i = 0; i < RTC_CLOCK_BYTES; ++i)
        miso_multiplex_out(regs[i]);
    miso_multiplex_out(0); /* Leave write protection clear. */
    rtc_end();
}

uint8_t rtc_nvram_size(void)
{
    return RTC_RAMSIZE;
}

uint8_t rtc_nvram_read(uint8_t idx)
{
    if (idx >= RTC_RAMSIZE)
        return 0xff;
    rtc_begin((RTC_RAMBASE + (idx << 1)) | RTC_READ);
    uint8_t value = miso_multiplex_in();
    rtc_end();
    return value;
}

void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx >= RTC_RAMSIZE)
        return;
    rtc_write(RTC_WPREG, 0);
    rtc_write(RTC_RAMBASE + (idx << 1), value);
}

#endif
