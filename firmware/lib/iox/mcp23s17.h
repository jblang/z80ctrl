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
 * @brief MCP23S17 register definitions and convenience functions.
 *
 * The onboard expander uses BANK=0 register numbers and a write shadow.
 * External devices use packed selectors on the IOX channel.
 */

#ifndef HARDWARE_MCP23S17_H
/** @brief Include guard for MCP23S17 register access. */
#define HARDWARE_MCP23S17_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Interleaved A/B register addresses in BANK=0. */
enum {
    IODIRA = 0x00, /**< Pin direction, with one for input for port A. */
    IODIRB = 0x01, /**< Pin direction, with one for input for port B. */
    IPOLA = 0x02, /**< Input polarity inversion for port A. */
    IPOLB = 0x03, /**< Input polarity inversion for port B. */
    GPINTENA = 0x04, /**< Interrupt-on-change enable for port A. */
    GPINTENB = 0x05, /**< Interrupt-on-change enable for port B. */
    DEFVALA = 0x06, /**< Default level for interrupt comparison for port A. */
    DEFVALB = 0x07, /**< Default level for interrupt comparison for port B. */
    INTCONA = 0x08, /**< Select default-level or previous-pin-value comparison for port A. */
    INTCONB = 0x09, /**< Select default-level or previous-pin-value comparison for port B. */
    IOCONA = 0x0a, /**< Expander configuration for port A. */
    IOCONB = 0x0b, /**< Expander configuration for port B. */
    GPPUA = 0x0c, /**< Input pull-up enable for port A. */
    GPPUB = 0x0d, /**< Input pull-up enable for port B. */
    INTFA = 0x0e, /**< Interrupt flag bits for port A. */
    INTFB = 0x0f, /**< Interrupt flag bits for port B. */
    INTCAPA = 0x10, /**< Pin snapshot captured on interrupt for port A. */
    INTCAPB = 0x11, /**< Pin snapshot captured on interrupt for port B. */
    GPIOA = 0x12, /**< General-purpose port pin access for port A. */
    GPIOB = 0x13, /**< General-purpose port pin access for port B. */
    OLATA = 0x14, /**< Output latch access for port A. */
    OLATB = 0x15 /**< Output latch access for port B. */
};

/** @brief Paste the literal port letter onto the IODIR register name. */
#define IOX_IODIR_P(P) IODIR##P
/** @brief Paste the literal port letter onto the IPOL register name. */
#define IOX_IPOL_P(P) IPOL##P
/** @brief Paste the literal port letter onto the GPINTEN register name. */
#define IOX_GPINTEN_P(P) GPINTEN##P
/** @brief Paste the literal port letter onto the DEFVAL register name. */
#define IOX_DEFVAL_P(P) DEFVAL##P
/** @brief Paste the literal port letter onto the INTCON register name. */
#define IOX_INTCON_P(P) INTCON##P
/** @brief Paste the literal port letter onto the IOCON register name. */
#define IOX_IOCON_P(P) IOCON##P
/** @brief Paste the literal port letter onto the GPPU register name. */
#define IOX_GPPU_P(P) GPPU##P
/** @brief Paste the literal port letter onto the INTF register name. */
#define IOX_INTF_P(P) INTF##P
/** @brief Paste the literal port letter onto the INTCAP register name. */
#define IOX_INTCAP_P(P) INTCAP##P
/** @brief Paste the literal port letter onto the GPIO register name. */
#define IOX_GPIO_P(P) GPIO##P
/** @brief Paste the literal port letter onto the OLAT register name. */
#define IOX_OLAT_P(P) OLAT##P

/** @brief Select the IODIR register for port letter P, expanding P before token pasting. */
#define IOX_IODIR(P) IOX_IODIR_P(P)
/** @brief Select the IPOL register for port letter P, expanding P before token pasting. */
#define IOX_IPOL(P) IOX_IPOL_P(P)
/** @brief Select the GPINTEN register for port letter P, expanding P before token pasting. */
#define IOX_GPINTEN(P) IOX_GPINTEN_P(P)
/** @brief Select the DEFVAL register for port letter P, expanding P before token pasting. */
#define IOX_DEFVAL(P) IOX_DEFVAL_P(P)
/** @brief Select the INTCON register for port letter P, expanding P before token pasting. */
#define IOX_INTCON(P) IOX_INTCON_P(P)
/** @brief Select the IOCON register for port letter P, expanding P before token pasting. */
#define IOX_IOCON(P) IOX_IOCON_P(P)
/** @brief Select the GPPU register for port letter P, expanding P before token pasting. */
#define IOX_GPPU(P) IOX_GPPU_P(P)
/** @brief Select the INTF register for port letter P, expanding P before token pasting. */
#define IOX_INTF(P) IOX_INTF_P(P)
/** @brief Select the INTCAP register for port letter P, expanding P before token pasting. */
#define IOX_INTCAP(P) IOX_INTCAP_P(P)
/** @brief Select the GPIO register for port letter P, expanding P before token pasting. */
#define IOX_GPIO(P) IOX_GPIO_P(P)
/** @brief Select the OLAT register for port letter P, expanding P before token pasting. */
#define IOX_OLAT(P) IOX_OLAT_P(P)



/** @brief Bit masks for the expander configuration register. */
enum {
    INTCC = (1 << 0), /**< Legacy name for IOCON bit zero. The current driver leaves this bit alone. */
    INTPOL = (1 << 1), /**< Select active-high interrupt polarity when set. */
    ODR = (1 << 2), /**< Enable the open-drain interrupt output. */
    HAEN = (1 << 3), /**< Enable hardware address pins in the SPI opcode. */
    DISSLW = (1 << 4), /**< Disable slew-rate control for SPI output timing. */
    SEQOP = (1 << 5), /**< Disable sequential address increment. */
    MIRROR = (1 << 6), /**< Combine the two ports' interrupt outputs. */
    BANK = (1 << 7) /**< Select separate register banks for A and B. */
};

/** @brief Initialize SPI and normalize all expanders to BANK=0 with hardware addressing. */
void iox_init(void);

/** @brief Low nibble of an external IOX selector. */
enum {
    IOX_DDRA = 0, /**< Port A direction, one for output. */
    IOX_DDRB = 1, /**< Port B direction, one for output. */
    IOX_GPIOA = 2, /**< Port A pins or output latch. */
    IOX_GPIOB = 3, /**< Port B pins or output latch. */
    IOX_PUEA = 4, /**< Port A pull-ups. */
    IOX_PUEB = 5, /**< Port B pull-ups. */
    IOX_SPIEN = 6, /**< Guest-enabled header pins. */
    IOX_SPICFG = 7, /**< Length minus one and fast clock flag. */
    IOX_SPI1 = 8, /**< Header selected by GPB4. */
    IOX_SPI2 = 9, /**< Header selected by GPB5. */
    IOX_SPI3 = 10, /**< Header selected by GPB6. */
    IOX_SPI4 = 11 /**< Header selected by GPB7. */
};

/** @brief Check a packed selector for monitor or channel access.
 * @param selector Device address in bits 7–4 and function in bits 3–0.
 * @param last Highest permitted offset (5 for GPIO, 11 including SPI).
 * @return True for external addresses and permitted functions.
 */
static inline bool iox_selector_valid(uint8_t selector, uint8_t last)
{
    return selector >= 0x10 && selector < 0x80 && (selector & 15) <= last;
}

/** @brief Read the selected external IOX function.
 * @param channel Channel holding the selector.
 * @param selector Packed address and function.
 * @return Data byte or FFh for an invalid selection.
 */
uint8_t iox_data_read(uint8_t channel, uint8_t selector);
/** @brief Write the selected external IOX function, ignoring invalid selections.
 * @param channel Channel holding the selector.
 * @param selector Packed address and function.
 * @param data Byte from the guest.
 */
void iox_data_write(uint8_t channel, uint8_t selector, uint8_t data);

/** @brief Drop any pending transfer owned by a channel.
 * @param channel Channel being reselected or rebound.
 */
void iox_cancel(uint8_t channel);
/** @brief Clear guest SPI settings and pending data, keeping reserved pins high. */
void iox_reset(void);

/** @brief Read a live register from the onboard expander.
 * @param reg BANK=0 register address.
 * @return Byte sampled from the register.
 */
uint8_t iox0_read(uint8_t reg);
/** @brief Clock two register bytes from the onboard expander on one selection.
 * @param reg Starting BANK=0 register. The device's current address mode controls the
 * second byte.
 * @return The first byte in bits 0–7 and the second in bits 8–15.
 */
uint16_t iox0_read16(uint8_t reg);
/** @brief Update the firmware shadow and write the onboard register.
 * @param reg BANK=0 register address.
 * @param data Byte to store and send.
 */
void iox0_write(uint8_t reg, uint8_t data);
/** @brief Set bits by modifying the onboard register shadow and writing it back.
 * @param reg BANK=0 register address.
 * @param mask Bits to set.
 */
void iox0_set(uint8_t reg, uint8_t mask);
/** @brief Clear bits by modifying the onboard register shadow and writing it back.
 * @param reg BANK=0 register address.
 * @param mask Bits to clear.
 */
void iox0_clear(uint8_t reg, uint8_t mask);
#endif
