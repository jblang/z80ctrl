/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @ingroup guest
 * @brief z80ctrl selector and data ports for the timer, RTC and external expanders.
 */

#include <string.h>
#include "ctrl_ports.h"
#include "dma.h"
#include "mcp23s17.h"
#ifdef USE_RTC
#include "rtc.h"
#endif

/** @brief Read-only z80ctrl selectors for polling the guest timer. */
enum {
    TIMER_HZ = 0x0b,     /**< Ticks per second. */
    TIMER_LOW = 0x0c,    /**< Reading the low byte captures the whole counter. */
    TIMER_HIGH = 0x0f    /**< Last of the three latched upper bytes. */
};

/** @brief The address 1 DDRA selector is active on reset. */
static uint8_t selector = 0x10;
/** @brief The three upper bytes latched by the last low-byte read. */
static uint8_t tick_high[3];

/** @brief Read the timer without touching the DMA mailbox.
 * @param reg Timer selector 0Bh–0Fh.
 * @return Frequency, fresh low byte or a previously captured upper byte.
 */
static uint8_t timer_read(uint8_t reg)
{
    if (reg == TIMER_HZ)
        return DMA_TMR_FREQ;
    if (reg == TIMER_LOW) {
        uint32_t ticks = dma_timer_ticks();
        tick_high[0] = ticks >> 8;
        tick_high[1] = ticks >> 16;
        tick_high[2] = ticks >> 24;
        return (uint8_t)ticks;
    }
    return tick_high[reg - TIMER_LOW - 1];
}

#ifdef USE_RTC
/** @brief z80ctrl selectors 00h–0Ah address the RTC. Fields 0–6 follow rtc_time_t. */
enum {
    RTC_CTL = 7,          /**< Read snapshot state, write a clock command. */
    RTC_CAPACITY = 8,     /**< Number of bytes of battery-backed RAM. */
    RTC_INDEX = 9,        /**< Zero-based RAM index. */
    RTC_DATA = 10         /**< Read or write the indexed byte. */
};

/** @brief Commands written to RTC_CTL. Reads return LIVE or HOLD. */
enum {
    RTC_LIVE = 0,  /**< Discard edits and resume live reads. */
    RTC_HOLD = 1,  /**< Take a fresh snapshot. */
    RTC_APPLY = 2  /**< Write valid edits and resume live reads. */
};

/** @brief One coherent BCD calendar, also used as scratch space for live reads. */
static rtc_time_t snapshot;
/** @brief Hold the clock snapshot for reads and edits until released. */
static bool held;
/** @brief Invalid until the guest selects an NVRAM byte. */
static uint8_t nv_index = 0xff;

/** @brief Check the complete calendar before exposing it or writing it to the RTC.
 * @return True for valid clock fields including a weekday.
 */
static bool snapshot_valid(void)
{
    return snapshot.weekday >= 1 && snapshot.weekday <= 7 && rtc_valid_time(&snapshot);
}

/** @brief Read a binary clock field, snapshot state or NVRAM byte.
 * @param reg Selector in the range 00h–0Ah.
 * @return Requested byte or FFh for unavailable data.
 */
static uint8_t clock_read(uint8_t reg)
{
    if (reg == RTC_CAPACITY)
        return rtc_nvram_size();
    if (reg == RTC_INDEX)
        return nv_index;
    if (reg == RTC_DATA)
        return rtc_nvram_read(nv_index);
    if (reg == RTC_CTL)
        return held ? RTC_HOLD : RTC_LIVE;

    if (!held)
        rtc_get(&snapshot);
    return snapshot_valid() ? rtc_to_decimal(((const uint8_t*)&snapshot)[reg]) : 0xff;
}

/** @brief Stage binary fields and commit them in a single validated RTC burst.
 * @param reg Selector in the range 00h–0Ah.
 * @param data Field value, clock command, index or NVRAM byte.
 */
static void clock_write(uint8_t reg, uint8_t data)
{
    if (reg == RTC_INDEX) {
        nv_index = data;
    } else if (reg == RTC_DATA) {
        rtc_nvram_write(nv_index, data);
    } else if (reg == RTC_CTL && data == RTC_HOLD) {
        rtc_get(&snapshot);
        held = true;
    } else if (!held) {
        return;
    } else if (reg == RTC_CTL) {
        if (data == RTC_APPLY && snapshot_valid())
            rtc_set(&snapshot);
        else if (data != RTC_LIVE)
            return;
        held = false;
    } else if (reg < sizeof snapshot) {
        // Preserve bad input as invalid BCD so commit cannot silently truncate it.
        ((uint8_t*)&snapshot)[reg] = data <= 99 ? rtc_from_decimal(data) : 0xff;
    }
}
#endif

uint8_t ctrl_sel_read(void)
{
    return selector;
}

void ctrl_sel_write(uint8_t data)
{
    iox_cancel();
    selector = data;
}

uint8_t ctrl_dat_read(void)
{
    if (selector > TIMER_HIGH)
        return iox_data_read(selector);
    if (selector >= TIMER_HZ)
        return timer_read(selector);
#ifdef USE_RTC
    return clock_read(selector);
#else
    return 0xff;
#endif
}

void ctrl_dat_write(uint8_t data)
{
    if (selector > TIMER_HIGH)
        iox_data_write(selector, data);
#ifdef USE_RTC
    else if (selector < TIMER_HZ)
        clock_write(selector, data);
#endif
}

void ctrl_ports_reset(void)
{
    iox_reset();
    selector = 0x10;
    memset(tick_high, 0, sizeof tick_high);
#ifdef USE_RTC
    held = false;
    nv_index = 0xff;
#endif
}
