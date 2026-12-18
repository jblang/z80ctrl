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
 * @brief Z80 I/O request dispatch and port maps.
 *
 * One register ID per low address byte covers reads and writes.
 *
 * iorq_dispatch() services a cycle while the Z80 drives its address and strobes.
 *
 * 1. A read drives an internal device's reply or observes an external reply.
 *    A write passes the sampled byte to its handler.
 * 2. If the handler schedules DMA, request the bus and run the callback after
 *    acquisition. Skip the callback on timeout and clear it before release.
 * 3. Finish the cycle and release the bus. Cycles without DMA also use the
 *    bus-request handshake and release the data lines.
 */

#ifndef HARDWARE_IO_H
/** @brief Include guard for the port dispatcher. */
#define HARDWARE_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bus.h"
#include "../emulation/emulation_config.h"

/** IDs used in the port maps, generated in dispatch-table order. */
typedef enum {
/** Emit the enum ID for an AVR-handled device. */
#define IO_INT(id, name, width, read_fn, write_fn) id,
/** Emit the enum ID for a device that responds on the Z80 bus. */
#define IO_EXT(id, name, width, observe_fn, write_fn) id,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    DEV_INVALID /**< One past the last assignable ID, also returned on failed name lookup. */
} device_type;

/** @brief Default base of the selector, data and DMA block. */
#define CTRL_PORT 0x05
/** @brief Default base of the Altair 88-DISK controller ports. */
#define DISK_PORT 0x08
/** @brief Default status port for ACIA unit n. */
#define ACIA_PORT(n) (0x10 + 2 * (n))
/** @brief First register ID for ACIA unit n. */
#define ACIA_DEVICE(n) (ACIA0_CTL + 2 * (n))

/** @brief Probe external ports, then assign built-in devices to free default ports.
 * Call with the AVR holding the bus. The probe temporarily starts the clock
 * and treats a read different from the pull-up value as a responding device.
 */
void iorq_init();
/** @brief Print occupied ports, combining adjacent ports with identical mappings. */
void iorq_list();
/** @brief Service the active Z80 I/O cycle while its address and strobes are valid.
 *
 * Call while the Z80 drives the cycle. The file overview describes port
 * handling, DMA handoff, and bus release.
 *
 * @return Byte driven by the AVR for an internal read, or sampled from the bus otherwise.
 */
uint8_t iorq_dispatch();
/** @brief Look up a monitor device name.
 * @param name NUL-terminated name in AVR RAM, matched case-insensitively.
 * @return Device ID, or DEV_INVALID on a miss.
 */
uint8_t iorq_deviceid(char* name);
/** @brief Move a complete device or clear the block containing a port.
 * @param port First low address byte, or any byte of the block to clear.
 * @param device First register ID or DEV_UNASSIGNED.
 * @return False on conflict, address wrap or invalid device. No partial changes.
 */
bool iorq_assign(uint8_t port, device_type device);
/** @brief Find a mapped register.
 * @param device Register ID.
 * @return Port number or -1 if absent.
 */
int16_t iorq_find(device_type device);
/** @brief Identify a register for fixed-address guest discovery.
 * @param port Low address byte.
 * @return Register ID or DEV_UNASSIGNED.
 */
uint8_t iorq_at(uint8_t port);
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

/** @brief Pending DMA callback, or NULL between requests.
 * The dispatcher invokes it only after acquiring the Z80 bus.
 */
extern void (*dma_function)(void);
#if FEAT_TIMER_IRQ
/** @brief Optional callback to synchronize the guest interrupt line at I/O completion. */
extern void (*irq_sync_function)(void);
#endif

#endif
