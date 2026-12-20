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

#include "../emulation/emulation_config.h"

#if FEAT_RTC_DS1306

#include "rtc.h"
#include "rtc_internal.h"
#include "rtc_ds1306.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief Set slow phase-one SPI timing and select the RTC.
 * @param command Address byte including the transfer direction.
 */
static void rtc_begin(uint8_t command)
{
    spi_speed(SPI_SLOW);
    spi_phase(SPI_PHASE1);
    cs_activate(CS_RTC);
    spi_exchange(command);
}

/** @brief Release the RTC and restore fast phase-zero SPI timing.
 */
static void rtc_end(void)
{
    cs_activate(CS_IDLE);
    spi_phase(SPI_PHASE0);
    spi_speed(SPI_FAST);
}

/** @brief Read one chip register.
 * @param reg Register address.
 * @return Register byte.
 */
static uint8_t rtc_read(uint8_t reg)
{
    rtc_begin(reg);
    uint8_t value = spi_exchange(0);
    rtc_end();
    return value;
}

/** @brief Write one chip register.
 * @param reg Register address.
 * @param value Register byte.
 */
static void rtc_write(uint8_t reg, uint8_t value)
{
    rtc_begin(reg | RTC_WRITE);
    spi_exchange(value);
    rtc_end();
}

void rtc_read_clock(uint8_t regs[RTC_CLOCK_BYTES])
{
    rtc_begin(RTC_SEC);
    for (uint8_t i = 0; i < RTC_CLOCK_BYTES; ++i)
        regs[i] = spi_exchange(0);
    rtc_end();
}

/** @brief Clear write protection when necessary.
 * @return Original control register for callers restoring protection.
 */
static uint8_t rtc_enable_writes(void)
{
    uint8_t control = rtc_read(RTC_CONTROL);
    if (control & (1 << RTC_WP))
        rtc_write(RTC_CONTROL, control & ~(1 << RTC_WP));
    return control;
}

void rtc_write_clock(const uint8_t regs[RTC_CLOCK_BYTES])
{
    uint8_t control = rtc_enable_writes();
    rtc_begin(RTC_SEC | RTC_WRITE);
    for (uint8_t i = 0; i < RTC_CLOCK_BYTES; ++i)
        spi_exchange(regs[i]);
    rtc_end();
    if (control & (1 << RTC_WP))
        rtc_write(RTC_CONTROL, control);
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
    rtc_enable_writes();
    rtc_write(RTC_RAM_BASE + idx, value);
}

#endif
