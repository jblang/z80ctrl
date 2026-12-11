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
 * @file
 * @ingroup guest
 * @brief Standalone CP/M BDOS mailbox and adapter interface.
 */

#ifndef EMULATION_BDOS_H
/** @brief Include guard for the standalone BDOS adapter. */
#define EMULATION_BDOS_H

#include <stdint.h>

/** @brief Unified DMA opcode for the standalone CP/M BDOS stub. */
#define BDOS_CMD 0x50
/** @brief Size of the CP/M command-tail area at address 0080h. */
#define BDOS_COMMAND_TAIL_SIZE 128

/** @brief Ten-byte mailbox shared with the guest BDOS stub in guest/bdos.asm.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t  func;    /**< Input (+0). BDOS function number. */
    uint8_t  rodsk;   /**< Input (+1). Read-only drive mask. Bits 0–7 correspond to A:–H:. */
    uint16_t de;      /**< Input (+2-3). DE parameter, such as an FCB address or drive number. */
    uint16_t dma;     /**< Input (+4-5). Current DMA buffer address. */
    uint16_t ret;     /**< Output (+6-7). Return value placed in HL or BA by the stub. */
    uint8_t  curdrv;  /**< Input (+8). Current drive, 0–7. */
    uint8_t  usernum; /**< Input (+9). Current user, 0–15. */
} bdos_mailbox_t;

_Static_assert(sizeof(bdos_mailbox_t) == 10, "bdos_mailbox_t size");

/** @brief Execute a standalone CP/M BDOS call in the current Z80 memory mapping.
 * Call with the AVR owning the bus. A mailbox that crosses the end of guest RAM is left
 * untouched. For a valid mailbox, the adapter writes the result in ret.
 * @param mb_addr Guest address of the ten-byte mailbox.
 */
void bdos_execute(uint16_t mb_addr);
/** @brief Encode command arguments for the CP/M command tail without writing guest RAM.
 * @param argc Argument count including the program name.
 * @param argv Program name followed by NUL-terminated arguments.
 * @param[out] tail Length byte followed by arguments with leading spaces and a terminating
 * NUL.
 * @return One on success, or zero if the arguments exceed the buffer. Discard a partial
 * tail after failure.
 */
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE]);
/** @brief Install the prepared tail and the two default filename fields in guest RAM.
 * Call with the AVR holding the bus.
 * @param argc Argument count including the program name.
 * @param argv Program name followed by optional filenames for the default FCB fields.
 * @param tail Prepared command tail to copy to 0080h.
 */
void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE]);

#if DEBUG_BDOS
/** @brief Enable before/after BDOS diagnostics on the monitor console. */
extern uint8_t bdos_debug;
#endif

#endif
