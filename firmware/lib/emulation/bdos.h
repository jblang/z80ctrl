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

#include "ff.h"

/** @brief Runtime file signature, including the transport revision. */
#define BDOS_SIGNATURE "Z8ZS\x04"
/** @brief Size of the signature, revision and little-endian load address. */
#define BDOS_HEADER_SIZE 7

/** @brief Standalone kernel state immediately below the shared DMA mailbox. */
#define BDOS_CONTEXT_ADDR 0xfee8
/** @brief Number of kernel-owned bytes below the mailbox. */
#define BDOS_CONTEXT_SIZE 8

/** @brief Size of the CP/M command-tail area at address 0080h. */
#define BDOS_COMMAND_TAIL_SIZE 128

/** @brief Kernel context followed by the request and result in the DMA mailbox. */
typedef struct __attribute__((packed)) {
    uint8_t  rodsk;   /**< Context (+0). Read-only drive mask for A:–H:. */
    uint16_t de;      /**< Context (+1–2). Caller DE, such as an FCB address. */
    uint16_t dma;     /**< Context (+3–4). Current DMA buffer address. */
    uint8_t  curdrv;  /**< Context (+5). Current drive, 0–7. */
    uint8_t  usernum; /**< Context (+6). Current user, 0–31. */
    uint8_t  error_mode; /**< Context (+7). ZSDOS extended user and error mode. */
    uint8_t  func;    /**< Mailbox input (+0). BDOS function number. */
    uint16_t ret;     /**< Mailbox output (+1–2). Result placed in HL or BA. */
} bdos_mailbox_t;

_Static_assert(sizeof(bdos_mailbox_t) == BDOS_CONTEXT_SIZE + 3, "bdos_mailbox_t size");

/** @brief Service a standalone CP/M BDOS call with the AVR holding the bus.
 * During a standalone launch, read the kernel context and mailbox function in
 * the current Z80 memory mapping and write the result to the mailbox.
 */
void bdos_execute(void);
/** @brief Snapshot the monitor directory as drive A: for the next launch.
 * @return FR_OK if captured, or the FatFs error.
 */
FRESULT bdos_capture_launch_root(void);
/** @brief Maximum number of directories in the standalone utility search path. */
#define BDOS_PATH_COUNT 4
/** @brief Get a directory in the standalone utility search path.
 * @param index Zero-based position in search order.
 * @return Absolute FAT directory, or NULL if the index is outside the active path.
 */
const char* bdos_path(uint8_t index);
/** @brief Default CP/M user number for the next standalone launch. */
extern uint8_t bdos_initial_user;
/** @brief Encode command arguments for the CP/M command tail without writing guest RAM.
 * @param argc Argument count including the program name.
 * @param argv Program name followed by NUL-terminated arguments.
 * @param[out] tail Length byte followed by arguments with leading spaces and a terminating
 * NUL.
 * @return One on success, or zero if the arguments exceed the buffer. Discard a partial
 * tail after failure.
 */
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE]);
/** @brief Install the command tail and default FCB fields and enable requests.
 * Call with the AVR holding the bus.
 * @param argc Argument count including the program name.
 * @param argv Program name followed by optional filenames for the default FCB fields.
 * @param tail Prepared command tail to copy to 0080h.
 */
void bdos_init(int argc, char* argv[], const char tail[BDOS_COMMAND_TAIL_SIZE]);

/** @brief Disable standalone BDOS requests on return to the monitor. */
void bdos_finish(void);

#if DEBUG_BDOS
/** @brief Enable before/after BDOS diagnostics on the monitor console. */
extern uint8_t bdos_debug;
#endif

#endif
