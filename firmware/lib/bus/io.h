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
 * Read and write maps are indexed independently by the low eight address bits.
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
/** @brief Include guard for the port dispatcher and DMA framing interface. */
#define HARDWARE_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bus.h"

/** IDs used in the port maps, generated in dispatch-table order. */
typedef enum {
/** Emit the enum ID for an AVR-handled device. */
#define IO_INT(id, name, desc, read_fn, write_fn) id,
/** Emit the enum ID for a device that responds on the Z80 bus. */
#define IO_EXT(id, name, desc, observe_fn, write_fn) id,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    DEV_INVALID /**< One past the last assignable ID, also returned on failed name lookup. */
} device_type;

/** @brief Directions selected for a port assignment. */
typedef enum {
    IORQ_READ = 1, /**< Change the read map. */
    IORQ_WRITE,    /**< Change the write map. */
    IORQ_RW       /**< Change both maps. */
} device_mode;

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
 * @return Byte sampled from the data bus after the port handler and before DMA.
 */
uint8_t iorq_dispatch();
/** @brief Look up a monitor device name.
 * @param name NUL-terminated name in AVR RAM, matched case-insensitively.
 * @return Device ID, or DEV_INVALID on a miss.
 */
uint8_t iorq_deviceid(char* name);
/** @brief Set the selected read and write maps for a port.
 * @param port Low eight bits of the I/O address.
 * @param mode Direction or directions to assign.
 * @param device Device ID to install, or DEV_UNASSIGNED to clear a mapping.
 * @return The supplied device on success. A read map owned by an external
 * device rejects an internal assignment before either map changes and
 * returns the existing ID.
 */
uint8_t iorq_assign(uint8_t port, device_mode mode, device_type device);
/** @brief Check whether a port is reserved against automatic assignment.
 * @param port Low eight bits of the I/O address.
 * @return True if either direction belongs to an external device or DMA.
 */
bool iorq_port_protected(uint8_t port);
/** @brief Look for a device in either direction of a port.
 * @param port Low eight bits of the I/O address.
 * @param device Device ID to match.
 * @return True if the read or write map contains the device.
 */
bool iorq_port_has_device(uint8_t port, device_type device);
/** @brief Check whether a device can claim both directions of a port.
 * @param port Low eight bits of the I/O address.
 * @param device Device ID that would claim the port.
 * @return True if the port is unprotected and each direction is free or
 * already assigned to this device.
 */
bool iorq_port_available(uint8_t port, device_type device);
/** @brief Find the lowest port assigned to a device in either direction.
 * @param device Device ID to match.
 * @return Port number, or -1 if the device has no assignment.
 */
int16_t iorq_find_device(device_type device);
/** @brief Clear only the directions bound to the given device on one port.
 * @param port Low eight bits of the I/O address.
 * @param device Device ID to remove.
 */
void iorq_unassign_device_port(uint8_t port, device_type device);
/** @brief Remove every port assignment for a device.
 * @param device Device ID to remove in both maps.
 */
void iorq_unassign_device(device_type device);
/** @brief Restore default device assignments on ports free in both directions.
 * The legacy status aliases at 10h and 12h are installed as read-only.
 */
void iorq_restore_defaults(void);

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

/** @brief Progress through the two address bytes of DMA port framing. */
typedef enum {
    DMA_MAILBOX_UNSET = 0, /**< The next byte is the low address byte. */
    DMA_MAILBOX_HALFSET,   /**< The next byte is the high address byte. */
    DMA_MAILBOX_SET       /**< The address is complete and subsequent bytes are commands. */
} dma_status_t;

/** @brief Pending DMA callback, or NULL between requests.
 * The dispatcher invokes it only after acquiring the Z80 bus.
 */
extern void (*dma_function)(void);
/** @brief Optional callback to synchronize the guest interrupt line at I/O completion. */
extern void (*irq_sync_function)(void);

/** @brief AVR-side state for the active DMA port frame. */
typedef struct {
    uint16_t addr;       /**< Guest mailbox address assembled low byte first. */
    uint8_t command;     /**< Latest command byte received after the address. */
    dma_status_t status; /**< Number of address bytes received, saturated at two. */
} dma_mailbox_state_t;

/** @brief Start a new DMA frame and cancel any pending callback.
 * @param mb Frame whose address and framing state are cleared.
 */
static inline void dma_mailbox_reset(dma_mailbox_state_t* mb)
{
    dma_function = NULL;
    mb->status = DMA_MAILBOX_UNSET;
    mb->addr = 0;
}

/** @brief Process one byte written to the DMA port.
 * @param mb Frame updated with an address byte or a command.
 * @param data Low address byte, high address byte, or command according to the frame.
 * @param handler Callback to schedule when a command is received.
 */
static inline void dma_mailbox_command(dma_mailbox_state_t* mb, uint8_t data, void (*handler)(void))
{
    switch (mb->status) {
    case DMA_MAILBOX_UNSET:
        mb->addr = data;
        mb->status = DMA_MAILBOX_HALFSET;
        break;
    case DMA_MAILBOX_HALFSET:
        mb->addr |= (uint16_t)data << 8;
        mb->status = DMA_MAILBOX_SET;
        break;
    case DMA_MAILBOX_SET:
        mb->command = data;
        dma_function = handler;
        break;
    default:
        dma_function = NULL;
    }
}

#endif
