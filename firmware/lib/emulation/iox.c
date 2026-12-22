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
 * @brief External GPIO chip selection, SPI pin reservations and register access.
 */

#include "iox.h"
#include "harvard.h"
#include "mcp23s17.h"

/** @brief GPIO chip address, including invalid selections. */
static uint8_t gpio_chip = 1;

/** @brief Return the GPB pins reserved for SPI headers.
 * @param chip Validated external address, 1 through 7.
 * @return GPB4–7 mask, zero for GPIO-only builds.
 */
static uint8_t reserved_pins(uint8_t chip)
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
    iox_init_chips(reserved_pins);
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
        uint8_t pins = reserved_pins(gpio_chip);
        data = reg == GPIOB ? data | pins : data & ~pins;
    }
    iox_write(gpio_chip, reg, data);
}
