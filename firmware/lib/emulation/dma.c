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
 * @brief Port 07h DMA dispatch, and the 50 Hz guest timer.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "avr_atomic.h"
#include "avr_spi.h"
#include "avr_uart.h"
#include "bus.h"
#include "compiler.h"
#include "harvard.h"
#include "io.h"
#include "mcp23s17.h"
#include "memory.h"
#if FEAT_RTC
#include "rtc.h"
#endif

#include "acia.h"
#include "control.h"
#include "dma.h"

/** @brief RomWBW baud rates indexed by the five-bit SER_BAUD code.
 * The low nibble X and high bit Y encode 75 times 2^X times 3^Y.
 */
static const uint32_t baud_table[32] PROGMEM = {
    75UL, 150UL, 300UL, 600UL, 1200UL, 2400UL, 4800UL, 9600UL,
    19200UL, 38400UL, 76800UL, 153600UL, 307200UL, 614400UL, 1228800UL, 2457600UL,
    225UL, 450UL, 900UL, 1800UL, 3600UL, 7200UL, 14400UL, 28800UL,
    57600UL, 115200UL, 230400UL, 460800UL, 921600UL, 1843200UL, 3686400UL, 7372800UL
};

/** @brief Opcode latched until the AVR takes the bus. */
static uint8_t pending_command;
/** @brief Shared by all services until Z80 reset or a complete SET_MB. */
static uint16_t mailbox_addr = DMA_MAILBOX_ADDR;
/** @brief Address bytes still expected after SET_MB. Zero selects opcode decoding. */
static uint8_t address_bytes;
/** @brief First address byte, held until the high byte arrives. */
static uint8_t address_low;
/** @brief Reference clock divisor captured when normal guest execution starts. */
static uint8_t base_clkdiv = 2;
/** @brief Number of borrowed launch strings, including the program name. */
static uint8_t prg_argc;
/** @brief Borrowed launch strings available until the monitor clears the registration. */
static char* const* prg_argv;

static volatile uint8_t tmr_subtick; /**< Ticks elapsed in this second. */
#if FEAT_TIMER_IRQ
static volatile uint8_t tmr_irq_flags; /**< IRQ enable and pending bits. */
#endif
static volatile uint32_t tmr_ticks, /**< Free-running tick count shared by DMA and byte I/O. */
    tmr_secs;                       /**< Free-running seconds count, read atomically by DMA. */

void dma_on_z80_start(void)
{
    uint8_t div = get_clkdiv();
    base_clkdiv = div >= 2 ? div : 2;
    dma_timer_reset();
}

void dma_set_prg_args(uint8_t argc, char* const argv[])
{
    prg_argc = argc;
    prg_argv = argv;
}

void dma_clear_prg_args(void)
{
    prg_argc = 0;
    prg_argv = NULL;
}

/** @brief Find the RomWBW code for a UART's configured rate.
 * @param uart Physical UART number.
 * @return Five-bit rate code, or FFh for a rate outside the table.
 */
static uint8_t uart_baud_code(uint8_t uart)
{
    uint32_t baud = uart_get_baud(uart);
    for (uint8_t code = 0; code < sizeof baud_table / sizeof baud_table[0]; code++)
        if (pgm_read_dword(&baud_table[code]) == baud)
            return code;
    return 0xff;
}

/** @brief Fill the current system-information reply.
 * @param[out] mb Reply buffer to fill.
 * @param status Result for the operation that requested the snapshot.
 */
static void populate_sys_info(dma_sys_mailbox_t* mb, uint8_t status)
{
    uint8_t div = get_clkdiv();
    uint8_t feat = DMA_SYS_FEAT_CLKDIV | DMA_SYS_FEAT_UART | DMA_SYS_FEAT_TIMER |
                   DMA_SYS_FEAT_FAT | DMA_SYS_FEAT_SET_MB | DMA_SYS_FEAT_CTRL;
#if FEAT_SIMH_FLOPPY
    if (iorq_port_enabled(DISK_BASE))
        feat |= DMA_SYS_FEAT_SIMH_FLOPPY;
#endif
    uint8_t nvr = 0;
#if FEAT_RTC
    feat |= DMA_SYS_FEAT_WBWRTC;
    nvr = rtc_nvram_size();
#endif
    mb->status = status;
    mb->features = feat;
    mb->clkdiv = div;
    mb->base_clkdiv = base_clkdiv;
    mb->cpukhz = (uint16_t)((F_CPU / 1000UL) / (div ? div : 2));
    mb->uart_baud[0] = uart_baud_code(0);
    mb->uart_baud[1] = uart_baud_code(1);
    mb->nvram_size = nvr;
    mb->acia_routes = iorq_port_enabled(ACIA_BASE) ? acia_routes() : 0;
}

/** @brief Drain UART TX queues and attempt to apply a requested baud code.
 * @param[in,out] mb Requested UART/code and resulting status/code.
 */
static void handle_set_baud(dma_baud_mailbox_t* mb)
{
    mb->reserved = 0;
    if (mb->uart > 1) {
        mb->status = DMA_ST_RANGE;
        return;
    }
    uint8_t code = mb->baud_code & 0x1fu;
    uart_flush();
    if (uart_init(mb->uart, pgm_read_dword(&baud_table[code]))) {
        mb->baud_code = code;
        mb->status = DMA_ST_OK;
    } else {
        mb->baud_code = uart_baud_code(mb->uart);
        mb->status = DMA_ST_RANGE;
    }
}

/** @brief Check a nonempty transfer against the active mailbox and end of RAM.
 * @param addr First byte of the guest buffer.
 * @param len Transfer length in bytes.
 * @return True if the entire buffer is available.
 */
static bool buffer_fits(uint16_t addr, uint16_t len)
{
    if (addr < mailbox_addr)
        return len <= mailbox_addr - addr;
    return addr - mailbox_addr >= DMA_MAILBOX_SIZE && addr <= UINT16_MAX - (len - 1u);
}

/** @brief Copy NUL-terminated launcher strings after validating the entire destination.
 * @param[in,out] mb Guest buffer request, with count, required size, and status returned.
 */
static void handle_get_args(dma_args_mailbox_t* mb)
{
    /* Include a NUL for each string. The monitor limits the entire command line. */
    uint16_t total = 0;
    for (uint8_t i = 0; i < prg_argc; i++)
        total += (uint16_t)strlen(prg_argv[i]) + 1u;

    mb->argc = prg_argc;
    mb->total_len = total;
    if (total == 0) {
        mb->status = DMA_ST_OK;
        return;
    }
    if (total > mb->maxlen || !buffer_fits(mb->bufaddr, total)) {
        mb->status = DMA_ST_RANGE;
        return;
    }

    uint16_t dst = mb->bufaddr;
    for (uint8_t i = 0; i < prg_argc; i++) {
        uint16_t len = (uint16_t)strlen(prg_argv[i]) + 1u;
        mem_write16(dst, prg_argv[i], len);
        dst += len;
    }
    mb->status = DMA_ST_OK;
}

/** @brief Service BCD time or NVRAM with the selected RTC backend.
 * @param cmd RTC time or NVRAM opcode.
 * @param[in,out] rmb Time mailbox used by time opcodes.
 * @param[in,out] nmb Byte mailbox used by NVRAM opcodes.
 * Builds without RTC return zero capacity and DMA_ST_NOMEDIA.
 */
static void handle_rtc_op(uint8_t cmd, dma_rtc_mailbox_t* rmb, dma_nvram_mailbox_t* nmb)
{
#if FEAT_RTC
    uint8_t size = rtc_nvram_size();
    if (cmd <= DMA_CMD_RTC_SET_TIME) {
        if (cmd == DMA_CMD_RTC_GET_TIME)
            rtc_get(&rmb->time);
        else
            rtc_set(&rmb->time);
        rmb->nvram_size = size;
        rmb->status = DMA_ST_OK;
    } else {
        nmb->size = size;
        if (nmb->index >= size) {
            if (cmd == DMA_CMD_RTC_NVRAM_READ)
                nmb->value = 0xff;
            nmb->status = DMA_ST_RANGE;
            return;
        }
        if (cmd == DMA_CMD_RTC_NVRAM_READ)
            nmb->value = rtc_nvram_read(nmb->index);
        else
            rtc_nvram_write(nmb->index, nmb->value);
        nmb->status = DMA_ST_OK;
    }
#else
    if (cmd <= DMA_CMD_RTC_SET_TIME) {
        if (cmd == DMA_CMD_RTC_GET_TIME)
            memset(&rmb->time, 0, sizeof rmb->time);
        rmb->nvram_size = 0;
        rmb->status = DMA_ST_NOMEDIA;
    } else {
        nmb->size = 0;
        if (cmd == DMA_CMD_RTC_NVRAM_READ)
            nmb->value = 0xff;
        nmb->status = DMA_ST_NOMEDIA;
    }
#endif
}

/** @brief Exchange a complete SPI message under one chip select.
 * @param mb Header, clock and in-place buffer.
 * @return DMA status. Rejected requests leave the buffer and pins untouched.
 */
static NOINLINE uint8_t spi_xfer(const dma_spi_mailbox_t* mb)
{
    uint8_t chip = mb->chip;
    uint16_t len = mb->len ? mb->len : DMA_SPI_MAX_LEN;
    if (!(chip & 1) || chip > 7 || mb->header < 1 || mb->header > 4 ||
        (mb->flags & ~DMA_SPI_F_FAST) || !buffer_fits(mb->bufaddr, len))
        return DMA_ST_RANGE;

#ifdef IOX_SPI_MASKS
    uint8_t pins = iox_reserved_pins(chip);
    uint8_t pin = 0x10u << (mb->header - 1);
    if (!(pins & pin))
        return DMA_ST_NOMEDIA;

    // Guest memory access also uses the SPI bus for the onboard expander.
    uint8_t bytes[DMA_SPI_MAX_LEN];
    mem_read16(mb->bufaddr, bytes, len);
    uint8_t idle = iox_read(chip, OLATB) | pins;
    // Releasing IOXCS returns the decoder to AUXCS2 and asserts the header.
    iox_write(chip, OLATB, idle & ~pin);
    if (!(mb->flags & DMA_SPI_F_FAST))
        spi_speed(SPI_SLOW);
    for (uint16_t i = 0; i < len; i++)
        bytes[i] = spi_exchange(bytes[i]);
    if (!(mb->flags & DMA_SPI_F_FAST))
        spi_speed(SPI_FAST);
    iox_write(chip, OLATB, idle);
    mem_write16(mb->bufaddr, bytes, len);
    return DMA_ST_OK;
#else
    return DMA_ST_NOMEDIA;
#endif
}

/** @brief Update and snapshot timer state in one interrupt-masked section.
 * @param cmd Timer GET or SET opcode.
 * @param[in,out] mb Optional selected updates, then a complete timer snapshot.
 */
static void handle_timer_op(uint8_t cmd, dma_timer_mailbox_t* mb)
{
    AVR_ATOMIC_BLOCK {
        if (cmd == DMA_CMD_SYS_SET_TIMER) {
            if (mb->flags & DMA_TMR_F_SET_TICKS)
                tmr_ticks = mb->ticks;
            if (mb->flags & DMA_TMR_F_SET_SECS) {
                tmr_secs = mb->secs;
                tmr_subtick = 0;
            }
#if FEAT_TIMER_IRQ
            /* New enable state and any pending bit preserved from the previous state. */
            uint8_t irq = mb->flags & DMA_TMR_F_IRQ_EN;
            if (irq && !(mb->flags & DMA_TMR_F_IRQ_ACK))
                irq |= tmr_irq_flags & DMA_TMR_F_IRQ_PEND;
            tmr_irq_flags = irq;
#endif
        }
        mb->ticks = tmr_ticks;
        mb->secs = tmr_secs;
        mb->subtick = tmr_subtick;
#if FEAT_TIMER_IRQ
        mb->flags = tmr_irq_flags;
#else
        mb->flags = 0;
#endif
    }
    mb->status = DMA_ST_OK;
    mb->tickfreq = DMA_TMR_FREQ;
}

#if FEAT_ROMWBW
/** @brief Stage one 512-byte block between the image and the current guest mapping.
 * @param mb Disk request through the LBA field.
 * @param writing Nonzero to write from guest RAM to the image.
 * @return DMA status. Failed reads leave the guest data buffer untouched.
 */
static NOINLINE uint8_t block_io(const dma_disk_mailbox_t* mb, bool writing)
{
    if (!buffer_fits(mb->bufaddr, DISKIMG_BLOCK_SIZE))
        return DMA_ST_RANGE;

    /* One sector of AVR scratch used in either direction. */
    uint8_t secbuf[DISKIMG_BLOCK_SIZE];
    if (writing) {
        mem_read16(mb->bufaddr, secbuf, sizeof secbuf);
        return diskimg_write_block(mb->unit, mb->lba, secbuf);
    }
    uint8_t st = diskimg_read_block(mb->unit, mb->lba, secbuf);
    if (st == DMA_ST_OK)
        mem_write16(mb->bufaddr, secbuf, sizeof secbuf);
    return st;
}
#endif

/** @brief Report block geometry and clear it when the slot has no block media.
 * @param[in,out] mb Unit number and disk information reply.
 */
static void handle_disk_info(dma_disk_mailbox_t* mb)
{
#if FEAT_ROMWBW
    const diskimg_slot_t* s = diskimg_get(mb->unit);
    if (diskimg_is_block(s)) {
        mb->lba = s->blocks;
        mb->media_id = s->media_id;
        mb->dev_attr = s->dev_attr;
        mb->spt = s->spt;
        mb->flags = s->readonly ? DMA_DISK_FLAG_RO : 0;
        if (s->automatic)
            mb->flags |= DMA_DISK_FLAG_AUTO;
        mb->status = DMA_ST_OK;
        return;
    }
#endif
    mb->lba = 0;
    mb->media_id = DISKIMG_MID_NONE;
    mb->dev_attr = 0;
    mb->spt = 0;
    mb->flags = 0;
    mb->status = DMA_ST_NOMEDIA;
}

/** @brief Report the current byte length, including any partial final sector.
 * @param[in,out] mb Unit number and raw floppy information reply.
 */
static void handle_floppy_info(dma_disk_mailbox_t* mb)
{
    const diskimg_slot_t* s = FEAT_SIMH_FLOPPY ? diskimg_get(mb->unit) : NULL;
    if (s && s->mounted && (s->format == DISKIMG_FMT_SIMH || s->format == DISKIMG_FMT_ALTAIR)) {
        mb->lba = f_size(&s->fp);
        mb->flags = s->readonly ? DMA_DISK_FLAG_RO : 0;
        mb->status = DMA_ST_OK;
    } else {
        mb->status = DMA_ST_NOMEDIA;
    }
}

/** @brief Select the fixed wire layout for a command handled here.
 * @param cmd Opcode after routing BDOS and native FAT requests.
 * @return Mailbox length in bytes. Unknown commands use the disk layout.
 */
static uint8_t mailbox_size(uint8_t cmd)
{
    _Static_assert(DMA_CMD_SYS_INFO == 0x10 && DMA_CMD_SYS_SET_CLKDIV == 0x11 &&
                   DMA_CMD_SYS_SET_BAUD == 0x12 && DMA_CMD_SYS_GET_ARGS == 0x13 &&
                   DMA_CMD_SYS_GET_TIMER == 0x16 && DMA_CMD_SYS_SET_TIMER == 0x17 &&
                   DMA_CMD_RTC_GET_TIME == 0x20 && DMA_CMD_RTC_SET_TIME == 0x21 &&
                   DMA_CMD_RTC_NVRAM_READ == 0x22 && DMA_CMD_RTC_NVRAM_WRITE == 0x23,
                   "mailbox_size table must match DMA command IDs");
    /* Fixed wire sizes for opcodes 10h through 23h. */
    static const uint8_t sizes[DMA_CMD_RTC_NVRAM_WRITE - DMA_CMD_SYS_INFO + 1] PROGMEM = {
        sizeof(dma_sys_mailbox_t),   /* 10h SYS_INFO */
        sizeof(dma_sys_mailbox_t),   /* 11h SYS_SET_CLKDIV */
        sizeof(dma_baud_mailbox_t),  /* 12h SYS_SET_BAUD */
        sizeof(dma_args_mailbox_t),  /* 13h SYS_GET_ARGS */
        sizeof(dma_disk_mailbox_t),  /* 14h unused */
        sizeof(dma_disk_mailbox_t),  /* 15h unused */
        sizeof(dma_timer_mailbox_t), /* 16h SYS_GET_TIMER */
        sizeof(dma_timer_mailbox_t), /* 17h SYS_SET_TIMER */
        sizeof(dma_disk_mailbox_t),  /* 18h retired */
        sizeof(dma_disk_mailbox_t),  /* 19h retired */
        sizeof(dma_disk_mailbox_t),  /* 1Ah SET_MB */
        sizeof(dma_disk_mailbox_t),  /* 1Bh unused */
        sizeof(dma_disk_mailbox_t),  /* 1Ch unused */
        sizeof(dma_disk_mailbox_t),  /* 1Dh unused */
        sizeof(dma_disk_mailbox_t),  /* 1Eh unused */
        sizeof(dma_disk_mailbox_t),  /* 1Fh unused */
        sizeof(dma_rtc_mailbox_t),   /* 20h RTC_GET_TIME */
        sizeof(dma_rtc_mailbox_t),   /* 21h RTC_SET_TIME */
        sizeof(dma_nvram_mailbox_t), /* 22h RTC_NVRAM_READ */
        sizeof(dma_nvram_mailbox_t), /* 23h RTC_NVRAM_WRITE */
    };
    if (cmd < DMA_CMD_SYS_INFO || cmd > DMA_CMD_RTC_NVRAM_WRITE)
        return sizeof(dma_disk_mailbox_t);
    return pgm_read_byte(&sizes[cmd - DMA_CMD_SYS_INFO]);
}

/** @brief Service one synchronous request while the AVR owns the Z80 bus. */
static void execute(void)
{
    uint8_t cmd = pending_command;
    if (cmd == DMA_CMD_BDOS) {
#if FEAT_CPM_FAT
        bdos_execute(mailbox_addr);
#else
        /* Result 00FFh and zero directory bytes, including for a revision probe. */
        static const uint8_t unavailable[] PROGMEM = {0xff, 0, 0};
        mem_write_P(mailbox_addr + offsetof(bdos_mailbox_t, ret), unavailable, sizeof unavailable);
#endif
        return;
    }
    if (cmd >= FAT_CMD_OPEN && cmd <= FAT_CMD_GETFREE) {
        fat_execute(mailbox_addr, cmd);
        return;
    }

    union {
        dma_disk_mailbox_t disk;
        dma_sys_mailbox_t sys;
        dma_baud_mailbox_t baud;
        dma_args_mailbox_t args;
        dma_rtc_mailbox_t rtc;
        dma_nvram_mailbox_t nvram;
        dma_spi_mailbox_t spi;
        dma_timer_mailbox_t timer;
    } mb;

    /* Block requests end at the LBA. Only status changes in the mailbox. */
    if (cmd == DMA_CMD_DISK_READ || cmd == DMA_CMD_DISK_WRITE) {
#if FEAT_ROMWBW
        mem_read16(mailbox_addr, &mb.disk, offsetof(dma_disk_mailbox_t, media_id));
        mb.disk.status = block_io(&mb.disk, cmd == DMA_CMD_DISK_WRITE);
#else
        mb.disk.status = DMA_ST_NOMEDIA;
#endif
        mem_write16(mailbox_addr + offsetof(dma_disk_mailbox_t, status),
                    &mb.disk.status, sizeof mb.disk.status);
        return;
    }

    if (cmd == DMA_CMD_SPI_XFER) {
        mem_read16(mailbox_addr, &mb.spi, sizeof mb.spi);
        mb.spi.status = spi_xfer(&mb.spi);
        mem_write16(mailbox_addr + offsetof(dma_spi_mailbox_t, status),
                    &mb.spi.status, sizeof mb.spi.status);
        return;
    }

    uint8_t size = mailbox_size(cmd);
    if (cmd != DMA_CMD_SYS_GET_TIMER && cmd != DMA_CMD_SYS_INFO && cmd != DMA_CMD_RTC_GET_TIME)
        mem_read16(mailbox_addr, &mb, size);

    switch (cmd) {
    case DMA_CMD_SYS_INFO:
        populate_sys_info(&mb.sys, DMA_ST_OK);
        break;
    case DMA_CMD_SYS_SET_CLKDIV:
        if (mb.sys.clkdiv < 2) {
            populate_sys_info(&mb.sys, DMA_ST_RANGE);
        } else {
            set_clkdiv(mb.sys.clkdiv);
            clk_run();
            populate_sys_info(&mb.sys, DMA_ST_OK);
        }
        break;
    case DMA_CMD_SYS_SET_BAUD:
        handle_set_baud(&mb.baud);
        break;
    case DMA_CMD_SYS_GET_ARGS:
        handle_get_args(&mb.args);
        break;
    case DMA_CMD_SYS_GET_TIMER:
    case DMA_CMD_SYS_SET_TIMER:
        handle_timer_op(cmd, &mb.timer);
        break;
    case DMA_CMD_RTC_GET_TIME:
    case DMA_CMD_RTC_SET_TIME:
    case DMA_CMD_RTC_NVRAM_READ:
    case DMA_CMD_RTC_NVRAM_WRITE:
        handle_rtc_op(cmd, &mb.rtc, &mb.nvram);
        break;
    case DMA_CMD_DISK_INIT:
        mb.disk.flags = FEAT_ROMWBW ? diskimg_init() : 0;
        mb.disk.status = DMA_ST_OK;
        break;
    case DMA_CMD_DISK_INFO:
        handle_disk_info(&mb.disk);
        break;
    case DMA_CMD_FLOPPY_INFO:
        handle_floppy_info(&mb.disk);
        break;
    default:
        mb.disk.status = DMA_ST_IO;
        break;
    }

    mem_write16(mailbox_addr, &mb, size);
}

uint8_t dma_probe(void)
{
    return DMA_MAGIC;
}

void dma_mailbox_reset(void)
{
    mailbox_addr = DMA_MAILBOX_ADDR;
    address_bytes = 0;
}

uint16_t dma_mailbox_address(void)
{
    return mailbox_addr;
}

NOINLINE void dma_command(uint8_t data)
{
    /* Address bytes are data even when they match an opcode. */
    if (address_bytes) {
        if (--address_bytes) {
            address_low = data;
        } else {
            uint16_t addr = ((uint16_t)data << 8) | address_low;
            if (addr <= UINT16_MAX - (DMA_MAILBOX_SIZE - 1))
                mailbox_addr = addr;
        }
        return;
    }
    if (data == DMA_CMD_SET_MB) {
        address_bytes = 2;
        return;
    }
    pending_command = data;
    iorq_schedule_dma(execute);
}

void dma_timer_tick_100hz(void)
{
    /* ISR phase bit that selects every second 100 Hz callback. */
    static uint8_t tmr_div;
    tmr_div ^= 1;
    if (!tmr_div) {
        tmr_ticks++;
        if (++tmr_subtick >= DMA_TMR_FREQ) {
            tmr_subtick = 0;
            tmr_secs++;
        }
#if FEAT_TIMER_IRQ
        if (tmr_irq_flags & DMA_TMR_F_IRQ_EN)
            tmr_irq_flags |= DMA_TMR_F_IRQ_PEND;
#endif
    }
}

uint32_t dma_timer_ticks(void)
{
    uint32_t ticks;
    AVR_ATOMIC_BLOCK {
        ticks = tmr_ticks;
    }
    return ticks;
}

void dma_timer_reset(void)
{
#if FEAT_TIMER_IRQ
    tmr_irq_flags = 0;
#endif
}

uint8_t dma_timer_irq_pending(void)
{
#if FEAT_TIMER_IRQ
    return (tmr_irq_flags & DMA_TMR_F_IRQ_PEND) != 0;
#else
    return 0;
#endif
}
