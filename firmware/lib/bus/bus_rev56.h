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
 * @brief Z80 bus pin mapping for board revisions 5 and 6.
 */

#ifndef HARDWARE_BUS_REV56_H
/** @brief Include guard for the Rev 5/6 signal mapping. */
#define HARDWARE_BUS_REV56_H

/** @brief MCP23S17 port B carries A8 through A15 on Rev 5/6. */
#define ADDRHI_PORT B

/* CTRL1 signals */
/** @brief /WAIT bit mask in flags. */
#define WAIT (1 << 1)
/** @brief Bit mask for the expander interrupt output in flags. */
#define IOXINT (1 << 2)

/** @brief Read the live /WAIT level. */
#define GET_WAIT (CTRL1_READ & WAIT)
/** @brief Read the /WAIT level from the flags field of status. */
#define WAIT_STATUS (status.flags & WAIT)

/** @brief Read the live expander interrupt output level. */
#define GET_IOXINT (CTRL1_READ & IOXINT)
/** @brief Read the expander interrupt output level from the flags field of status. */
#define IOXINT_STATUS (status.flags & IOXINT)

/* CTRLX signals */
/** @brief MCP23S17 port A carries expander control signals on Rev 5/6. */
#define CTRLX_PORT A
/** @brief /M1 bit mask in the expander control port. */
#define M1 (1 << 0)
/** @brief /RESET bit mask in the expander control port. */
#define RESET (1 << 1)
/** @brief /INT bit mask in the expander control port. */
#define INTERRUPT (1 << 2)
/** @brief /IORQ bit mask in xflags. */
#define IORQ (1 << 3)
/** @brief /NMI bit mask in the expander control port. */
#define NMI (1 << 4)
/** @brief /HALT bit mask in the expander control port. */
#define HALT (1 << 5)
/** @brief /MREQ bit mask in xflags. */
#define MREQ (1 << 6)
/** @brief MWAIT bit mask in xflags. */
#define MWAIT (1 << 7)

/** @brief Enable the active-high memory-wait gate pin as an expander output. */
#define CTRLX_OUTPUT_INIT CTRLX_OUTPUT(MWAIT)

/** @brief Read the live MWAIT level. */
#define GET_MWAIT (CTRLX_READ & MWAIT)
/** @brief Read the MWAIT level from the xflags field of status. */
#define MWAIT_STATUS (status.xflags & MWAIT)
/** @brief Disable the memory-wait gate. */
#define MWAIT_LO CTRLX_CLEAR(MWAIT)
/** @brief Enable the memory-wait gate so /MREQ can assert /WAIT. */
#define MWAIT_HI CTRLX_SET(MWAIT)

/** @brief Read the live /MREQ level. */
#define GET_MREQ (CTRLX_READ & MREQ)
/** @brief Read the /MREQ level from the xflags field of status. */
#define MREQ_STATUS (status.xflags & MREQ)
/** @brief Drive /MREQ low, asserting the signal. */
#define MREQ_LO CTRLX_CLEAR(MREQ)
/** @brief Drive /MREQ high, deasserting the signal. */
#define MREQ_HI CTRLX_SET(MREQ)

/** @brief Read the live /IORQ level. */
#define GET_IORQ (CTRLX_READ & IORQ)
/** @brief Read the /IORQ level from the xflags field of status. */
#define IORQ_STATUS (status.xflags & IORQ)
/** @brief Drive /IORQ low, asserting the signal. */
#define IORQ_LO CTRLX_CLEAR(IORQ)
/** @brief Drive /IORQ high, deasserting the signal. */
#define IORQ_HI CTRLX_SET(IORQ)

/** @brief Release both request strobes to the Z80. */
#define IOMR_INPUT CTRLX_INPUT(IORQ | MREQ)
/** @brief Enable AVR drivers for /IORQ and /MREQ. */
#define IOMR_OUTPUT CTRLX_OUTPUT(IORQ | MREQ)
/** @brief Drive /IORQ and /MREQ high, deasserting both. */
#define IOMR_HI CTRLX_SET(IORQ | MREQ)

/** @brief Drive A8 through A15 and /IORQ and /MREQ as expander outputs in one frame. */
#define IOMR_ADDRHI_OUTPUT iox0_write_clear16(IOX_IODIR(ADDRHI_PORT), 0x00, IORQ | MREQ)
/** @brief Release /IORQ and /MREQ first, then A8 through A15, in one expander frame. */
#define IOMR_ADDRHI_INPUT iox0_set_write16(IOX_IODIR(CTRLX_PORT), IORQ | MREQ, 0xFF)
/** @brief Set A8 through A15 to addr and assert /MREQ low in one expander frame. */
#define MREQ_LO_ADDRHI(addr) iox0_write_clear16(IOX_GPIO(ADDRHI_PORT), (addr), MREQ)

/** @brief Infer refresh when /MREQ is asserted with both /RD and /WR inactive. */
#define GET_RFSH (GET_MREQ || !(GET_RD && GET_WR))
/** @brief Infer refresh from the sampled memory request and read/write strobes. */
#define RFSH_STATUS (MREQ_STATUS || !(RD_STATUS && WR_STATUS))

#endif
