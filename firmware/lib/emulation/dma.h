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
 * @brief DMA transport for BDOS, FatFs and native arguments.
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

#include "bdos/bdos.h"
#include "fat/fat.h"

/** @brief DMA ABI signature returned by port 07h. */
#define DMA_MAGIC               0xA5
/** @brief Reset address of the shared request and result area in mapped guest RAM. */
#define DMA_MAILBOX_ADDR        0xFEF0
/** @brief Bytes reserved for the largest request, including for smaller commands. */
#define DMA_MAILBOX_SIZE        12u

/** @brief Submit a standalone or exported-drive BDOS request. */
#define DMA_CMD_BDOS            0x50

/** @brief Select a mailbox with the next two port writes, low byte first. */
#define DMA_CMD_SET_MB          0x1A

/** @brief Copy native launcher arguments into guest RAM. */
#define DMA_CMD_SYS_GET_ARGS    0x13
/** @brief Successful argument request. */
#define DMA_ST_OK               0x00
/** @brief Invalid argument buffer or capacity. */
#define DMA_ST_RANGE            0x02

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

_Static_assert(sizeof(dma_args_mailbox_t) == 8, "dma_args_mailbox_t size");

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

/** @brief Register the native launch arguments for SYS_GET_ARGS.
 * @param argc Count including the program name.
 * @param argv Borrowed argument vector and strings, valid until dma_clear_prg_args().
 */
void dma_set_prg_args(uint8_t argc, char* const argv[]);
/** @brief Drop all borrowed native launch arguments after the guest returns. */
void dma_clear_prg_args(void);

#endif
