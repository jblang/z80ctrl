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
#include "control.h"
#include "harvard.h"
#include "mcp23s17.h"
#include "avr_spi.h"
#include "memory.h"

/** @brief GPIO chip address, including invalid selections. */
static uint8_t gpio_chip = 1;

/** @brief Return the GPB pins reserved for SPI headers.
 * @param chip Validated external address, 1 through 7.
 * @return GPB4–7 mask, zero for GPIO-only builds.
 */
uint8_t iox_reserved_pins(uint8_t chip)
{
#ifdef IOX_SPI_MASKS
    static const uint8_t masks[] PROGMEM = { IOX_SPI_MASKS };
    _Static_assert(sizeof masks == 7, "supply one IOX SPI mask per address");
#define VALID_SPI_MASKS(...) VALID_SPI_MASKS_IMPL(__VA_ARGS__)
#define VALID_SPI_MASKS_IMPL(a,b,c,d,e,f,g) \
    (((b) | (d) | (f)) == 0 && (((a) | (c) | (e) | (g)) & ~0xf0) == 0)
    _Static_assert(VALID_SPI_MASKS(IOX_SPI_MASKS),
                   "reserve only GPB4-7 on odd external IOX addresses");
#undef VALID_SPI_MASKS_IMPL
#undef VALID_SPI_MASKS
    return chip <= 7 && (chip & 1) ? pgm_read_byte(&masks[chip - 1]) & 0xf0 : 0;
#else
    (void)chip;
    return 0;
#endif
}

void iox_init(void)
{
    iox_init_chips(iox_reserved_pins);
    gpio_chip = 1;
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

/** @brief Read an expander register using guest direction-bit conventions.
 * @param chip Expander chip number.
 * @param reg BANK=0 register address.
 * @return Register byte, with direction bits inverted for the guest.
 */
static uint8_t read_reg(uint8_t chip, uint8_t reg)
{
    uint8_t data = iox_read(chip, reg);
    return reg <= IODIRB ? ~data : data;
}

/** @brief Write an expander register while protecting reserved selects.
 * @param chip Expander chip number.
 * @param reg BANK=0 register address.
 * @param data Guest register value.
 */
static void write_reg(uint8_t chip, uint8_t reg, uint8_t data)
{
    if (reg <= IODIRB)
        data = ~data;
    if (reg == GPIOA || reg == GPIOB)
        reg = OLATA + (reg & 1);
    if (reg & 1) {
        uint8_t pins = iox_reserved_pins(chip);
        data = reg == OLATB ? data | pins : data & ~pins;
    }
    iox_write(chip, reg, data);
}

uint8_t iox_gpio_read(uint8_t selector)
{
    if (selector == IOX_GPIOSEL)
        return gpio_chip;
    if (!iox_gpio_valid(selector) || !gpio_chip || gpio_chip > 7)
        return 0xff;
    return read_reg(gpio_chip, gpio_reg(selector));
}

void iox_gpio_write(uint8_t selector, uint8_t data)
{
    if (selector == IOX_GPIOSEL) {
        gpio_chip = data;
        return;
    }
    if (iox_gpio_valid(selector) && gpio_chip && gpio_chip <= 7)
        write_reg(gpio_chip, gpio_reg(selector), data);
}

/** @brief Decode a direct GPIO opcode into an expander register.
 * @param command GPIO CTRL opcode.
 * @return BANK=0 register address.
 */
static uint8_t guest_reg(uint8_t command)
{
    static const uint8_t regs[] PROGMEM = { IODIRA, GPIOA, GPPUA, IPOLA };
    return pgm_read_byte(regs + (command & 3)) + ((command >> 2) & 1);
}

uint8_t iox_guest_read(uint8_t command)
{
    if (command < CTRL_CMD_GPIO_FIRST || command > CTRL_CMD_GPIO_LAST)
        return 0xff;
    return read_reg((command >> 3) & 7, guest_reg(command));
}

void iox_guest_write(uint8_t command, uint8_t data)
{
    if (command >= CTRL_CMD_GPIO_FIRST && command <= CTRL_CMD_GPIO_LAST)
        write_reg((command >> 3) & 7, guest_reg(command), data);
}

uint8_t iox_spi_transfer(const uint8_t *data)
{
    uint8_t chip = data[0] & 7;
    uint8_t pin = 0x10 << ((data[0] >> 3) & 3);
    uint16_t length = data[1] ? data[1] : 256;
    uint16_t address = data[2] | ((uint16_t)data[3] << 8);
    if ((data[0] & 0xc0) || !(chip & 1) ||
        (uint32_t)address + length > 0x10000UL)
        return 2;
    if (!(iox_reserved_pins(chip) & pin))
        return 4;

    uint8_t buffer[256];
    mem_read16(address, buffer, length);
    uint8_t latch = iox_read(chip, OLATB) | iox_reserved_pins(chip);
    iox_write(chip, OLATB, latch & ~pin);
    spi_speed(data[0] & 0x20 ? SPI_FAST : SPI_SLOW);
    for (uint16_t i = 0; i < length; i++)
        buffer[i] = spi_exchange(buffer[i]);
    spi_speed(SPI_FAST);
    iox_write(chip, OLATB, latch);
    mem_write16(address, buffer, length);
    return 0;
}
