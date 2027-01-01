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
/** @brief Include guard for the BDOS service. */
#define EMULATION_BDOS_H

#include <stdbool.h>
#include <stdint.h>

#include "calls.h"
#include "ff.h"
#include "emulation_config.h"

/** @brief Runtime file signature, including the transport revision. */
#define BDOS_SIGNATURE "Z8ZS\x08"
/** @brief Size of the signature, revision and little-endian load address. */
#define BDOS_HEADER_SIZE 7

/** @brief Size of the CP/M command-tail area at address 0080h. */
#define BDOS_COMMAND_TAIL_SIZE 128

/** @brief Shared opcode 50h request. Addresses are in the current Z80 mapping. */
typedef struct __attribute__((packed)) {
    uint8_t func;       /**< +0 operation defined in calls.h. */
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

/** @brief Service one synchronous standalone or exported-drive request.
 * @param addr Active mailbox address.
 */
void bdos_execute(uint16_t addr);
/** @brief Invalidate an address when its setter begins.
 * @param cmd CTRL opcode, with 51h and 52h selecting the affected address.
 */
void bdos_control_start(uint8_t cmd);
/** @brief Commit a completed address or length setter without bus work.
 * @param cmd Setter opcode.
 * @param value Little-endian operand decoded by the control parser.
 */
void bdos_control_set(uint8_t cmd, uint16_t value);
/** @brief Commit temporary read-only drive mask and standalone error mode.
 * @param rodsk Temporary write-protection bitmap.
 * @param error_mode Standalone ZSDOS error reporting mode.
 */
void bdos_control_flags(uint8_t rodsk, uint8_t error_mode);
/** @brief Block file calls until the scheduled disk reset succeeds. */
void bdos_control_pending_reset(void);
/** @brief Restore session defaults and clear FCB selection. */
void bdos_control_reset(void);
/** @brief Execute a complete direct request.
 * @param cmd BDOS CTRL opcode.
 * @param[in,out] data Function and operands, replaced by the three-byte reply.
 */
void bdos_control_execute(uint8_t cmd, uint8_t* data);
/** @brief Inspect the active launch context.
 * @return True when the guest uses standalone ZSDOS.
 */
bool bdos_control_standalone(void);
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

/** @brief Snapshot the monitor directory as drive A: for the next launch.
 * @return FR_OK if captured, or the FatFs error.
 */
FRESULT bdos_capture_launch_root(void);
/** @brief Encode command arguments for the CP/M command tail without writing guest RAM.
 * @param argc Argument count including the program name.
 * @param argv Program name followed by NUL-terminated arguments.
 * @param[out] tail Length byte followed by arguments with leading spaces and a terminating
 * NUL.
 * @return One on success, or zero if the arguments exceed the buffer. Discard a partial
 * tail after failure.
 */
uint8_t bdos_build_command_tail(int argc, char* argv[], char tail[BDOS_COMMAND_TAIL_SIZE]);

/** @brief Directory exports addressable as drive A: through H:. */
#define BDOS_MAX_DRIVES 8

#if FEAT_CPM_FAT
/** @brief Export a FAT directory from the monitor.
 * @param drive Zero-based drive number, 0 through 7.
 * @param path Directory path. Relative paths start at the current FAT directory.
 * @param readonly Protect the export from writes until remounted.
 * @return True on success. Errors are printed at the monitor.
 */
bool bdos_share(uint8_t drive, const char* path, bool readonly);
/** @brief Flush and remove one directory export. Report a failure at the monitor.
 * @param drive Drive number, 0 through 7.
 */
void bdos_unshare(uint8_t drive);
/** @brief Flush and remove all directory exports. Report a failure at the monitor.
 */
void bdos_unshare_all(void);
/** @brief Print each exported drive's root path and write-protection state.
 */
void bdos_list_shares(void);
/** @brief Clear all directory exports without flushing or closing handles.
 */
void bdos_drop_shares(void);
/** @brief Invalidate cached FatFs handles and directory search without flushing.
 */
void bdos_drop_cache(void);
#endif

/** @brief Close the cached FatFs files.
 * A successful close or an invalid FatFs object invalidates the cache. Other close errors
 * retain it for a retry.
 * @return FatFs result, or FR_OK with no cached file.
 */
FRESULT bdos_close_cache(void);
/** @brief Close a cached file by FAT identity.
 * @param file Open FatFs object used to identify the file.
 * @param writers_only True to close only a slot with write access.
 * @return FatFs close result, or FR_OK if no eligible slot exists.
 */
FRESULT bdos_close_file(const FIL* file, bool writers_only);
/** @brief Close cached files and the directory cursor.
 * @param force_search_close Close the cursor even if a file close fails.
 * @return The first error, or FR_OK.
 */
FRESULT bdos_close_all(bool force_search_close);
/** @brief Invalidate buffered directory entries after external changes. */
void bdos_invalidate_search(void);

#endif
