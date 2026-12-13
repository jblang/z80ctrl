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
 * @brief MCP23S17 initialization and physical register access.
 */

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

uint8_t iox_read(uint8_t chip, uint8_t reg)
{
    iox_select(chip, IOX_READ, reg);
    uint8_t data = spi_exchange(0);
    cs_activate(CS_IDLE);
    return data;
}

void iox_write(uint8_t chip, uint8_t reg, uint8_t data)
{
    iox_select(chip, IOX_WRITE, reg);
    spi_exchange(data);
    cs_activate(CS_IDLE);
}

void iox_init_chips(uint8_t (*high_outputs)(uint8_t chip))
{
    cs_init();
    spi_init();

    // Physical 05h clears BANK in bank 1 and GPINTENB in bank 0.
    // Reach chips with HAEN clear (including the A2-high erratum) before any read.
    for (uint8_t chip = 0; chip < 8; chip++)
        iox_write(chip, 0x05, 0);
    iox0_write(IOCONA, HAEN | SEQOP);
    iox_write(4, IOCONA, HAEN | SEQOP);

    // A warm reset can leave outputs low. Preload all latches before
    // changing pin direction or configuring any other registers.
    for (uint8_t chip = 1; chip < 8; chip++) {
        uint8_t pins = high_outputs(chip);
        if (pins)
            iox_write(chip, OLATB, iox_read(chip, OLATB) | pins);
    }
    for (uint8_t chip = 1; chip < 8; chip++) {
        iox_write(chip, IOCONA, HAEN | SEQOP);
        iox_write(chip, IPOLA, 0);
        iox_write(chip, IPOLB, 0);
        uint8_t pins = high_outputs(chip);
        if (!pins)
            continue;
        iox_write(chip, IODIRB, iox_read(chip, IODIRB) & ~pins);
        iox_write(chip, GPPUB, iox_read(chip, GPPUB) & ~pins);
    }
    // Restore interrupt enables if the SD driver repeats initialization.
    iox_write(0, GPINTENB, iox0_registers[GPINTENB]);
}

uint8_t iox0_read(uint8_t reg)
{
    return iox_read(0, reg);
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
    iox_write(0, reg, data);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] | mask);
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] & ~mask);
}
