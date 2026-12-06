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
 * @file hdisk.h RomWBW block-disk DMA emulation
 */

#ifndef EMULATION_HDISK_H
#define EMULATION_HDISK_H

#include <stdint.h>

#include "z8csys.h"

#define HDISK_MAGIC 0x5A

#define HDISK_CMD_INIT 0
#define HDISK_CMD_INFO 1
#define HDISK_CMD_READ 2
#define HDISK_CMD_WRITE 3

#define Z8C_CMD_SYS_INFO 0x10
#define Z8C_CMD_SYS_SET_CLKDIV 0x11
#define Z8C_CMD_SYS_SET_BAUD 0x12
#define Z8C_CMD_RTC_GET_TIME 0x20
#define Z8C_CMD_RTC_SET_TIME 0x21
#define Z8C_CMD_RTC_NVRAM_READ 0x22
#define Z8C_CMD_RTC_NVRAM_WRITE 0x23

#define HDISK_ST_OK 0
#define HDISK_ST_IO 1
#define HDISK_ST_RANGE 2
#define HDISK_ST_RO 3
#define HDISK_ST_NOMEDIA 4

#define HDISK_FLAG_RO (1 << 0)
#define HDISK_FLAG_FROM_CFG (1 << 1)

typedef struct __attribute__((packed)) {
    uint8_t unit;
    uint8_t status;
    uint16_t bufaddr;
    uint32_t lba;
    uint8_t media_id;
    uint8_t dev_attr;
    uint8_t spt;
    uint8_t flags;
} hdisk_mailbox_t;

_Static_assert(sizeof(hdisk_mailbox_t) == 12, "hdisk_mailbox_t must be 12 bytes");

uint8_t hdisk_dma_reset(void);
void hdisk_dma_command(uint8_t data);

#endif
