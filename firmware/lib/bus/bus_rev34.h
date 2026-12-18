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
 * @ingroup bus
 * @brief Z80 bus pin mapping for board revisions 3 and 4.
 */

#ifndef HARDWARE_BUS_REV34_H
/** @brief Include guard for the Rev 3/4 signal mapping. */
#define HARDWARE_BUS_REV34_H

/** @brief MCP23S17 port A carries A8 through A15 on Rev 3/4. */
#define ADDRHI_PORT A

/* CTRL1 signals */
/** @brief /IORQ bit mask in flags. */
#define IORQ (1 << 1)
/** @brief /MREQ bit mask in flags. */
#define MREQ (1 << 2)

/** @brief Read the live /MREQ level. */
#define GET_MREQ (CTRL1_READ & MREQ)
/** @brief Read the /MREQ level from the flags field of status. */
#define MREQ_STATUS (status.flags & MREQ)
/** @brief Drive /MREQ high, deasserting the signal. */
#define MREQ_HI CTRL1_SET(MREQ)
/** @brief Drive /MREQ low, asserting the signal. */
#define MREQ_LO CTRL1_CLEAR(MREQ)

/** @brief Read the live /IORQ level. */
#define GET_IORQ (CTRL1_READ & IORQ)
/** @brief Read the /IORQ level from the flags field of status. */
#define IORQ_STATUS (status.flags & IORQ)
/** @brief Drive /IORQ high, deasserting the signal. */
#define IORQ_HI CTRL1_SET(IORQ)
/** @brief Drive /IORQ low, asserting the signal. */
#define IORQ_LO CTRL1_CLEAR(IORQ)

/** @brief Drive /IORQ and /MREQ high, deasserting both. */
#define IOMR_HI CTRL1_SET((IORQ | MREQ))
/** @brief Enable AVR drivers for /IORQ and /MREQ. */
#define IOMR_OUTPUT CTRL1_OUTPUT(IORQ | MREQ)
/** @brief Release both request strobes to the Z80. */
#define IOMR_INPUT CTRL1_INPUT(IORQ | MREQ)

/** @brief Enable AVR drivers for /IORQ, /MREQ and A8 through A15. */
#define IOMR_ADDRHI_OUTPUT do { IOMR_OUTPUT; ADDRHI_OUTPUT; } while (0)
/** @brief Release /IORQ, /MREQ and A8 through A15. */
#define IOMR_ADDRHI_INPUT do { IOMR_INPUT; ADDRHI_INPUT; } while (0)
/** @brief Assert /MREQ low and set A8 through A15 to addr. */
#define MREQ_LO_ADDRHI(addr) do { MREQ_LO; ADDRHI_WRITE(addr); } while (0)

/** @brief Infer an I/O wait while /IORQ is low and /BUSREQ is high. */
#define GET_WAIT (GET_IORQ || !GET_BUSRQ)
/** @brief Infer the I/O wait level from the /IORQ and /BUSREQ snapshot. */
#define WAIT_STATUS (IORQ_STATUS || !BUSRQ_STATUS)

/** @brief Report a constant low expander-interrupt level for the Rev 3/4 wiring. */
#define GET_IOXINT 0
/** @brief Return the Rev 3/4 constant in place of a sampled expander interrupt. */
#define IOXINT_STATUS 0

/* CTRLX signals */
/** @brief MCP23S17 port B carries expander control signals on Rev 3/4. */
#define CTRLX_PORT B
/** @brief /RFSH bit mask in xflags. */
#define RFSH (1 << 1)
/** @brief /RESET bit mask in the expander control port. */
#define RESET (1 << 2)
/** @brief /INT bit mask in the expander control port. */
#define INTERRUPT (1 << 3)
/** @brief /M1 bit mask in the expander control port. */
#define M1 (1 << 4)
/** @brief /HALT bit mask in the expander control port. */
#define HALT (1 << 5)
/** @brief /NMI bit mask in the expander control port. */
#define NMI (1 << 7)

/** @brief Leave the Rev 3/4 expander control pins at their input defaults. */
#define CTRLX_OUTPUT_INIT // No-op

/** @brief Read the live /RFSH level. */
#define GET_RFSH (CTRLX_READ & RFSH)
/** @brief Read the /RFSH level from the xflags field of status. */
#define RFSH_STATUS (status.xflags & RFSH)

#endif
