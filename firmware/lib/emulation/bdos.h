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
 * @brief Shared BDOS mailbox for standalone and exported drives.
 */

#ifndef EMULATION_BDOS_H
/** @brief Include guard for the standalone BDOS adapter. */
#define EMULATION_BDOS_H

#include <stdint.h>

#include "ff.h"
#include "emulation_config.h"

/** @brief Runtime file signature, including the transport revision. */
#define BDOS_SIGNATURE "Z8ZS\x06"
/** @brief Size of the signature, revision and little-endian load address. */
#define BDOS_HEADER_SIZE 7

/** @brief Size of the CP/M command-tail area at address 0080h. */
#define BDOS_COMMAND_TAIL_SIZE 128

/** @brief Shared opcode 50h request. Addresses are in the current Z80 mapping. */
typedef struct __attribute__((packed)) {
    uint8_t func;       /**< +0 operation; see cpmfs.h and the extensions below. */
    uint8_t usernum;    /**< +1 user number. Also supplied to the standalone bootstrap. */
    uint8_t curdrv;     /**< +2 zero-based default or export drive. */
    uint16_t de;        /**< +3 FCB, clock buffer or scalar drive operand. */
    uint16_t dma;       /**< +5 record, directory, or packed FAT stamp address. */
    uint16_t ret;       /**< +7 result, low byte first. FFh plus a reason for extended errors. */
    uint8_t count;      /**< +9 number of directory bytes returned. */
    uint8_t rodsk;      /**< +10 temporary protection bitmap. */
    uint8_t error_mode; /**< +11 standalone ZSDOS error mode. */
} bdos_mailbox_t;

_Static_assert(sizeof(bdos_mailbox_t) == 12, "bdos_mailbox_t size");

enum {
    BDOS_CLOCK_READ = 0x80, /**< Read the six-byte ZSDOS calendar. */
    BDOS_CLOCK_WRITE,       /**< Set the six-byte ZSDOS calendar. */
    BDOS_PROBE = 0xff,      /**< Query the shared mailbox revision. */
    BDOS_REVISION = 1       /**< Revision returned to a matching requester. */
};

/** @brief Service one synchronous standalone or exported-drive request.
 * @param addr Active mailbox address.
 */
void bdos_execute(uint16_t addr);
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

/** @brief Restore export drive resolution on return to the monitor. */
void bdos_finish(void);

#if FEAT_DEBUG_BDOS
/** @brief Enable before/after BDOS diagnostics on the monitor console. */
extern uint8_t bdos_debug;
#endif

#endif
