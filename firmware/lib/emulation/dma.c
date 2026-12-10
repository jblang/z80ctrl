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
 * @brief Port 07h mailbox framing, DMA dispatch, and the 50 Hz guest timer.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "avr_atomic.h"
#include "avr_uart.h"
#include "bus.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"
#ifdef USE_RTC
#include "rtc.h"
#include "rtc_bcd.h"
#endif

#include "cpnet.h"
#include "mcp23s17.h"
#include "channel.h"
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

/** @brief Framing state shared across reads and writes to port 07h. */
static dma_mailbox_state_t dma_state;
/** @brief Reference clock divisor captured when normal guest execution starts. */
static uint8_t base_clkdiv = 2;
/** @brief Number of borrowed launch strings, including the program name. */
static uint8_t prg_argc;
/** @brief Borrowed launch strings available until the monitor clears the registration. */
static char* const* prg_argv;

static volatile uint8_t tmr_subtick, /**< Ticks elapsed in this second. */
    tmr_irq_flags;                  /**< IRQ enable and pending bits. */
static volatile uint32_t tmr_ticks, /**< Free-running tick count, read atomically by DMA. */
    tmr_secs;                       /**< Free-running seconds count, read atomically by DMA. */

void dma_on_z80_start(void)
{
    /* Configured divisor, normalized to two for the baseline or frequency calculation. */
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
    /* Physical rate to look up in the flash table. */
    uint32_t baud = uart_get_baud(uart);
    /* code walks the RomWBW lookup table in protocol order. */
    for (uint8_t code = 0; code < 32; code++)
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
    /* Configured divisor, normalized to two for the baseline or frequency calculation. */
    uint8_t div = get_clkdiv();
    /* Capabilities always available, plus RTC if compiled in. */
    uint8_t feat = DMA_SYS_FEAT_CLKDIV | DMA_SYS_FEAT_UART | DMA_SYS_FEAT_TIMER | DMA_SYS_FEAT_FAT;
    /* RTC capacity, initially zero for a build without one. */
    uint8_t nvr = 0;
#ifdef USE_RTC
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
    mb->reserved = 0;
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
    /* Validated physical UART number. */
    uint8_t u = mb->uart;
    /* Only the low five bits select a RomWBW rate. */
    uint8_t code = mb->baud_code & 0x1fu;
    uart_flush();
    if (uart_init(u, pgm_read_dword(&baud_table[code]))) {
        mb->baud_code = code;
        mb->status = DMA_ST_OK;
    } else {
        mb->baud_code = uart_baud_code(u);
        mb->status = DMA_ST_RANGE;
    }
}

/** @brief Copy NUL-terminated launcher strings after validating the entire destination.
 * @param[in,out] mb Guest buffer request, with count, required size, and status returned.
 */
static void handle_get_args(dma_args_mailbox_t* mb)
{
    /* Count all argument bytes, including one NUL per string. i indexes each string. */
    uint16_t total = 0;
    for (uint8_t i = 0; i < prg_argc; i++)
        total += (uint16_t)strlen(prg_argv[i]) + 1u;

    mb->argc = prg_argc;
    mb->total_len = total;
    if (total == 0) {
        mb->status = DMA_ST_OK;
        return;
    }
    if (total > mb->maxlen || (uint32_t)mb->bufaddr + total > 0x10000UL) {
        mb->status = DMA_ST_RANGE;
        return;
    }

    /* Guest write cursor. i selects each string and len includes its NUL. */
    uint16_t dst = mb->bufaddr;
    for (uint8_t i = 0; i < prg_argc; i++) {
        uint16_t len = (uint16_t)strlen(prg_argv[i]) + 1u;
        mem_write(dst, prg_argv[i], len);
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
#ifdef USE_RTC
    /* RTC NVRAM capacity returned and used to bound the index. */
    uint8_t size = rtc_nvram_size();
    if (cmd == DMA_CMD_RTC_GET_TIME) {
        /* RTC date read using the driver's native decimal fields. */
        struct tm t = { 0 };
        rtc_get_date(&t);
        /* Decimal time fields in wire order. i selects each field for BCD conversion. */
        const uint8_t raw[7] = {
            (uint8_t)(t.tm_year % 100), (uint8_t)t.tm_mon, (uint8_t)t.tm_mday,
            (uint8_t)t.tm_hour, (uint8_t)t.tm_min, (uint8_t)t.tm_sec, (uint8_t)t.tm_wday
        };
        for (uint8_t i = 0; i < 7; i++)
            rmb->bcd[i] = rtc_to_bcd(raw[i]);
        rmb->nvram_size = size;
        rmb->status = DMA_ST_OK;
    } else if (cmd == DMA_CMD_RTC_SET_TIME) {
        /* Decoded decimal fields. i selects the BCD field to decode. */
        uint8_t d[7];
        for (uint8_t i = 0; i < 7; i++)
            d[i] = rtc_from_bcd(rmb->bcd[i]);
        /* Reassembled date for the RTC driver. */
        struct tm t = {
            .tm_year = d[0], .tm_mon = d[1], .tm_mday = d[2],
            .tm_hour = d[3], .tm_min = d[4], .tm_sec = d[5], .tm_wday = d[6]
        };
        rtc_set_date(&t);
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
            memset(rmb->bcd, 0, sizeof rmb->bcd);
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

/** @brief Read or write a BANK=0 expander register.
 * @param cmd Direct IOX read or write opcode.
 * @param[in,out] mb Chip/register selector and byte/status fields.
 */
static __attribute__((noinline)) void handle_iox_op(uint8_t cmd, dma_iox_mailbox_t* mb)
{
    if (mb->chip < 1 || mb->chip > 7 || mb->reg > OLATB) {
        mb->status = DMA_ST_RANGE;
        return;
    }
    if (cmd == DMA_CMD_IOX_READ)
        mb->value = iox_read(mb->chip, mb->reg);
    else
        iox_write(mb->chip, mb->reg, mb->value);
    mb->status = DMA_ST_OK;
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
            /* New enable state and any pending bit preserved from the previous state. */
            uint8_t irq = mb->flags & DMA_TMR_F_IRQ_EN;
            if (irq && !(mb->flags & DMA_TMR_F_IRQ_ACK))
                irq |= tmr_irq_flags & DMA_TMR_F_IRQ_PEND;
            tmr_irq_flags = irq;
        }
        mb->ticks = tmr_ticks;
        mb->secs = tmr_secs;
        mb->subtick = tmr_subtick;
        mb->flags = tmr_irq_flags;
    }
    mb->status = DMA_ST_OK;
    mb->tickfreq = DMA_TMR_FREQ;
}

/** @brief Stage one 512-byte block between the image and the current guest mapping.
 * @param unit Mounted image slot.
 * @param lba Guest block address passed to the disk image layer.
 * @param bufaddr Guest address with room through the end of the block.
 * @param writing Nonzero to write from guest RAM to the image.
 * @return DMA status. Failed reads leave the guest data buffer untouched.
 */
static __attribute__((noinline)) uint8_t block_io(
    uint8_t unit, uint32_t lba, uint16_t bufaddr, uint8_t writing)
{
    if (bufaddr > 0xFE00u)
        return DMA_ST_RANGE;

    /* One sector of AVR scratch used in either direction. */
    uint8_t secbuf[DISKIMG_BLOCK_SIZE];
    if (writing) {
        mem_read(bufaddr, secbuf, sizeof secbuf);
        return diskimg_write_block(unit, lba, secbuf);
    }
    /* Image read status used to decide whether data can be copied to the guest. */
    uint8_t st = diskimg_read_block(unit, lba, secbuf);
    if (st == DMA_ST_OK)
        mem_write(bufaddr, secbuf, sizeof secbuf);
    return st;
}

/** @brief Run the framed command while the AVR owns the Z80 bus.
 * CP/NET packet, BDOS, and FAT commands validate their own mailboxes.
 * For the other opcodes, validate the size before accessing the current guest mapping.
 * Write the result back before the dispatcher releases the bus.
 */
static void execute(void)
{
    /* Opcode captured by the port framing code. */
    uint8_t cmd = dma_state.command;
    if (cmd == CPNET_DMA_SEND) {
        cpnet_dma_send(dma_state.addr);
        return;
    }
    if (cmd == CPNET_DMA_RECV) {
        cpnet_dma_recv(dma_state.addr);
        return;
    }
    if (cmd == BDOS_CMD) {
        bdos_execute(dma_state.addr);
        return;
    }
    if (cmd >= FAT_CMD_OPEN && cmd <= FAT_CMD_GETFREE) {
        fat_execute(dma_state.addr, cmd);
        return;
    }

    /* mb stores the complete request and response for the selected fixed mailbox. */
    union {
        dma_disk_mailbox_t disk; /* 512-byte block and 137-byte floppy operations. */
        dma_sys_mailbox_t sys; /* System information and clock divider. */
        dma_baud_mailbox_t baud; /* UART rate changes. */
        dma_args_mailbox_t args; /* Native launch argument retrieval. */
        cpnet_mount_mailbox_t net; /* CP/NET export configuration. */
        dma_rtc_mailbox_t rtc; /* RTC time. */
        dma_nvram_mailbox_t nvram; /* RTC byte storage. */
        dma_timer_mailbox_t timer; /* 50 Hz timer. */
        channel_mailbox_t chan; /* Byte channel binding. */
        dma_iox_mailbox_t iox; /* Direct expander register access. */
    } mb;

    /* Number of bytes in the selected wire layout. */
    uint8_t sz;
    switch (cmd) {
    case DMA_CMD_SYS_INFO:
    case DMA_CMD_SYS_SET_CLKDIV:
        sz = sizeof mb.sys;
        break;
    case DMA_CMD_SYS_SET_BAUD:
    case DMA_CMD_RTC_NVRAM_READ:
    case DMA_CMD_RTC_NVRAM_WRITE:
        sz = sizeof mb.baud;
        break;
    case DMA_CMD_SYS_GET_ARGS:
        sz = sizeof mb.args;
        break;
    case DMA_CMD_NET_MOUNT:
    case DMA_CMD_NET_INFO:
        sz = sizeof mb.net;
        break;
    case DMA_CMD_SYS_GET_TIMER:
    case DMA_CMD_SYS_SET_TIMER:
        sz = sizeof mb.timer;
        break;
    case DMA_CMD_CHAN_CFG:
    case DMA_CMD_CHAN_INFO:
        sz = sizeof mb.chan;
        break;
    case DMA_CMD_IOX_READ:
    case DMA_CMD_IOX_WRITE:
        sz = sizeof mb.iox;
        break;
    case DMA_CMD_RTC_GET_TIME:
    case DMA_CMD_RTC_SET_TIME:
        sz = sizeof mb.rtc;
        break;
    default:
        sz = sizeof mb.disk;
        break;
    }

    if ((uint32_t)dma_state.addr + sz > 0x10000UL)
        return;
    if (cmd != DMA_CMD_SYS_GET_TIMER)
        mem_read(dma_state.addr, &mb, sz);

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
    case DMA_CMD_NET_MOUNT:
        cpnet_dma_mount(&mb.net);
        break;
    case DMA_CMD_NET_INFO:
        cpnet_dma_info(&mb.net);
        break;
    case DMA_CMD_SYS_GET_TIMER:
    case DMA_CMD_SYS_SET_TIMER:
        handle_timer_op(cmd, &mb.timer);
        break;
    case DMA_CMD_CHAN_CFG:
        channel_cfg(&mb.chan);
        break;
    case DMA_CMD_CHAN_INFO:
        channel_info(&mb.chan);
        break;
    case DMA_CMD_IOX_READ:
    case DMA_CMD_IOX_WRITE:
        handle_iox_op(cmd, &mb.iox);
        break;
    case DMA_CMD_RTC_GET_TIME:
    case DMA_CMD_RTC_SET_TIME:
    case DMA_CMD_RTC_NVRAM_READ:
    case DMA_CMD_RTC_NVRAM_WRITE:
        handle_rtc_op(cmd, &mb.rtc, &mb.nvram);
        break;
    case DMA_CMD_DISK_INIT:
        mb.disk.flags = diskimg_load_config();
        mb.disk.status = DMA_ST_OK;
        break;
    case DMA_CMD_DISK_INFO: {
        /* Mounted slot metadata, if the supplied unit exists. */
        const diskimg_slot_t* s = diskimg_get(mb.disk.unit);
        if (!s || !s->mounted ||
            (s->format != DISKIMG_FMT_RAW512_HD && s->format != DISKIMG_FMT_RAW512_FD)) {
            mb.disk.lba = 0;
            mb.disk.media_id = DISKIMG_MID_NONE;
            mb.disk.dev_attr = 0;
            mb.disk.spt = 0;
            mb.disk.flags = 0;
            mb.disk.status = DMA_ST_NOMEDIA;
        } else {
            mb.disk.lba = s->blocks;
            mb.disk.media_id = s->media_id;
            mb.disk.dev_attr = s->dev_attr;
            mb.disk.spt = s->spt;
            mb.disk.flags = (s->readonly ? DMA_DISK_FLAG_RO : 0) |
                            (s->from_cfg ? DMA_DISK_FLAG_FROM_CFG : 0);
            mb.disk.status = DMA_ST_OK;
        }
        break;
    }
    case DMA_CMD_DISK_READ:
    case DMA_CMD_DISK_WRITE:
        mb.disk.status = block_io(
            mb.disk.unit, mb.disk.lba, mb.disk.bufaddr, cmd == DMA_CMD_DISK_WRITE);
        break;
    case DMA_CMD_FLOPPY_INFO: {
        /* Mounted slot metadata, if the supplied unit exists. */
        const diskimg_slot_t* s = diskimg_get(mb.disk.unit);
        if (s && s->mounted && (s->format == DISKIMG_FMT_SIMH || s->format == DISKIMG_FMT_ALTAIR)) {
            mb.disk.lba = f_size(&s->fp); /* File length in bytes, including a partial sector. */
            mb.disk.flags = s->readonly ? DMA_DISK_FLAG_RO : 0;
            mb.disk.status = DMA_ST_OK;
        } else {
            mb.disk.status = DMA_ST_NOMEDIA;
        }
        break;
    }
    default:
        mb.disk.status = DMA_ST_IO;
        break;
    }

    mem_write(dma_state.addr, &mb, sz);
}

uint8_t dma_reset(void)
{
    dma_mailbox_reset(&dma_state);
    return DMA_MAGIC;
}

void dma_command(uint8_t data)
{
    dma_mailbox_command(&dma_state, data, execute);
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
        if (tmr_irq_flags & DMA_TMR_F_IRQ_EN)
            tmr_irq_flags |= DMA_TMR_F_IRQ_PEND;
    }
}

void dma_timer_reset(void)
{
    tmr_irq_flags = 0;
}

uint8_t dma_timer_irq_pending(void)
{
    return (tmr_irq_flags & DMA_TMR_F_IRQ_PEND) != 0;
}
