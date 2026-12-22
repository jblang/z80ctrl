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
 * @brief Port 07h DMA dispatch for BDOS, FatFs and native arguments.
 */
#include <stddef.h>
#include <string.h>
#include "compiler.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"
#include "dma.h"

/** @brief Opcode latched until the AVR takes the bus. */
static uint8_t pending_command;
/** @brief Selected by SET_MB or restored on reset. */
static uint16_t mailbox_addr = DMA_MAILBOX_ADDR;
/** @brief Remaining address bytes after SET_MB. */
static uint8_t address_bytes;
/** @brief First address byte, held until the high byte arrives. */
static uint8_t address_low;

/** @brief Number of borrowed launch strings, including the program name. */
static uint8_t prg_argc;
/** @brief Borrowed launch strings available until the monitor clears the registration. */
static char* const* prg_argv;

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

/** @brief Check a nonempty transfer against the active mailbox and end of RAM.
 * @param addr First byte of the guest buffer.
 * @param len Transfer length in bytes.
 * @return True if the entire buffer is available.
 */
static bool buffer_fits(uint16_t addr, uint16_t len)
{
    if (addr < mailbox_addr)
        return len <= mailbox_addr - addr;
    return (uint16_t)(addr - mailbox_addr) >= DMA_MAILBOX_SIZE && addr <= UINT16_MAX - (len - 1u);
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

/** @brief Service a DMA request while the AVR owns the bus. */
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
    dma_args_mailbox_t args;
    mem_read16(mailbox_addr, &args, sizeof args);
    handle_get_args(&args);
    mem_write16(mailbox_addr, &args, sizeof args);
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
    if (data == DMA_CMD_SYS_GET_ARGS || data == DMA_CMD_BDOS || (data >= FAT_CMD_OPEN && data <= FAT_CMD_GETFREE)) {
        pending_command = data;
        iorq_schedule_dma(execute);
    }
}
