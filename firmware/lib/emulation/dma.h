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
 * @file dma.h Unified port 0x07 DMA interface and 50 Hz system timer
 */

#ifndef EMULATION_DMA_H
#define EMULATION_DMA_H

#include <stdint.h>

#include "bdos.h"
#include "channel.h"
#include "diskimg.h"
#include "fat.h"

#define DMA_MAGIC               0x5A

#define DMA_CMD_DISK_INIT       0x00
#define DMA_CMD_DISK_INFO       0x01
#define DMA_CMD_DISK_READ       0x02
#define DMA_CMD_DISK_WRITE      0x03
#define DMA_CMD_FLOPPY_INFO     0x04 /* Raw 137-byte image: lba returns file size in bytes. */

#define DMA_CMD_SYS_INFO        0x10
#define DMA_CMD_SYS_SET_CLKDIV  0x11
#define DMA_CMD_SYS_SET_BAUD    0x12
#define DMA_CMD_SYS_GET_ARGS    0x13
#define DMA_CMD_NET_MOUNT       0x14
#define DMA_CMD_NET_INFO        0x15
#define DMA_CMD_SYS_GET_TIMER   0x16
#define DMA_CMD_SYS_SET_TIMER   0x17
#define DMA_CMD_CHAN_CFG        0x18
#define DMA_CMD_CHAN_INFO       0x19

#define DMA_CMD_RTC_GET_TIME    0x20
#define DMA_CMD_RTC_SET_TIME    0x21
#define DMA_CMD_RTC_NVRAM_READ  0x22
#define DMA_CMD_RTC_NVRAM_WRITE 0x23
#define DMA_CMD_IOX_READ        0x24
#define DMA_CMD_IOX_WRITE       0x25

#define DMA_ST_OK               DISKIMG_OK
#define DMA_ST_IO               DISKIMG_ERR_IO
#define DMA_ST_RANGE            DISKIMG_ERR_RANGE
#define DMA_ST_RO               DISKIMG_ERR_RO
#define DMA_ST_NOMEDIA          DISKIMG_ERR_NOMEDIA

#define DMA_DISK_FLAG_RO        (1u << 0)
#define DMA_DISK_FLAG_FROM_CFG  (1u << 1)

#define DMA_SYS_FEAT_CLKDIV     (1u << 0)
#define DMA_SYS_FEAT_UART       (1u << 1)
#define DMA_SYS_FEAT_TIMER      (1u << 2)
#define DMA_SYS_FEAT_WBWRTC     (1u << 3)
#define DMA_SYS_FEAT_FAT        (1u << 4)

#define DMA_TMR_F_IRQ_EN        (1u << 0) /* SET supplies desired enable state */
#define DMA_TMR_F_IRQ_PEND      (1u << 1) /* Output */
#define DMA_TMR_F_IRQ_ACK       DMA_TMR_F_IRQ_PEND /* SET input */
#define DMA_TMR_F_SET_TICKS     (1u << 2)
#define DMA_TMR_F_SET_SECS      (1u << 3)
#define DMA_TMR_FREQ            50u

typedef struct __attribute__((packed)) {
    uint8_t unit;
    uint8_t status;
    uint16_t bufaddr;
    uint32_t lba;
    uint8_t media_id;
    uint8_t dev_attr;
    uint8_t spt;
    uint8_t flags;
} dma_disk_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t features;
    uint8_t clkdiv;
    uint8_t base_clkdiv;
    uint16_t cpukhz;
    uint8_t uart_baud[2]; /* RomWBW baud code or 0xff for an unlisted rate */
    uint8_t nvram_size;
    uint8_t reserved;
} dma_sys_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t uart;
    uint8_t baud_code;
    uint8_t reserved;
} dma_baud_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t argc;
    uint16_t bufaddr;
    uint16_t maxlen;
    uint16_t total_len;
} dma_args_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t bcd[7];
    uint8_t nvram_size;
} dma_rtc_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t index;
    uint8_t value;
    uint8_t size;
} dma_nvram_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t flags;
    uint8_t tickfreq;
    uint8_t subtick;
    uint32_t ticks;
    uint32_t secs;
} dma_timer_mailbox_t;

typedef struct __attribute__((packed)) {
    uint8_t status;
    uint8_t chip;
    uint8_t reg;
    uint8_t value;
} dma_iox_mailbox_t;

_Static_assert(sizeof(dma_disk_mailbox_t) == 12, "dma_disk_mailbox_t size");
_Static_assert(sizeof(dma_sys_mailbox_t) == 10, "dma_sys_mailbox_t size");
_Static_assert(sizeof(dma_baud_mailbox_t) == 4, "dma_baud_mailbox_t size");
_Static_assert(sizeof(dma_args_mailbox_t) == 8, "dma_args_mailbox_t size");
_Static_assert(sizeof(dma_rtc_mailbox_t) == 9, "dma_rtc_mailbox_t size");
_Static_assert(sizeof(dma_nvram_mailbox_t) == 4, "dma_nvram_mailbox_t size");
_Static_assert(sizeof(dma_timer_mailbox_t) == 12, "dma_timer_mailbox_t size");
_Static_assert(sizeof(dma_iox_mailbox_t) == 4, "dma_iox_mailbox_t size");

uint8_t dma_reset(void);
void dma_command(uint8_t data);

void dma_on_z80_start(void);
void dma_set_prg_args(uint8_t argc, char* const argv[]);
void dma_clear_prg_args(void);

void dma_timer_tick_100hz(void);
void dma_timer_reset(void);
uint8_t dma_timer_irq_pending(void);

#endif
