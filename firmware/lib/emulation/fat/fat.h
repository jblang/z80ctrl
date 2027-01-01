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
 * @brief Handle-based native FatFs control interface.
 *
 * The firmware owns the FatFs objects. File and directory handles are
 * separate namespaces, valid until close or normal guest exit. Writable
 * streams should be explicitly synced or closed to get a status.
 * See the <a href="../../../docs/reference/control-interface.md#native-fat-files-and-directories-30h4fh">native FAT wire reference</a>
 * for the argument and result fields of each opcode.
 */

#ifndef EMULATION_FAT_H
/** @brief Include guard for native FAT guest calls. */
#define EMULATION_FAT_H

#include <stdbool.h>
#include <stdint.h>

#include "ff.h"

/** @brief Simultaneously open native file handles, numbered from zero. */
#define FAT_MAX_FILES 4
/** @brief Simultaneously open native directory handles, numbered from zero. */
#define FAT_MAX_DIRS  2
/** @brief Path capacity in bytes, including the NUL terminator. */
#define FAT_PATH_MAX  64

/** @brief Internal native FAT request operations aligned with CTRL_CMD_FAT_*. */
enum {
    FAT_CMD_OPEN     = 0x30, /**< Open a path and allocate a file handle. */
    FAT_CMD_SEEK     = 0x34, /**< Set the file position and report the resulting position. */
    FAT_CMD_TRUNC    = 0x35, /**< Truncate at the current file position and return the new size. */
    FAT_CMD_SYNC     = 0x36, /**< Flush file data and metadata and return its size. */
    FAT_CMD_STAT     = 0x37, /**< Query metadata for a FAT path. */
    FAT_CMD_OPENDIR  = 0x38, /**< Open a FAT directory and allocate a directory handle. */
    FAT_CMD_CHMOD    = 0x39, /**< Update the masked attributes of a FAT path. */
    FAT_CMD_GETFREE  = 0x3A, /**< Report free KiB and sectors per cluster. */
    FAT_CMD_MKDIR    = 0x3B, /**< Create a FAT directory. */
    FAT_CMD_UNLINK   = 0x3C, /**< Remove a file or empty directory. */
    FAT_CMD_RENAME   = 0x3D, /**< Move or rename a FAT path. */
    FAT_CMD_CHDIR    = 0x3E, /**< Change the current directory shared with the monitor. */
    FAT_CMD_GETCWD   = 0x3F, /**< Copy the current FAT path into guest RAM. */
    FAT_CMD_READ     = 0x40, /**< Read from a file handle into guest RAM. */
    FAT_CMD_WRITE    = 0x44, /**< Write guest bytes to a file handle. */
    FAT_CMD_CLOSE    = 0x48, /**< Close one file handle, or all files and directories with FFh. */
    FAT_CMD_READDIR  = 0x4C, /**< Advance an open directory and return one entry. */
    FAT_CMD_CLOSEDIR = 0x4E, /**< Close a directory handle. */
};

/** @brief Internal request and result fields for native FAT operations.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint8_t status;       /**< Output (+0). FatFs result, zero on success. */
    /** Input/output (+1). File or directory handle. OPEN and OPENDIR return
     * a handle. CLOSE accepts FFh to close all. CHMOD takes attribute bits.
     */
    uint8_t handle;
    /** Input/output (+2). OPEN takes a FatFs mode and CHMOD takes an
     * attribute mask. STAT and READDIR return attributes.
     */
    uint8_t flags;
    uint8_t reserved;     /**< Output (+3). Reserved, returned as zero. */
    uint16_t buf1;        /**< Input (+4-5). Guest address of a path, buffer, or metadata record. */
    /** Input/output (+6-7). Transfer count, buffer capacity, or a second
     * guest address depending on the command. GETFREE returns sectors per cluster.
     */
    uint16_t buf2;
    /** Input/output (+8-11). SEEK supplies a byte offset. Results include
     * a file position, file size, or free KiB depending on the command.
     */
    uint32_t ofs;
} fat_mailbox_t;

_Static_assert(sizeof(fat_mailbox_t) == 12, "fat_mailbox_t must be 12 bytes");

/** @brief Twenty-two-byte metadata result for native FAT queries.
 * @see @ref mailbox_field_labels
 */
typedef struct __attribute__((packed)) {
    uint32_t fsize;       /**< Output (+0-3). File size in bytes. */
    uint16_t fdate;       /**< Output (+4-5). FAT modification date. */
    uint16_t ftime;       /**< Output (+6-7). FAT modification time. */
    uint8_t fattrib;      /**< Output (+8). FatFs attribute bits. */
    char fname[13];       /**< Output (+9-21). NUL-terminated 8.3 name, empty at end of directory. */
} fat_stat_t;

_Static_assert(sizeof(fat_stat_t) == 22, "fat_stat_t must be 22 bytes");

/** @brief Release native FAT handles at guest exit or explicit close-all.
 * The firmware attempts to close every open file and directory, then
 * invalidates their handles.
 * @return First close error, or FR_OK.
 * @ingroup guest
 */
FRESULT fat_close_all(void);
/** @brief Sync all open writable native FAT file handles without closing them.
 * @return First sync error, or FR_OK.
 */
FRESULT fat_sync_all(void);
/** @brief Discard native FAT file and directory handles without flushing.
 * Use after media removal or an unrecoverable disk error.
 */
void fat_drop_all(void);
/** @brief Check a file against open native handles and ACIA attachments.
 * @param file Open file to compare.
 * @param writing Whether the new operation requires write access.
 * @return FR_LOCKED for a conflicting handle or attachment, otherwise FR_OK.
 */
FRESULT fat_check_open(const FIL* file, bool writing);
/** @brief Check a file before changing its data or directory entry.
 * @param path FAT path that will change.
 * @param close_bdos Flush and close a matching CP/M cache slot when true.
 * @return FR_OK when the mutation may proceed, otherwise a FatFs error.
 */
FRESULT fat_guard_mutation(const char* path, bool close_bdos);

/** @brief Begin a control command and invalidate a setter field when applicable.
 * @param cmd Native control opcode.
 */
void fat_control_start(uint8_t cmd);
/** @brief Commit a completed address or length setter without bus work.
 * @param cmd Setter opcode.
 * @param value Little-endian operand decoded by the control parser.
 */
void fat_control_set(uint8_t cmd, uint16_t value);
/** @brief Invalidate all selected file and directory addresses. */
void fat_control_reset(void);
/** @brief Consume native control operands and prepare their DATA reply.
 * @param cmd Native control opcode.
 * @param[in,out] data Encoded operands, then encoded results.
 */
void fat_control_execute(uint8_t cmd, uint8_t *data);

#endif
