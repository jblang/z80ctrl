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
 * @brief Selector and data registers of the z80ctrl block. DMA uses dma.h.
 */

#ifndef EMULATION_CONTROL_H
/** @brief Include guard for the z80ctrl ports. */
#define EMULATION_CONTROL_H
#include <stdbool.h>
#include <stdint.h>

/** @brief Read back the current selector.
 * @return Last selector written, including invalid selectors.
 */
uint8_t ctrl_sel_read(void);
/** @brief Select a function.
 * @param data Register selector.
 */
void ctrl_sel_write(uint8_t data);
/** @brief Read a byte from the selected function.
 * @return Selected byte or FFh if unavailable.
 */
uint8_t ctrl_dat_read(void);
/** @brief Write a byte to the selected function.
 * @param data Byte from the guest.
 */
void ctrl_dat_write(uint8_t data);
/** @brief Reset the guest selector and GPIO chip and discard pending snapshots. */
void ctrl_reset(void);

/** Advance the byte-port timer on every second 100 Hz callback. */
void control_timer_tick_100hz(void);

/** @brief Initialize the expanders with the configured SPI header pins held high. */
void iox_init(void);

/** @brief Fixed z80ctrl selectors for the selected external GPIO chip. */
enum {
    IOX_GPIOSEL = 0x20, /**< Read or select external chip 1–7. */
    IOX_DDRA = 0x21,    /**< Port A direction, one for output. */
    IOX_DDRB = 0x22,    /**< Port B direction, one for output. */
    IOX_GPIOA = 0x23,   /**< Port A pins or output latch. */
    IOX_GPIOB = 0x24,   /**< Port B pins or output latch. */
    IOX_PUEA = 0x25,    /**< Port A pull-ups. */
    IOX_PUEB = 0x26     /**< Port B pull-ups. */
};

/** @brief Return the GPB pins reserved for SPI headers.
 * @param chip Validated external address, 1 through 7.
 * @return GPB4–7 mask, zero for GPIO-only builds.
 */
uint8_t iox_reserved_pins(uint8_t chip);

/** @brief Check for a GPIO selector available to guests and the monitor.
 * @param selector Register number on the z80ctrl ports.
 * @return True for the six GPIO registers and GPIOSEL.
 */
static inline bool iox_gpio_valid(uint8_t selector)
{
    return selector >= IOX_GPIOSEL && selector <= IOX_PUEB;
}

/** @brief Read a GPIO register.
 * @param selector GPIOSEL or a GPIO register.
 * @return Data byte or FFh for an invalid selection.
 */
uint8_t iox_gpio_read(uint8_t selector);
/** @brief Write a GPIO register, ignoring invalid selections.
 * @param selector GPIOSEL or a GPIO register.
 * @param data Byte to write.
 */
void iox_gpio_write(uint8_t selector, uint8_t data);

#endif
