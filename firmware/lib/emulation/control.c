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
 * @brief z80ctrl selectors for the timer, UART routing, RTC and external expanders.
 */

#include <string.h>
#include "compiler.h"
#include "emulation_config.h"
#include "control.h"
#include "acia.h"
#include "avr_atomic.h"
#include "harvard.h"
#include "mcp23s17.h"
#if FEAT_RTC
#include "rtc.h"
#endif

/** @brief Read-only selectors for timer polling and physical UART routing. */
enum {
    TIMER_HZ = 0x10,     /**< Ticks per second. */
    TIMER_LOW = 0x11,    /**< Reading the low byte captures the whole counter. */
    TIMER_HIGH = 0x14,   /**< Last of the three latched upper bytes. */
    UART_PAIRS = 0x15    /**< Bidirectional ACIA0/UART0 and ACIA1/UART1 routes. */
};

/** @brief Last selector written, including invalid selections. */
static uint8_t current_selector = IOX_GPIOSEL;
/** @brief The three upper bytes latched by the last low-byte read. */
static uint8_t tick_high[3];
/** @brief Free-running 50 Hz counter exposed by the selector ports. */
static volatile uint32_t ticks;
/** @brief Divide the 100 Hz timer callback frequency by two. */
static uint8_t tick_phase;

void control_timer_tick_100hz(void)
{
    tick_phase ^= 1;
    if (!tick_phase)
        ticks++;
}

/** @brief Read the timer without touching the DMA mailbox.
 * @param reg Timer selector 10h–14h.
 * @return Frequency, fresh low byte or a previously captured upper byte.
 */
static uint8_t timer_read(uint8_t reg)
{
    if (reg == TIMER_HZ)
        return 50;
    if (reg == TIMER_LOW) {
        uint32_t snapshot;
        AVR_ATOMIC_BLOCK {
            snapshot = ticks;
        }
        tick_high[0] = snapshot >> 8;
        tick_high[1] = snapshot >> 16;
        tick_high[2] = snapshot >> 24;
        return (uint8_t)snapshot;
    }
    return tick_high[reg - TIMER_LOW - 1];
}

#if FEAT_RTC
/** @brief RTC port selectors. Seconds through year in binary. */
enum {
    CLOCK_SECOND = 0,     /**< Read first to latch, write last to commit. */
    CLOCK_DAY = 3,        /**< Day of month, starting at one. */
    CLOCK_MONTH = 4,      /**< Month, starting at one. */
    CLOCK_YEAR = 5,       /**< Last field in the reversed sequence. */
    CLOCK_WEEKDAY = 6,    /**< Weekday follows the year. */
    RTC_CAPACITY = 8,     /**< Number of bytes of battery-backed RAM. */
    RTC_INDEX = 9,        /**< Zero-based RAM index. */
    RTC_DATA = 10         /**< Read or write the indexed byte. */
};

/** @brief The read latch and pending writes share one BCD calendar. */
static rtc_time_t snapshot;
/** @brief Current use of the calendar buffer. */
enum {
    CLOCK_IDLE,    /**< No pending reads or writes. */
    CLOCK_READING, /**< Seconds latched the remaining fields. */
    CLOCK_WRITING  /**< Waiting for seconds to commit the pending fields. */
};
/** @brief State of the shared calendar buffer. */
static uint8_t clock_mode;
/** @brief Invalid until the guest selects an NVRAM byte. */
static uint8_t nv_index = 0xff;

/** @brief Check the complete calendar before exposing it or writing it to the RTC.
 * @return True for valid clock fields including a weekday.
 */
static bool snapshot_valid(void)
{
    return snapshot.weekday >= 1 && snapshot.weekday <= 7 && rtc_valid_time(&snapshot);
}

/** @brief Map a binary port selector to the corresponding BCD calendar byte.
 * @param reg Calendar selector 00h–06h.
 * @return Address of the field in the snapshot.
 */
static uint8_t* clock_field(uint8_t reg)
{
    return &((uint8_t*)&snapshot)[reg == CLOCK_WEEKDAY ? reg : CLOCK_YEAR - reg];
}

/** @brief Read a binary clock field or NVRAM byte.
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
    if (reg > CLOCK_WEEKDAY)
        return 0xff;

    if (reg == CLOCK_SECOND || clock_mode != CLOCK_READING) {
        rtc_get(&snapshot);
        clock_mode = reg == CLOCK_SECOND ? CLOCK_READING : CLOCK_IDLE;
    }
    return snapshot_valid() ? rtc_to_decimal(*clock_field(reg)) : 0xff;
}

/** @brief Stage binary fields and commit them in a single validated RTC burst.
 * @param reg Selector in the range 00h–0Ah.
 * @param data Field value, index or NVRAM byte.
 */
static void clock_write(uint8_t reg, uint8_t data)
{
    if (reg == RTC_INDEX) {
        nv_index = data;
    } else if (reg == RTC_DATA) {
        rtc_nvram_write(nv_index, data);
    } else if (reg <= CLOCK_WEEKDAY) {
        static const uint8_t maximum[] PROGMEM = { 59, 59, 23, 31, 12, 99, 7 };
        if (data > pgm_read_byte(&maximum[reg]) ||
            (!data && (reg == CLOCK_DAY || reg == CLOCK_MONTH || reg == CLOCK_WEEKDAY)))
            return;

        // Preserve unspecified fields from the start of this write sequence.
        if (clock_mode != CLOCK_WRITING)
            rtc_get(&snapshot);
        *clock_field(reg) = rtc_from_decimal(data);
        clock_mode = CLOCK_WRITING;
        if (reg == CLOCK_SECOND) {
            // Check month length and leap years only after all fields are staged.
            if (snapshot_valid())
                rtc_set(&snapshot);
            clock_mode = CLOCK_IDLE;
        }
    }
}
#endif

/** @brief GPIO chip address, including invalid selections. */
static uint8_t gpio_chip = 1;

uint8_t iox_reserved_pins(uint8_t chip)
{
#ifdef IOX_SPI_MASKS
    static const uint8_t masks[] PROGMEM = { IOX_SPI_MASKS };
    _Static_assert(sizeof masks == 7, "supply one IOX SPI mask per address");
    return pgm_read_byte(&masks[chip - 1]) & 0xf0;
#else
    (void)chip;
    return 0;
#endif
}

void iox_init(void)
{
    iox_init_chips(iox_reserved_pins);
}

/** @brief Translate the six validated GPIO selectors to register pairs.
 * @param selector IOX_DDRA through IOX_PUEB.
 * @return BANK=0 register number.
 */
static uint8_t gpio_reg(uint8_t selector)
{
    uint8_t base = selector <= IOX_DDRB ? IODIRA : selector <= IOX_GPIOB ? GPIOA : GPPUA;
    return base + ((selector - IOX_DDRA) & 1);
}

uint8_t iox_gpio_read(uint8_t selector)
{
    if (selector == IOX_GPIOSEL)
        return gpio_chip;
    if (!iox_gpio_valid(selector) || gpio_chip == 0 || gpio_chip > 7)
        return 0xff;

    uint8_t reg = gpio_reg(selector);
    uint8_t data = iox_read(gpio_chip, reg);
    return reg <= IODIRB ? ~data : data;
}

void iox_gpio_write(uint8_t selector, uint8_t data)
{
    if (selector == IOX_GPIOSEL) {
        gpio_chip = data;
        return;
    }
    if (!iox_gpio_valid(selector) || gpio_chip == 0 || gpio_chip > 7)
        return;

    uint8_t reg = gpio_reg(selector);
    if (reg <= IODIRB)
        data = ~data;
    if (reg & 1) {
        uint8_t pins = iox_reserved_pins(gpio_chip);
        data = reg == GPIOB ? data | pins : data & ~pins;
    }
    iox_write(gpio_chip, reg, data);
}

uint8_t ctrl_sel_read(void)
{
    return *(const volatile uint8_t*)&current_selector;
}

void ctrl_sel_write(uint8_t data)
{
    current_selector = data;
}

NOINLINE uint8_t ctrl_dat_read(void)
{
    if (current_selector >= IOX_GPIOSEL)
        return iox_gpio_read(current_selector);
    if (current_selector >= TIMER_HZ && current_selector <= TIMER_HIGH)
        return timer_read(current_selector);
    if (current_selector == UART_PAIRS)
        return acia_uart_pairs();
#if FEAT_RTC
    if (current_selector <= RTC_DATA)
        return clock_read(current_selector);
#endif
    return 0xff;
}

NOINLINE void ctrl_dat_write(uint8_t data)
{
    if (current_selector >= IOX_GPIOSEL)
        iox_gpio_write(current_selector, data);
#if FEAT_RTC
    else if (current_selector <= RTC_DATA)
        clock_write(current_selector, data);
#endif
}

void ctrl_reset(void)
{
    current_selector = IOX_GPIOSEL;
    gpio_chip = 1;
    memset(tick_high, 0, sizeof tick_high);
#if FEAT_RTC
    clock_mode = CLOCK_IDLE;
    nv_index = 0xff;
#endif
}
