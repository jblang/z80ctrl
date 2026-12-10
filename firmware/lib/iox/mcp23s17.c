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

#include <stdbool.h>
#include <stdio.h>

#include "harvard.h"

#include "mcp23s17.h"
#include "rtc.h"
#include "avr_spi.h"
#include "chipsel.h"

/** @brief BANK=1 wire address for each BANK=0 register index. */
const uint8_t iox_bank1[] PROGMEM = {
    0x00, 0x10, // IODIR
    0x01, 0x11, // IPOL
    0x02, 0x12, // GPINTEN
    0x03, 0x13, // DEFVAL
    0x04, 0x14, // INTCON
    0x05, 0x15, // IOCON
    0x06, 0x16, // GPPU
    0x07, 0x17, // INTF
    0x08, 0x18, // INTCAP
    0x09, 0x19, // GPIO
    0x0a, 0x1a // OLAT
};

/** @brief High bits of the MCP23S17 SPI operation byte. */
#define IOX_SIGNATURE 0x40
/** @brief Direction bit for a register write. */
#define IOX_WRITE 0
/** @brief Direction bit for a register read. */
#define IOX_READ 1

/** @brief Onboard register shadow used for bit updates, initialized to reset values. */
uint8_t iox0_registers[] = {
    0xff, 0xff, // IODIR
    0x00, 0x00, // IPOL
    0x00, 0x00, // GPINTEN
    0x00, 0x00, // DEFVAL
    0x00, 0x00, // INTCON
    0x00, 0x00, // IOCON
    0x00, 0x00, // GPPU
    0x00, 0x00, // INTF
    0x00, 0x00, // INTCAP
    0x00, 0x00, // GPIO
    0x00, 0x00 // OLAT
};

/** @brief BANK=1 tracking bits for external expanders indexed by hardware address. */
uint8_t iox_banks = 0;

void iox_init(void)
{
    cs_init();
    spi_init();
    // Enable individually addressable chips
    iox0_set(IOCONA, HAEN);

    // Disable sequential operation
    iox0_set(IOCONA, SEQOP);
}

/** @brief Assert the expander select and send an address header.
 * Leaves the chip selected so the caller can exchange data bytes.
 * @param chip Hardware device address.
 * @param mode IOX_READ or IOX_WRITE direction bit.
 * @param reg BANK=0 register number.
 * @param bank1 Translate the register to BANK=1 before sending.
 */
static void iox_select(uint8_t chip, uint8_t mode, uint8_t reg, bool bank1)
{
    cs_activate(CS_IOX);
    if (bank1)
        reg = pgm_read_byte(&iox_bank1[reg]);
    spi_exchange(IOX_SIGNATURE | (chip << 1) | mode);
    spi_exchange(reg);
}

/** @brief Begin an external expander exchange using its tracked register bank.
 * The caller exchanges data and then releases chip select.
 * @param chip Hardware device address.
 * @param mode IOX_READ or IOX_WRITE direction bit.
 * @param reg BANK=0 register number.
 */
void iox_begin(uint8_t chip, uint8_t mode, uint8_t reg)
{
    iox_select(chip, mode, reg, (iox_banks & (1 << chip)) != 0);
}

uint8_t iox_read(uint8_t chip, uint8_t reg)
{
    chip &= 7;
    /* Byte clocked out by the selected external register. */
    uint8_t data;
    iox_begin(chip, IOX_READ, reg);
    data = spi_exchange(0);
    cs_activate(CS_IDLE);
    return data;
}

void iox_write(uint8_t chip, uint8_t reg, uint8_t data)
{
    chip &= 7;
    if (chip != 0) {
        iox_begin(chip, IOX_WRITE, reg);
        spi_exchange(data);
        cs_activate(CS_IDLE);
        if (reg == IOCONA || reg == IOCONB) {
            if (data & BANK)
                iox_banks |= (1 << chip);
            else
                iox_banks &= ~(1 << chip);
        }
    }
}

/** @brief Begin an onboard expander exchange using the shared IOCON shadow.
 * The caller exchanges data and then releases chip select.
 * @param mode IOX_READ or IOX_WRITE direction bit.
 * @param reg BANK=0 register number. IOCONB uses the same hardware register as IOCONA.
 */
void iox0_begin(uint8_t mode, uint8_t reg)
{
    if (reg == IOCONB)
        reg = IOCONA;
    iox_select(0, mode, reg, (iox0_registers[IOCONA] & BANK) != 0);
}

uint8_t iox0_read(uint8_t reg)
{
    iox0_begin(IOX_READ, reg);
    /* Sampled register byte, saved before releasing chip select. */
    uint8_t data = spi_exchange(0);
    cs_activate(CS_IDLE);
    return data;
}

uint16_t iox0_read16(uint8_t reg)
{
    iox0_begin(IOX_READ, reg);
    /* The first register byte in the low half, with the next byte added to the high half. */
    uint16_t data = spi_exchange(0);
    data |= spi_exchange(0) << 8;
    cs_activate(CS_IDLE);
    return data;
}

void iox0_write(uint8_t reg, uint8_t data)
{
    iox0_registers[reg] = data;
    iox0_begin(IOX_WRITE, reg);
    spi_exchange(data);
    cs_activate(CS_IDLE);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] | mask);
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] & ~mask);
}
