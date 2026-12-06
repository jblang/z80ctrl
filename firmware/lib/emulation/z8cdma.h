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
 * @file z8cdma.h Unified port 0x07 DMA interface and SCTIM 50 Hz timer
 */

#ifndef EMULATION_Z8CDMA_H
#define EMULATION_Z8CDMA_H

#include <stdint.h>

#include "diskimg.h"
#include "z8cfat.h"

#define Z8C_DMA_MAGIC           0x5A

#define Z8C_CMD_DISK_INIT       0x00
#define Z8C_CMD_DISK_INFO       0x01
#define Z8C_CMD_DISK_READ       0x02
#define Z8C_CMD_DISK_WRITE      0x03

#define Z8C_CMD_SYS_INFO        0x10
#define Z8C_CMD_SYS_SET_CLKDIV  0x11
#define Z8C_CMD_SYS_SET_BAUD    0x12
#define Z8C_CMD_SYS_GET_ARGS    0x13
#define Z8C_CMD_NET_MOUNT       0x14
#define Z8C_CMD_NET_INFO        0x15

#define Z8C_CMD_RTC_GET_TIME    0x20
#define Z8C_CMD_RTC_SET_TIME    0x21
#define Z8C_CMD_RTC_NVRAM_READ  0x22
#define Z8C_CMD_RTC_NVRAM_WRITE 0x23

#define Z8C_ST_OK               DISKIMG_OK
#define Z8C_ST_IO               DISKIMG_ERR_IO
#define Z8C_ST_RANGE            DISKIMG_ERR_RANGE
#define Z8C_ST_RO               DISKIMG_ERR_RO
#define Z8C_ST_NOMEDIA          DISKIMG_ERR_NOMEDIA

#define Z8C_DISK_FLAG_RO        (1u << 0)
#define Z8C_DISK_FLAG_FROM_CFG  (1u << 1)

#define Z8C_SYS_FEAT_CLKDIV     (1u << 0)
#define Z8C_SYS_FEAT_UART       (1u << 1)
#define Z8C_SYS_FEAT_SCTIM      (1u << 2)
#define Z8C_SYS_FEAT_WBWRTC     (1u << 3)
#define Z8C_SYS_FEAT_FAT        (1u << 4)

typedef struct __attribute__((packed)) {
    uint8_t unit;
    uint8_t status;
    uint16_t bufaddr;
    uint32_t lba;
    uint8_t media_id;
    uint8_t dev_attr;
    uint8_t spt;
    uint8_t flags;
} z8c_disk_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t features;
    uint8_t clkdiv;
    uint8_t base_clkdiv;
    uint16_t cpukhz;
    uint8_t uart_baud[2];
    uint8_t nvram_size;
    uint8_t reserved;
} z8c_sys_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t uart;
    uint8_t baud_code;
    uint8_t reserved;
} z8c_baud_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t argc;
    uint16_t bufaddr;
    uint16_t maxlen;
    uint16_t total_len;
} z8c_args_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t bcd[7];
    uint8_t nvram_size;
} z8c_rtc_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t index;
    uint8_t value;
    uint8_t size;
} z8c_nvram_mailbox_t;

_Static_assert(sizeof(z8c_disk_mailbox_t) == 12, "z8c_disk_mailbox_t size");
_Static_assert(sizeof(z8c_sys_mailbox_t) == 10, "z8c_sys_mailbox_t size");
_Static_assert(sizeof(z8c_baud_mailbox_t) == 4, "z8c_baud_mailbox_t size");
_Static_assert(sizeof(z8c_args_mailbox_t) == 8, "z8c_args_mailbox_t size");
_Static_assert(sizeof(z8c_rtc_mailbox_t) == 9, "z8c_rtc_mailbox_t size");
_Static_assert(sizeof(z8c_nvram_mailbox_t) == 4, "z8c_nvram_mailbox_t size");

uint8_t z8cdma_reset(void);
void z8cdma_command(uint8_t data);

void z8cdma_on_z80_start(void);
void z8cdma_set_prg_args(uint8_t argc, char* const argv[]);
void z8cdma_clear_prg_args(void);

void sctim_tick_100hz(void);
void sctim_reset(void);
uint8_t sctim_read(void);
void sctim_write(uint8_t data);
uint8_t sctim_irq_pending(void);

#endif
