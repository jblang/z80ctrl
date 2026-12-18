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
 * @file
 * @ingroup guest
 * @brief DMA mailbox layouts, command IDs, status codes, and timer calls.
 *
 * Wire addresses and counts are packed little-endian fields. Mailboxes
 * and secondary buffers stay within the 16-bit guest address space and
 * use the current bank mapping. See the
 * <a href="../../../docs/reference/dma-and-byte-io.md">DMA wire reference</a>
 * for opcode-specific buffer and result rules.
 */

#ifndef EMULATION_DMA_H
/** @brief Include guard for DMA wire declarations. */
#define EMULATION_DMA_H

#include <stdint.h>

#include "bdos.h"
#include "diskimg.h"
#include "fat.h"
#include "rtc.h"

/** @brief DMA ABI signature returned by port 07h. */
#define DMA_MAGIC               0xA5
/** @brief Reset address of the shared request and result area in mapped guest RAM. */
#define DMA_MAILBOX_ADDR        0xFEF0
/** @brief Bytes reserved for the largest request, including for smaller commands. */
#define DMA_MAILBOX_SIZE        12u

/** @brief Submit a standalone or exported-drive BDOS request. */
#define DMA_CMD_BDOS            0x50

/** @brief Refresh numbered images and return the mounted block-unit mask. */
#define DMA_CMD_DISK_INIT       0x00
/** @brief Query mounted 512-byte block media and geometry. */
#define DMA_CMD_DISK_INFO       0x01
/** @brief Read a 512-byte block into guest RAM. */
#define DMA_CMD_DISK_READ       0x02
/** @brief Write and sync a 512-byte block from guest RAM. */
#define DMA_CMD_DISK_WRITE      0x03
/** @brief Query a 137-byte-sector image, returning its byte length in lba. */
#define DMA_CMD_FLOPPY_INFO     0x04

/** @brief Read clock, UART, and feature information. */
#define DMA_CMD_SYS_INFO        0x10
/** @brief Set the clock divider and return current system information. */
#define DMA_CMD_SYS_SET_CLKDIV  0x11
/** @brief Set a physical UART rate from a RomWBW baud code. */
#define DMA_CMD_SYS_SET_BAUD    0x12
/** @brief Copy native launcher arguments to guest RAM. */
#define DMA_CMD_SYS_GET_ARGS    0x13
/** @brief Take a snapshot of the 50 Hz timer. */
#define DMA_CMD_SYS_GET_TIMER   0x16
/** @brief Update selected timer counters and IRQ state, then return a snapshot. */
#define DMA_CMD_SYS_SET_TIMER   0x17
/* 18h and 19h retired with programmable channels. */
/** @brief Select a mailbox with the next two port writes, low byte first. */
#define DMA_CMD_SET_MB          0x1A

/** @brief Read BCD time and NVRAM capacity. */
#define DMA_CMD_RTC_GET_TIME    0x20
/** @brief Set the RTC from BCD time. */
#define DMA_CMD_RTC_SET_TIME    0x21
/** @brief Read one RTC NVRAM byte. */
#define DMA_CMD_RTC_NVRAM_READ  0x22
/** @brief Write one RTC NVRAM byte. */
#define DMA_CMD_RTC_NVRAM_WRITE 0x23
/* 24h and 25h retired with direct expander access. */
/** @brief Exchange one buffer in place on an IOX SPI header. */
#define DMA_CMD_SPI_XFER        0x26
/** @brief Use the fast SPI clock instead of the slow clock. */
#define DMA_SPI_F_FAST          (1u << 0)
/** @brief Maximum bytes clocked under one header select. */
#define DMA_SPI_MAX_LEN         256u

/** @brief Command completed (00h). */
#define DMA_ST_OK               DISKIMG_OK
/** @brief I/O failure or unsupported opcode (01h). */
#define DMA_ST_IO               DISKIMG_ERR_IO
/** @brief Invalid value, address range, or block number (02h). */
#define DMA_ST_RANGE            DISKIMG_ERR_RANGE
/** @brief Write-protected media (03h). */
#define DMA_ST_RO               DISKIMG_ERR_RO
/** @brief Image absent or incompatible, or service disabled (04h). */
#define DMA_ST_NOMEDIA          DISKIMG_ERR_NOMEDIA

/** @brief Image is read-only. */
#define DMA_DISK_FLAG_RO        (1u << 0)
/** @brief Disk initialization mounted the numbered image. */
#define DMA_DISK_FLAG_AUTO  (1u << 1)

/** @brief Guest can set the clock divider. */
#define DMA_SYS_FEAT_CLKDIV     (1u << 0)
/** @brief Guest can set an AVR UART rate. */
#define DMA_SYS_FEAT_UART       (1u << 1)
/** @brief 50 Hz timer interface is present. */
#define DMA_SYS_FEAT_TIMER      (1u << 2)
/** @brief RTC and NVRAM support compiled in. */
#define DMA_SYS_FEAT_WBWRTC     (1u << 3)
/** @brief Native FAT interface is present. */
#define DMA_SYS_FEAT_FAT        (1u << 4)
/** @brief Altair 88-DISK controller is mapped at 08h–0Ah. */
#define DMA_SYS_FEAT_SIMH_FLOPPY     (1u << 5)
/** @brief Guest can relocate the shared mailbox with DMA_CMD_SET_MB. */
#define DMA_SYS_FEAT_SET_MB     (1u << 6)
/** @brief z80ctrl selector and data are the two ports immediately below DMA. */
#define DMA_SYS_FEAT_CTRL       (1u << 7)

/** @brief Desired timer IRQ enable on SET, current enable on return. */
#define DMA_TMR_F_IRQ_EN        (1u << 0)
/** @brief An enabled timer interrupt is pending on return. */
#define DMA_TMR_F_IRQ_PEND      (1u << 1)
/** @brief Clear a pending timer interrupt on SET. */
#define DMA_TMR_F_IRQ_ACK       DMA_TMR_F_IRQ_PEND
/** @brief Replace the total tick count on SET. */
#define DMA_TMR_F_SET_TICKS     (1u << 2)
/** @brief Replace seconds and zero the subtick on SET. */
#define DMA_TMR_F_SET_SECS      (1u << 3)
/** @brief Guest timer frequency in ticks per second. */
#define DMA_TMR_FREQ            50u

/** @brief Twelve-byte mailbox for disks and floppy image information.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t unit; /**< Input (+0). Mounted slot 0–7, ignored by initialization. */
    uint8_t status; /**< Output (+1). DMA_ST_* result. */
    /** Input (+2-3). Block buffer must fit in mapped RAM without overlapping
     * the active mailbox. The reset address allows buffers through FCF0h.
     */
    uint16_t bufaddr;
    /** Input/output (+4-7). Block number on read or write. Returns the block count for disk
     * info or image length in bytes for floppy info. */
    uint32_t lba;
    uint8_t media_id; /**< Output (+8). RomWBW media ID for disk info. */
    uint8_t dev_attr; /**< Output (+9). RomWBW HBIOS device attributes for disk info. */
    uint8_t spt; /**< Output (+10). Sectors per track for disk info. */
    uint8_t flags; /**< Output (+11). Mounted-unit mask for init, image flags for info. */
} dma_disk_mailbox_t;

/** @brief Ten-byte mailbox for system info and clock changes.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_* result. */
    uint8_t features; /**< Output (+1). DMA_SYS_FEAT_* capability bits. */
    /** Input/output (+2). Set supplies a divisor of at least two. Both calls return the current
     * divisor.
     */
    uint8_t clkdiv;
    uint8_t base_clkdiv; /**< Output (+3). Clock divisor captured at normal guest start. */
    uint16_t cpukhz; /**< Output (+4-5). Current Z80 clock in integer kHz. */
    /** Output (+6-7). RomWBW baud code for each UART, or FFh for an unlisted rate. */
    uint8_t uart_baud[2];
    uint8_t nvram_size; /**< Output (+8). RTC NVRAM capacity in bytes, zero without RTC. */
    uint8_t acia_routes; /**< Output (+9). Two bits per ACIA, see acia_routes(). */
} dma_sys_mailbox_t;

/** @brief Four-byte mailbox for setting a physical UART rate.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_OK or DMA_ST_RANGE. */
    uint8_t uart; /**< Input (+1). Physical UART 0 or 1. */
    /** Input/output (+2). Requested five-bit RomWBW code, then the applied code or current code
     * on rate rejection. */
    uint8_t baud_code;
    uint8_t reserved; /**< Output (+3). Reserved, zero. */
} dma_baud_mailbox_t;

/** @brief Eight-byte mailbox for native program arguments.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_OK or DMA_ST_RANGE. */
    uint8_t argc; /**< Output (+1). Number of argument strings. */
    uint16_t bufaddr; /**< Input (+2-3). The copied strings must avoid the shared mailbox. */
    uint16_t maxlen; /**< Input (+4-5). Destination capacity in bytes. */
    /** Output (+6-7). Required byte count including every string terminator.
     */
    uint16_t total_len;
} dma_args_mailbox_t;

/** @brief Nine-byte mailbox for RTC time access.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_OK or DMA_ST_NOMEDIA. */
    /** Input/output (+1-7). BCD year, month, day, hour, minute, second, weekday.
     * Set supplies the time. Get returns it. */
    rtc_time_t time;
    uint8_t nvram_size; /**< Output (+8). RTC NVRAM capacity in bytes. */
} dma_rtc_mailbox_t;

/** @brief Four-byte mailbox for byte access to RTC NVRAM.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_OK, DMA_ST_RANGE or DMA_ST_NOMEDIA. */
    uint8_t index; /**< Input (+1). Zero-based NVRAM byte index. */
    /** Input/output (+2). Write supplies the byte. Read returns the byte or FFh on failure.
     */
    uint8_t value;
    uint8_t size; /**< Output (+3). RTC NVRAM capacity in bytes. */
} dma_nvram_mailbox_t;

/** @brief Seven-byte mailbox for a full-duplex IOX SPI transaction.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t chip; /**< Input (+0). U2 address 1, 3, 5 or 7. */
    uint8_t status; /**< Output (+1). DMA_ST_OK, DMA_ST_RANGE or DMA_ST_NOMEDIA. */
    uint16_t bufaddr; /**< Input (+2-3). Transmit buffer replaced by the reply on success. */
    uint8_t header; /**< Input (+4). SPI header number 1–4. */
    uint8_t len; /**< Input (+5). Byte count 1–255, or zero for 256. */
    uint8_t flags; /**< Input (+6). Zero or DMA_SPI_F_FAST. */
} dma_spi_mailbox_t;

/** @brief Twelve-byte mailbox for setting and reading the guest timer.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status; /**< Output (+0). DMA_ST_OK for a completed timer operation. */
    /** Input/output (+1). Set supplies the IRQ enable, acknowledge, and counter selectors.
     * Both calls return the IRQ enable and pending bits. */
    uint8_t flags;
    uint8_t tickfreq; /**< Output (+2). Tick frequency, 50 Hz. */
    uint8_t subtick; /**< Output (+3). Ticks elapsed in this second, 0–49. */
    /** Input/output (+4-7). Set can replace total ticks. Both calls return the count modulo
     * 2^32.
     */
    uint32_t ticks;
    /** Input/output (+8-11). Set can replace seconds. Both calls return the count modulo 2^32.
     */
    uint32_t secs;
} dma_timer_mailbox_t;

_Static_assert(sizeof(dma_disk_mailbox_t) == DMA_MAILBOX_SIZE, "dma_disk_mailbox_t size");
_Static_assert(sizeof(dma_sys_mailbox_t) == 10, "dma_sys_mailbox_t size");
_Static_assert(sizeof(dma_baud_mailbox_t) == 4, "dma_baud_mailbox_t size");
_Static_assert(sizeof(dma_args_mailbox_t) == 8, "dma_args_mailbox_t size");
_Static_assert(sizeof(dma_rtc_mailbox_t) == 9, "dma_rtc_mailbox_t size");
_Static_assert(sizeof(dma_nvram_mailbox_t) == 4, "dma_nvram_mailbox_t size");
_Static_assert(sizeof(dma_spi_mailbox_t) == 7, "dma_spi_mailbox_t size");
_Static_assert(sizeof(dma_timer_mailbox_t) == 12, "dma_timer_mailbox_t size");

/** @brief Read the port 07h ABI signature without changing any guest state.
 * @return DMA_MAGIC.
 */
uint8_t dma_probe(void);
/** @brief Restore the default mailbox and cancel a partial selection on Z80 reset. */
void dma_mailbox_reset(void);
/** @brief Get the currently selected mailbox address in mapped guest RAM.
 * @return Address of the first byte, unchanged until a valid selection completes.
 */
uint16_t dma_mailbox_address(void);
/** @brief Decode a mailbox selection or schedule an ordinary command for bus acquisition.
 * @param data Opcode or address byte written to port 07h.
 */
void dma_command(uint8_t data);

/** @brief Capture the reference clock divisor and clear IRQ state at guest start. */
void dma_on_z80_start(void);
/** @brief Register the native launch arguments for SYS_GET_ARGS.
 * @param argc Count including the program name.
 * @param argv Borrowed argument vector and strings, valid until dma_clear_prg_args().
 */
void dma_set_prg_args(uint8_t argc, char* const argv[]);
/** @brief Drop all borrowed native launch arguments after the guest returns. */
void dma_clear_prg_args(void);

/** @brief Advance the guest timer on every second callback from the 100 Hz ISR.
 * Latches an IRQ when enabled. The run loop applies the pending state to /INT.
 */
void dma_timer_tick_100hz(void);
/** @brief Read the 32-bit guest tick count atomically without affecting IRQ state.
 * @return Current tick count modulo 2^32.
 */
uint32_t dma_timer_ticks(void);
/** @brief Disable and clear the timer interrupt while leaving counters running. */
void dma_timer_reset(void);
/** @brief Sample the timer's pending IRQ latch.
 * @return One for pending, or zero for idle.
 */
uint8_t dma_timer_irq_pending(void);

#endif
