/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2026 J.B. Langston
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
 * @file cpnet.h CP/NET 1.2 & 3.0 server protocol engine on FatFs
 */

#ifndef EMULATION_CPNET_H
#define EMULATION_CPNET_H

#include <stdbool.h>
#include <stdint.h>

#define CPNET_FMT_REQ 0x00
#define CPNET_FMT_RSP 0x01
#define CPNET_SERVER_ID 0x00
#define CPNET_DEFAULT_CLIENT_ID 0xFE

#define CPNET_DMA_SEND 0xC0
#define CPNET_DMA_RECV 0xC1

typedef struct __attribute__((packed)) {
    uint8_t fmt;        /* 0x00 = request, 0x01 = response */
    uint8_t did;        /* destination node ID */
    uint8_t sid;        /* source node ID */
    uint8_t fnc;        /* BDOS / CP/NET function number */
    uint8_t siz;        /* payload length minus 1 (0..255 -> 1..256 bytes) */
    uint8_t msg[256];   /* payload bytes */
} cpnet_msg_t;

_Static_assert(sizeof(cpnet_msg_t) == 261, "CP/NET message layout");

extern uint8_t cpnet_debug;
extern cpnet_msg_t cpnet_pkt;

void cpnet_reset(void);
bool cpnet_dispatch(cpnet_msg_t* pkt);

void cpnet_dma_reset(void);
void cpnet_dma_send(uint16_t addr);
void cpnet_dma_recv(uint16_t addr);

void cpnet_ser_reset(void);
uint8_t cpnet_ser_status(void);
void cpnet_ser_control(uint8_t data);
uint8_t cpnet_ser_read(void);
void cpnet_ser_write(uint8_t data);
uint8_t cpnet_ser_irq_pending(void);

bool cpnet_mount(uint8_t drive, const char* path);
void cpnet_unmount(uint8_t drive);
void cpnet_unmount_all(void);
void cpnet_list_mounts(void);

#endif
