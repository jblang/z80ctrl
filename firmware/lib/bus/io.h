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
 * @file io.c I/O request handler
 */

#ifndef HARDWARE_IO_H
#define HARDWARE_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bus.h"

typedef enum {
#define IO_INT(id, name, desc, read_fn, write_fn) id,
#define IO_EXT(id, name, desc, observe_fn, write_fn) id,
#include "io_devices.h"
#undef IO_INT
#undef IO_EXT
    DEV_INVALID
} device_type;

typedef enum {
    IORQ_READ = 1,
    IORQ_WRITE,
    IORQ_RW
} device_mode;

void iorq_init();
void iorq_list();
uint8_t iorq_dispatch();
uint8_t iorq_deviceid(char* name);
uint8_t iorq_assign(uint8_t port, device_mode mode, device_type device);
bool iorq_port_protected(uint8_t port);
bool iorq_port_has_device(uint8_t port, device_type device);
bool iorq_port_available(uint8_t port, device_type device);
int16_t iorq_find_device(device_type device);
void iorq_unassign_device_port(uint8_t port, device_type device);
void iorq_unassign_device(device_type device);
void iorq_restore_defaults(void);

uint8_t io_out(uint8_t addr, uint8_t value);
uint8_t io_in(uint8_t addr);

typedef enum {
    DMA_MAILBOX_UNSET = 0,
    DMA_MAILBOX_HALFSET,
    DMA_MAILBOX_SET
} dma_status_t;

extern void (*dma_function)(void);
extern void (*irq_sync_function)(void);

typedef struct {
    uint16_t addr;
    uint8_t command;
    dma_status_t status;
} dma_mailbox_state_t;

static inline void dma_mailbox_reset(dma_mailbox_state_t* mb)
{
    dma_function = NULL;
    mb->status = DMA_MAILBOX_UNSET;
    mb->addr = 0;
}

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