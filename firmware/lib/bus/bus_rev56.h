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
 * @file bus_rev56.h Z80 bus pin mapping for board revisions 5 and 6
 */

#ifndef HARDWARE_BUS_REV56_H
#define HARDWARE_BUS_REV56_H

#define ADDRHI_PORT B

/* CTRL1 signals */
#define WAIT (1 << 1)
#define IOXINT (1 << 2)

#define GET_WAIT (CTRL1_READ & WAIT)
#define WAIT_STATUS (status.flags & WAIT)

#define GET_IOXINT (CTRL1_READ & IOXINT)
#define IOXINT_STATUS (status.flags & IOXINT)

/* CTRLX signals */
#define CTRLX_PORT A
#define M1 (1 << 0)
#define RESET (1 << 1)
#define INTERRUPT (1 << 2)
#define IORQ (1 << 3)
#define NMI (1 << 4)
#define HALT (1 << 5)
#define MREQ (1 << 6)
#define MWAIT (1 << 7)

#define CTRLX_OUTPUT_INIT CTRLX_OUTPUT(MWAIT)

#define GET_MWAIT (CTRLX_READ & MWAIT)
#define MWAIT_STATUS (status.xflags & MWAIT)
#define MWAIT_LO CTRLX_CLEAR(MWAIT)
#define MWAIT_HI CTRLX_SET(MWAIT)

#define GET_MREQ (CTRLX_READ & MREQ)
#define MREQ_STATUS (status.xflags & MREQ)
#define MREQ_LO CTRLX_CLEAR(MREQ)
#define MREQ_HI CTRLX_SET(MREQ)

#define GET_IORQ (CTRLX_READ & IORQ)
#define IORQ_STATUS (status.xflags & IORQ)
#define IORQ_LO CTRLX_CLEAR(IORQ)
#define IORQ_HI CTRLX_SET(IORQ)

#define IOMR_INPUT CTRLX_INPUT(IORQ | MREQ)
#define IOMR_OUTPUT CTRLX_OUTPUT(IORQ | MREQ)
#define IOMR_HI CTRLX_SET(IORQ | MREQ)

#define GET_RFSH (GET_MREQ || !(GET_RD && GET_WR))
#define RFSH_STATUS (MREQ_STATUS || !(RD_STATUS && WR_STATUS))

#endif
