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
 * @brief MCP23S17 convenience functions.
 */

#include <string.h>
#include "harvard.h"
#include "mcp23s17.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief High bits of the MCP23S17 SPI operation byte. */
#define IOX_SIGNATURE 0x40
/** @brief Direction bit for a register write. */
#define IOX_WRITE 0
/** @brief Direction bit for a register read. */
#define IOX_READ 1

/** @brief Onboard register shadow used for bit updates, initialized to reset values. */
static uint8_t iox0_registers[OLATB + 1] = { [IODIRA] = 0xff, [IODIRB] = 0xff };

/** @brief Select a BANK=0 register and leave IOXCS asserted.
 * @param chip Validated hardware address.
 * @param mode IOX_READ or IOX_WRITE.
 * @param reg Physical register address.
 */
static void iox_select(uint8_t chip, uint8_t mode, uint8_t reg)
{
    cs_activate(CS_IOX);
    spi_exchange(IOX_SIGNATURE | (chip << 1) | mode);
    spi_exchange(reg);
}

/** @brief Sample a physical register.
 * @param chip Validated hardware address.
 * @param reg BANK=0 register number.
 * @return Register byte.
 */
static uint8_t read_reg(uint8_t chip, uint8_t reg)
{
    iox_select(chip, IOX_READ, reg);
    uint8_t data = spi_exchange(0);
    cs_activate(CS_IDLE);
    return data;
}

/** @brief Write a physical register.
 * @param chip Validated hardware address.
 * @param reg Physical register address.
 * @param data Byte to send.
 */
static void write_reg(uint8_t chip, uint8_t reg, uint8_t data)
{
    iox_select(chip, IOX_WRITE, reg);
    spi_exchange(data);
    cs_activate(CS_IDLE);
}

/** @brief Return the GPB pins wired to populated SPI headers.
 * @param chip Validated external address, 1 through 7.
 * @return Reserved GPB4–7 mask. A GPIO-only build omits the exchange code.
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
    cs_init();
    spi_init();

    // Physical 05h clears BANK in bank 1 and GPINTENB in bank 0.
    // Reach chips with HAEN clear (including the A2-high erratum) before any read.
    for (uint8_t chip = 0; chip < 8; chip++)
        write_reg(chip, 0x05, 0);
    iox0_write(IOCONA, HAEN | SEQOP);
    write_reg(4, IOCONA, HAEN | SEQOP);

    // All chips now decode their own address. With J11 tied high a warm reset
    // can leave a select driven low. Release those latches before other setup.
    for (uint8_t chip = 1; chip < 8; chip++) {
        uint8_t pins = reserved_pins(chip);
        if (pins)
            write_reg(chip, OLATB, read_reg(chip, OLATB) | pins);
    }
    for (uint8_t chip = 1; chip < 8; chip++) {
        write_reg(chip, IOCONA, HAEN | SEQOP);
        write_reg(chip, IPOLA, 0);
        write_reg(chip, IPOLB, 0);
        uint8_t pins = reserved_pins(chip);
        if (!pins)
            continue;
        write_reg(chip, IODIRB, read_reg(chip, IODIRB) & ~pins);
        write_reg(chip, GPPUB, read_reg(chip, GPPUB) & ~pins);
    }
    // Restore interrupt enables if the SD driver repeats initialization.
    write_reg(0, GPINTENB, iox0_registers[GPINTENB]);
}

/** @brief Translate the six validated GPIO offsets to register pairs.
 * @param offset GPIO offset, 0 through 5.
 * @return BANK=0 register number.
 */
static uint8_t gpio_reg(uint8_t offset)
{
    uint8_t base = offset <= IOX_DDRB ? IODIRA : offset <= IOX_GPIOB ? GPIOA : GPPUA;
    return base + (offset & 1);
}

/** @brief Length minus one and speed for addresses 1–7. */
static uint8_t spi_config[7];
/** @brief Guest-enabled subset of each expander's reserved pins. */
static uint8_t spi_enabled[7];
/** @brief Channel holding a partial command or unread reply, FFh when free. */
static uint8_t owner = 0xff;
/** @brief In-place transmit and receive buffer for one assertion of CS. */
static uint8_t bytes[16];
/** @brief Next byte to collect or deliver. */
static uint8_t pos;
/** @brief True while the buffer contains received bytes. */
static bool replying;

void iox_cancel(uint8_t channel)
{
#ifdef IOX_SPI_MASKS
    if (owner == channel)
        owner = 0xff;
#else
    (void)channel;
#endif
}

void iox_reset(void)
{
#ifdef IOX_SPI_MASKS
    memset(spi_config, 0, sizeof spi_config);
    owner = 0xff;
    memset(spi_enabled, 0, sizeof spi_enabled);
#endif
}

/** @brief Complete one mode 0, MSB-first exchange before returning to the Z80.
 * @param chip Validated external address.
 * @param pin Single enabled GPB select bit.
 * @param len Number of bytes to exchange.
 * @param fast Use the normal expander clock instead of the slow clock.
 */
static void exchange(uint8_t chip, uint8_t pin, uint8_t len, bool fast)
{
    uint8_t idle = read_reg(chip, OLATB) | reserved_pins(chip);
    // write_reg releases IOXCS to AUXCS2, asserting the selected header.
    write_reg(chip, OLATB, idle & ~pin);
    if (!fast)
        spi_speed(SPI_SLOW);
    for (uint8_t i = 0; i < len; i++)
        bytes[i] = spi_exchange(bytes[i]);
    if (!fast)
        spi_speed(SPI_FAST);
    write_reg(chip, OLATB, idle);
}

/** @brief Access one SPI setting or buffered header.
 * @param channel Requesting channel.
 * @param chip External address.
 * @param offset SPIEN, SPICFG or SPI1–4 offset.
 * @param write True for an OUT.
 * @param data Transmitted byte for an OUT.
 * @return Selected setting, reply byte or FFh if unavailable.
 */
static uint8_t spi_access(uint8_t channel, uint8_t chip, uint8_t offset, bool write, uint8_t data)
{
    uint8_t index = chip - 1;
    uint8_t pins = reserved_pins(chip);
    if (owner != 0xff && owner != channel)
        return 0xff;
    if (!pins)
        return offset <= IOX_SPICFG ? 0 : 0xff;
    if (offset == IOX_SPICFG) {
        if (write)
            spi_config[index] = data & 0x1f;
        return spi_config[index];
    }
    if (offset == IOX_SPIEN) {
        if (write)
            spi_enabled[index] = data & pins;
        return spi_enabled[index];
    }
    uint8_t pin = 0x10u << (offset - IOX_SPI1);
    if (!(spi_enabled[index] & pin))
        return 0xff;

    uint8_t config = spi_config[index];
    uint8_t len = (config & 15) + 1;
    if (owner == 0xff || (write && replying)) {
        owner = channel;
        pos = 0;
        replying = false;
    }
    if (write) {
        bytes[pos++] = data;
        if (pos < len)
            return 0;
    } else if (!replying) {
        memset(bytes + pos, 0xff, len - pos);
    }
    if (!replying) {
        exchange(chip, pin, len, config & 0x10);
        replying = true;
        pos = 0;
        if (write)
            return 0;
    }
    uint8_t result = bytes[pos++];
    if (pos == len)
        owner = 0xff;
    return result;
}

uint8_t iox_data_read(uint8_t channel, uint8_t selector)
{
    if (!iox_selector_valid(selector, IOX_SPI4))
        return 0xff;
    uint8_t chip = selector >> 4;
    uint8_t offset = selector & 15;
    if (offset >= IOX_SPIEN)
        return spi_access(channel, chip, offset, false, 0);
    uint8_t reg = gpio_reg(offset);
    uint8_t data = read_reg(chip, reg);
    return reg <= IODIRB ? ~data : data;
}

void iox_data_write(uint8_t channel, uint8_t selector, uint8_t data)
{
    if (!iox_selector_valid(selector, IOX_SPI4))
        return;
    uint8_t chip = selector >> 4;
    uint8_t offset = selector & 15;
    if (offset >= IOX_SPIEN) {
        spi_access(channel, chip, offset, true, data);
        return;
    }
    uint8_t reg = gpio_reg(offset);
    if (reg <= IODIRB)
        data = ~data;
    if (offset & 1) {
        uint8_t pins = reserved_pins(chip);
        data = reg == GPIOB ? data | pins : data & ~pins;
    }
    write_reg(chip, reg, data);
}

uint8_t iox0_read(uint8_t reg)
{
    return read_reg(0, reg);
}

uint16_t iox0_read16(uint8_t reg)
{
    iox_select(0, IOX_READ, reg);
    /* The first register byte in the low half, with the next byte added to the high half. */
    uint16_t data = spi_exchange(0);
    data |= spi_exchange(0) << 8;
    cs_activate(CS_IDLE);
    return data;
}

void iox0_write(uint8_t reg, uint8_t data)
{
    iox0_registers[reg] = data;
    write_reg(0, reg, data);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] | mask);
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] & ~mask);
}
