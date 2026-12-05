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
 * @file bus_rev34.h Z80 bus pin mapping for board revisions 3 and 4
 */

#ifndef HARDWARE_BUS_REV34_H
#define HARDWARE_BUS_REV34_H

#define ADDRHI_PORT A

/* CTRL1 signals */
#define IORQ (1 << 1)
#define MREQ (1 << 2)

#define GET_MREQ (CTRL1_READ & MREQ)
#define MREQ_STATUS (status.flags & MREQ)
#define MREQ_HI CTRL1_SET(MREQ)
#define MREQ_LO CTRL1_CLEAR(MREQ)

#define GET_IORQ (CTRL1_READ & IORQ)
#define IORQ_STATUS (status.flags & IORQ)
#define IORQ_HI CTRL1_SET(IORQ)
#define IORQ_LO CTRL1_CLEAR(IORQ)

#define IOMR_HI CTRL1_SET((IORQ | MREQ))
#define IOMR_OUTPUT CTRL1_OUTPUT(IORQ | MREQ)
#define IOMR_INPUT CTRL1_INPUT(IORQ | MREQ)

#define GET_WAIT (GET_IORQ || !GET_BUSRQ)
#define WAIT_STATUS (IORQ_STATUS || !BUSRQ_STATUS)

#define GET_IOXINT 0
#define IOXINT_STATUS 0

/* CTRLX signals */
#define CTRLX_PORT B
#define RFSH (1 << 1)
#define RESET (1 << 2)
#define INTERRUPT (1 << 3)
#define M1 (1 << 4)
#define HALT (1 << 5)
#define NMI (1 << 7)

#define CTRLX_OUTPUT_INIT // No-op

#define GET_RFSH (CTRLX_READ & RFSH)
#define RFSH_STATUS (status.xflags & RFSH)

#endif
