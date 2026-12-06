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
 * @file bdos.h BDOS disk emulation on FatFS
 */

#ifndef EMULATION_BDOS_H
#define EMULATION_BDOS_H

#include <stdint.h>

#define Z8C_CMD_BDOS 0x50
#define BDOS_COMMAND_TAIL_SIZE 128

// Byte layout shared with the guest BDOS stub in examples/bdos.asm.
typedef struct __attribute__((packed)) {
    uint8_t  func;    /* +0: in: BDOS function number */
    uint8_t  rodsk;   /* +1: in: read-only drive bitmask (bits 0..7 = A:..H:) */
    uint16_t de;      /* +2..3: in: DE param (FCB/ALV addr or drive/mask) */
    uint16_t dma;     /* +4..5: in: current DMA buffer address */
    uint16_t ret;     /* +6..7: out: HL/BA return value */
    uint8_t  curdrv;  /* +8: in: current drive (0..7) */
    uint8_t  usernum; /* +9: in: current user (0..15) */
} z8c_bdos_mailbox_t;

_Static_assert(sizeof(z8c_bdos_mailbox_t) == 10, "z8c_bdos_mailbox_t size");

void bdos_execute(uint16_t mb_addr);
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE]);
void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE]);

extern uint8_t bdos_debug;

#endif