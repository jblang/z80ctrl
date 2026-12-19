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

#include <stdbool.h>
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

#if defined(__AVR_ATmega1284P__) && !defined(Z80CTRL_HOST)
#include <avr/io.h>

/** @brief Mask of the two PORTB chip-select decoder bits (PB3..PB4). */
#define IOX_CS_MASK (0x03u << 3)

/** @brief Select CS_IOX (00) atomically on PORTB without glitching other selects. */
static inline __attribute__((always_inline)) void iox_cs_low(void)
{
    PORTB &= ~IOX_CS_MASK;
}

/** @brief Return the decoder to CS_IDLE (11) atomically on PORTB. */
static inline __attribute__((always_inline)) void iox_cs_high(void)
{
    PORTB |= IOX_CS_MASK;
}

/** @brief Shift one byte over SPI and wait for completion.
 * @param data Byte to transmit.
 * @return Byte received during the transfer.
 */
static inline __attribute__((always_inline)) uint8_t iox_spi_xfer(uint8_t data)
{
    SPDR = data;
    while (!(SPSR & (1 << SPIF)))
        ;
    return SPDR;
}

/** @brief Transmit one byte over SPI and wait for completion without reading SPDR.
 * @param data Byte to transmit.
 */
static inline __attribute__((always_inline)) void iox_spi_tx(uint8_t data)
{
    SPDR = data;
    while (!(SPSR & (1 << SPIF)))
        ;
}
#else
/** @brief Select the onboard I/O expander chip-select line. */
static inline void iox_cs_low(void) { cs_activate(CS_IOX); }
/** @brief Deselect the onboard I/O expander chip-select line. */
static inline void iox_cs_high(void) { cs_activate(CS_IDLE); }
/** @brief Shift one byte over SPI and return the received byte.
 * @param data Byte to transmit.
 * @return Byte received during the transfer.
 */
static inline uint8_t iox_spi_xfer(uint8_t data) { return spi_exchange(data); }
/** @brief Transmit one byte over SPI and discard the received byte.
 * @param data Byte to transmit.
 */
static inline void iox_spi_tx(uint8_t data) { (void)spi_exchange(data); }
#endif

uint8_t iox_read(uint8_t chip, uint8_t reg)
{
    iox_cs_low();
    iox_spi_tx(IOX_SIGNATURE | (chip << 1) | IOX_READ);
    iox_spi_tx(reg);
    uint8_t data = iox_spi_xfer(0);
    iox_cs_high();
    return data;
}

void iox_write(uint8_t chip, uint8_t reg, uint8_t data)
{
    iox_cs_low();
    iox_spi_tx(IOX_SIGNATURE | (chip << 1) | IOX_WRITE);
    iox_spi_tx(reg);
    iox_spi_tx(data);
#if defined(__AVR_ATmega1284P__) && !defined(Z80CTRL_HOST)
    (void)SPDR;
#endif
    iox_cs_high();
}

/** @brief Write a BANK=0 register pair in one 4-byte SPI frame under SEQOP=1.
 * @param chip Validated hardware address.
 * @param reg First physical register address.
 * @param first Byte written to reg.
 * @param second Byte written to reg ^ 1.
 */
static void iox_write16(uint8_t chip, uint8_t reg, uint8_t first, uint8_t second)
{
    iox_cs_low();
    iox_spi_tx(IOX_SIGNATURE | (chip << 1) | IOX_WRITE);
    iox_spi_tx(reg);
    iox_spi_tx(first);
    iox_spi_tx(second);
#if defined(__AVR_ATmega1284P__) && !defined(Z80CTRL_HOST)
    (void)SPDR;
#endif
    iox_cs_high();
}

void iox_init_chips(uint8_t (*high_outputs)(uint8_t chip))
{
    cs_init();
    spi_init();

    // Physical 05h clears BANK in bank 1 and GPINTENB in bank 0.
    // Reach chips with HAEN clear (including the A2-high erratum) before any read.
    for (uint8_t chip = 0; chip < 8; chip++)
        iox_write(chip, 0x05, 0);
    iox0_registers[IOCONA] = HAEN | SEQOP;
    iox_write(0, IOCONA, HAEN | SEQOP);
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
    // Restore shadowed onboard registers after warm reset or repeated SD init.
    iox_write(0, IODIRA, iox0_registers[IODIRA]);
    iox_write(0, IODIRB, iox0_registers[IODIRB]);
    iox_write(0, GPIOA, iox0_registers[GPIOA]);
    iox_write(0, GPIOB, iox0_registers[GPIOB]);
    iox_write(0, GPINTENB, iox0_registers[GPINTENB]);
}

uint8_t iox0_read(uint8_t reg)
{
    return iox_read(0, reg);
}

uint16_t iox0_read16(uint8_t reg)
{
    iox_cs_low();
    iox_spi_tx(IOX_SIGNATURE | IOX_READ);
    iox_spi_tx(reg);
    /* The first register byte in the low half, with the next byte added to the high half. */
    uint16_t data = iox_spi_xfer(0);
    data |= iox_spi_xfer(0) << 8;
    iox_cs_high();
    return data;
}

void iox0_write(uint8_t reg, uint8_t data)
{
    if (iox0_registers[reg] == data)
        return;
    iox0_registers[reg] = data;
    iox_write(0, reg, data);
}

void iox0_write16(uint8_t reg, uint8_t first, uint8_t second)
{
    uint8_t peer = reg ^ 1;
    bool diff_first = iox0_registers[reg] != first;
    bool diff_second = iox0_registers[peer] != second;
    if (diff_first && diff_second) {
        iox0_registers[reg] = first;
        iox0_registers[peer] = second;
        iox_write16(0, reg, first, second);
    } else if (diff_first) {
        iox0_registers[reg] = first;
        iox_write(0, reg, first);
    } else if (diff_second) {
        iox0_registers[peer] = second;
        iox_write(0, peer, second);
    }
}

void iox0_write_clear16(uint8_t reg, uint8_t first, uint8_t second_mask)
{
    iox0_write16(reg, first, iox0_registers[reg ^ 1] & ~second_mask);
}

void iox0_set_write16(uint8_t reg, uint8_t first_mask, uint8_t second)
{
    iox0_write16(reg, iox0_registers[reg] | first_mask, second);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] | mask);
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    iox0_write(reg, iox0_registers[reg] & ~mask);
}
