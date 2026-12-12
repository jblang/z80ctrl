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
 * @brief Packed IOX selectors for the timer, RTC and external expanders.
 */

#include <string.h>
#include "channel.h"
#include "channel_iox.h"
#include "dma.h"
#include "mcp23s17.h"
#ifdef USE_RTC
#include "rtc.h"
#endif

/** @brief Read-only IOX selectors for polling the guest timer. */
enum {
    TIMER_HZ = 0x0b,     /**< Ticks per second. */
    TIMER_LOW = 0x0c,    /**< Reading the low byte captures the whole counter. */
    TIMER_HIGH = 0x0f    /**< Last of the three latched upper bytes. */
};

/** @brief Only the upper bytes need to survive the low-byte read, separately per channel. */
static uint8_t tick_high[CHANNEL_COUNT][3];

/** @brief Read the timer without touching the DMA mailbox.
 * @param idx Channel owning the snapshot.
 * @param reg Timer selector 0Bh–0Fh.
 * @return Frequency, fresh low byte or a previously captured upper byte.
 */
static uint8_t timer_read(uint8_t idx, uint8_t reg)
{
    if (reg == TIMER_HZ)
        return DMA_TMR_FREQ;
    if (reg == TIMER_LOW) {
        uint32_t ticks = dma_timer_ticks();
        tick_high[idx][0] = ticks >> 8;
        tick_high[idx][1] = ticks >> 16;
        tick_high[idx][2] = ticks >> 24;
        return (uint8_t)ticks;
    }
    return tick_high[idx][reg - TIMER_LOW - 1];
}

#ifdef USE_RTC
/** @brief IOX selectors 00h–0Ah address the RTC. Fields 0–6 follow rtc_time_t. */
enum {
    RTC_CTL = 7,          /**< Read snapshot state, write a clock command. */
    RTC_CAPACITY = 8,     /**< Number of bytes of battery-backed RAM. */
    RTC_INDEX = 9,        /**< Zero-based RAM index for this channel. */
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
/** @brief Channel holding a clock snapshot, FFh for live reads. */
static uint8_t snapshot_owner = 0xff;
/** @brief Independent NVRAM indices prevent a second channel redirecting a write. */
static uint8_t nv_index[CHANNEL_COUNT] = { 0xff, 0xff, 0xff, 0xff };

/** @brief Check the complete calendar before exposing it or writing it to the RTC.
 * @return True for valid clock fields including a weekday.
 */
static bool snapshot_valid(void)
{
    return snapshot.weekday >= 1 && snapshot.weekday <= 7 && rtc_valid_time(&snapshot);
}

/** @brief Read a binary clock field, snapshot state or NVRAM byte.
 * @param idx Channel index.
 * @param reg Selector in the range 00h–0Ah.
 * @return Requested byte or FFh for unavailable data.
 */
static uint8_t clock_read(uint8_t idx, uint8_t reg)
{
    if (reg == RTC_CAPACITY)
        return rtc_nvram_size();
    if (reg == RTC_INDEX)
        return nv_index[idx];
    if (reg == RTC_DATA)
        return rtc_nvram_read(nv_index[idx]);
    if (snapshot_owner != 0xff && snapshot_owner != idx)
        return 0xff;
    if (reg == RTC_CTL)
        return snapshot_owner == idx ? RTC_HOLD : RTC_LIVE;

    if (snapshot_owner == 0xff)
        rtc_get(&snapshot);
    return snapshot_valid() ? rtc_to_decimal(((const uint8_t*)&snapshot)[reg]) : 0xff;
}

/** @brief Stage binary fields and commit them in a single validated RTC burst.
 * @param idx Channel index.
 * @param reg Selector in the range 00h–0Ah.
 * @param data Field value, clock command, index or NVRAM byte.
 */
static void clock_write(uint8_t idx, uint8_t reg, uint8_t data)
{
    if (reg == RTC_INDEX) {
        nv_index[idx] = data;
    } else if (reg == RTC_DATA) {
        rtc_nvram_write(nv_index[idx], data);
    } else if (reg == RTC_CTL && data == RTC_HOLD) {
        if (snapshot_owner != 0xff && snapshot_owner != idx)
            return;
        rtc_get(&snapshot);
        snapshot_owner = idx;
    } else if (snapshot_owner != idx) {
        return;
    } else if (reg == RTC_CTL) {
        if (data == RTC_APPLY && snapshot_valid())
            rtc_set(&snapshot);
        else if (data != RTC_LIVE)
            return;
        snapshot_owner = 0xff;
    } else if (reg < sizeof snapshot) {
        // Preserve bad input as invalid BCD so commit cannot silently truncate it.
        ((uint8_t*)&snapshot)[reg] = data <= 99 ? rtc_from_decimal(data) : 0xff;
    }
}
#endif

uint8_t channel_iox_read(uint8_t idx, uint8_t reg)
{
    if (reg > TIMER_HIGH)
        return iox_data_read(idx, reg);
    if (reg >= TIMER_HZ)
        return timer_read(idx, reg);
#ifdef USE_RTC
    return clock_read(idx, reg);
#else
    return 0xff;
#endif
}

void channel_iox_write(uint8_t idx, uint8_t reg, uint8_t data)
{
    if (reg > TIMER_HIGH)
        iox_data_write(idx, reg, data);
#ifdef USE_RTC
    else if (reg < TIMER_HZ)
        clock_write(idx, reg, data);
#endif
}

void channel_iox_rebind(uint8_t idx)
{
    iox_cancel(idx);
    memset(tick_high[idx], 0, sizeof tick_high[idx]);
#ifdef USE_RTC
    if (snapshot_owner == idx)
        snapshot_owner = 0xff;
    nv_index[idx] = 0xff;
#endif
}

void channel_iox_reset(void)
{
    iox_reset();
    memset(tick_high, 0, sizeof tick_high);
#ifdef USE_RTC
    snapshot_owner = 0xff;
    memset(nv_index, 0xff, sizeof nv_index);
#endif
}
