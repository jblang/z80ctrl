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
 * @file io.h
 * @ingroup bus
 * @brief Fixed Z80 I/O port dispatch, hardware survey, and direct port access.
 *
 * One fixed port layout covers both reads and writes. Override multi-port
 * software bases at build time with CTRL_BASE, DISK_BASE, ACIA_BASE, or
 * MSX_KEY_BASE (when FEAT_MSX_KEY is enabled), and write-only sound with
 * SN76489_PORT (when FEAT_SN76489 is enabled). Memory banking and TMS9918A
 * video are autodetected when FEAT_BANKING and FEAT_TMS9918 are enabled.
 * IOWAIT_RANGE defaults to IOWAIT_ALL. On Rev 5/6, J4 is autodetected at
 * startup only when compiled with IOWAIT_ALL; narrower settings disable
 * detection and fix the range at build time. Software peripherals whose ports
 * fall outside the active wait range are disabled.
 *
 * iorq_dispatch() services a cycle while the Z80 drives its address and strobes.
 *
 * 1. A read drives an internal device's reply or observes an external reply.
 *    A write passes the sampled byte to its handler.
 * 2. The cycle's byte is saved to @ref iorq_last_data before bus handoff.
 * 3. If the handler schedules DMA, request the bus and run the callback after
 *    acquisition. Skip the callback on timeout and clear it before release.
 * 4. Finish the cycle and release the bus. Cycles without DMA also use the
 *    bus-request handshake and release the data lines.
 */

#ifndef HARDWARE_IO_H
/** @brief Include guard for the port dispatcher. */
#define HARDWARE_IO_H

#include <stdbool.h>
#include <stdint.h>

#include "avr_flags.h"
#include "bus.h"
#include "../emulation/emulation_config.h"

#ifndef CTRL_BASE
/** @brief Base of the selector, data and DMA block. */
#define CTRL_BASE 0x05
#endif
#ifndef DISK_BASE
/** @brief Base of the Altair 88-DISK controller ports. */
#define DISK_BASE 0x08
#endif
#ifndef ACIA_BASE
/** @brief Base of the four emulated 6850 ACIA port pairs. */
#define ACIA_BASE 0x10
#endif
/** @brief Status/control port for ACIA unit n. */
#define ACIA_CTL_PORT(n) (ACIA_BASE + 2 * (n))
/** @brief Data port for ACIA unit n. */
#define ACIA_DAT_PORT(n) (ACIA_BASE + 2 * (n) + 1)

/** @brief J4 pins 1-2: no I/O addresses generate wait states. */
#define IOWAIT_NONE  0x00
/** @brief J4 pins 3-4: I/O ports 00h-3Fh generate wait states. */
#define IOWAIT_00_3F 0x01
/** @brief J4 pins 5-6: I/O ports 40h-7Fh generate wait states. */
#define IOWAIT_40_7F 0x02
/** @brief J4 pins 7-8: I/O ports 80h-BFh generate wait states. */
#define IOWAIT_80_BF 0x04
/** @brief J4 pins 9-10: I/O ports C0h-FFh generate wait states. */
#define IOWAIT_C0_FF 0x08
/** @brief J4 pins 11-12: all I/O ports 00h-FFh generate wait states. */
#define IOWAIT_ALL   0x0F

#ifndef IOWAIT_RANGE
/** @brief Compile-time J4 I/O wait jumper setting (Rev 5/6 autodetects when set to IOWAIT_ALL). */
#define IOWAIT_RANGE IOWAIT_ALL
#endif

/** @brief Detect J4 I/O wait range (Rev 5/6 with IOWAIT_ALL), detect TMS9918A hardware if enabled, and initialize the emulated ACIAs.
 * Call with the AVR holding the bus.
 */
void iorq_init(void);
/** @brief Return whether an I/O port falls inside an active J4 wait quadrant.
 * @param port I/O port address (0-255).
 * @return True when the port's quadrant generates wait states.
 */
bool iorq_port_enabled(uint8_t port);
/** @brief Report build options, detected memory, J4 I/O wait range, software peripherals (marking out-of-range ones disabled), and probed hardware ports. */
void iorq_survey(void);
/** @brief Service the active Z80 I/O cycle while its address and strobes are valid.
 *
 * Stores the byte driven by the AVR (for internal reads) or sampled from the
 * bus (for writes and external reads) in @ref iorq_last_data before releasing the bus.
 */
void iorq_dispatch(void);
/** @brief Issue an I/O write cycle as AVR bus master.
 * @param addr Low eight address bits to drive.
 * @param value Byte to drive on the data lines during /IORQ and /WR.
 * @retval 1 The write cycle completed.
 * @retval 0 The AVR did not own the bus and no cycle was issued.
 */
uint8_t io_out(uint8_t addr, uint8_t value);
/** @brief Issue an I/O read cycle as AVR bus master.
 * @param addr Low eight address bits to drive.
 * @return Byte sampled during /IORQ and /RD, or zero if bus ownership was unavailable.
 */
uint8_t io_in(uint8_t addr);

/** @brief Data byte from the most recent iorq_dispatch() cycle. */
extern uint8_t iorq_last_data;
/** @brief Pending DMA callback, or NULL between requests.
 * The dispatcher invokes it only after acquiring the Z80 bus.
 */
extern void (*dma_function)(void);
/** @brief Store a DMA callback and mark the pending flag.
 * @param fn Callback to run once the AVR acquires the Z80 bus.
 */
static inline void iorq_schedule_dma(void (*fn)(void))
{
    dma_function = fn;
    DMA_PENDING_SET();
}
#if FEAT_TIMER_IRQ || FEAT_SIMH
/** @brief Optional callback to synchronize the guest interrupt line at I/O completion. */
extern void (*irq_sync_function)(void);
#endif

#endif
