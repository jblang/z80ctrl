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
 * @brief z80ctrl selectors for the timer, UART routing and external expanders.
 */

#include <string.h>
#include "compiler.h"
#include "control.h"
#include "simh/acia.h"
#include "avr_atomic.h"
#include "iox.h"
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

uint8_t control_sel_read(void)
{
    return *(const volatile uint8_t*)&current_selector;
}

void control_sel_write(uint8_t data)
{
    current_selector = data;
}

NOINLINE uint8_t control_dat_read(void)
{
    if (current_selector >= IOX_GPIOSEL)
        return iox_gpio_read(current_selector);
    if (current_selector >= TIMER_HZ && current_selector <= TIMER_HIGH)
        return timer_read(current_selector);
    if (current_selector == UART_PAIRS)
        return acia_uart_pairs();
    return 0xff;
}

NOINLINE void control_dat_write(uint8_t data)
{
    if (current_selector >= IOX_GPIOSEL)
        iox_gpio_write(current_selector, data);
}

void control_reset(void)
{
    current_selector = IOX_GPIOSEL;
    iox_gpio_write(IOX_GPIOSEL, 1);
    memset(tick_high, 0, sizeof tick_high);
}
