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
 * @file cpnet_dma.c High-speed DMA CP/NET transport over port 0x0C
 */

#include <stdbool.h>
#include <stdint.h>

#include "memory.h"

#include "cpnet.h"

static bool dma_has_reply;

void cpnet_dma_reset(void)
{
    dma_has_reply = false;
}

void cpnet_dma_send(uint16_t addr)
{
    dma_has_reply = false;
    if (addr > 0xFFFAu)
        return;

    mem_read(addr, &cpnet_pkt, 5);
    uint16_t payload = (uint16_t)cpnet_pkt.siz + 1u;
    if ((uint32_t)addr + 5u + payload > 0x10000UL)
        return;

    mem_read((uint32_t)addr + 5u, cpnet_pkt.msg, payload);
    dma_has_reply = cpnet_dispatch(&cpnet_pkt);
}

void cpnet_dma_recv(uint16_t addr)
{
    if (!dma_has_reply)
        return;

    uint16_t total = (uint16_t)5u + (uint16_t)cpnet_pkt.siz + 1u;
    if ((uint32_t)addr + total > 0x10000UL) {
        dma_has_reply = false;
        return;
    }

    mem_write(addr, &cpnet_pkt, total);
    dma_has_reply = false;
}
