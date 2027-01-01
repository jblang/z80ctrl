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
 * @ingroup utilities
 * @brief Wrapper functions for FatFS.
 */

#ifndef UTIL_FFWRAP_H
/** @brief Include guard for the FatFs wrappers. */
#define UTIL_FFWRAP_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "ff.h"
#include "harvard.h"

/** @brief Filesystem operation used for each matched source path.
 * @param path_old Matched source path.
 * @param path_new Resolved destination when one is supplied. Ignore for deletion.
 * @return FatFs result. The operation reports its own errors.
 */
typedef FRESULT (*operation_t)(const TCHAR* path_old, const TCHAR* path_new);
/** @brief Filesystem operation with caller-supplied context pointer.
 * @param path_old Matched source path.
 * @param path_new Resolved destination when one is supplied, otherwise NULL.
 * @param ctx Caller-owned state passed through ffw_iterate_ctx().
 * @return FatFs result. The operation reports its own errors.
 */
typedef FRESULT (*ffw_ctx_op_t)(const TCHAR* path_old, const TCHAR* path_new, void* ctx);

/** @brief Make a slash- or backslash-separated path absolute on the current FAT volume.
 * Relative paths start at the current directory. Repeated separators, dot and parent
 * components are normalized lexically using forward slashes internally. The current
 * directory is preserved.
 * @param path Absolute or relative input with optional `Z:` (case-insensitive) or `0:` drive
 * prefix, or NULL for the current directory.
 * @param[out] out Caller-owned buffer disjoint from path. Use its contents on success.
 * @param capacity Buffer capacity in bytes, including the final NUL.
 * @return FR_OK, FR_INVALID_DRIVE for an unknown drive prefix, FR_INVALID_NAME for
 * insufficient path space or a nonabsolute working directory, or an error from f_getcwd.
 */
FRESULT resolve_absolute(const char* path, char* out, UINT capacity);
/** @brief Write a FAT path to stdout using backslashes as directory separators.
 * @param path NUL-terminated path to display.
 */
void ffw_print_path(const char* path);
/** @brief Query total and free volume capacity in KiB without 64-bit math.
 * Assumes 512-byte sectors.
 * @param[out] total_kib Optional destination for total volume KiB.
 * @param[out] free_kib Optional destination for free volume KiB.
 * @return FatFs result from f_getfree().
 */
FRESULT ffw_getfree(uint32_t* total_kib, uint32_t* free_kib);
/** @brief Split a FAT path in place at its last slash or backslash.
 * @param path Writable NUL-terminated path. The separator is replaced with NUL.
 * @param parent Receives the parent, with `/`, `Z:/`, `Z:`, `0:/`, and `0:` preserved.
 * Receives NULL for a bare name.
 * @return Pointer to the final component within path. Its lifetime is tied to path.
 */
const char* ffw_splitpath(char* path, const char** parent);
/** @brief Compare open FatFs handles by directory entry or allocated starting cluster.
 * @param a First open file.
 * @param b Second open file.
 * @return True when both handles identify the same file on the same volume mount.
 */
bool ffw_same_file(const FIL* a, const FIL* b);
/** @brief Recognize a missing FAT file or directory.
 * @param fr FatFs result.
 * @return True for FR_NO_FILE or FR_NO_PATH.
 */
static inline bool ffw_missing(FRESULT fr)
{
    return fr == FR_NO_FILE || fr == FR_NO_PATH;
}
/** @brief Append a name to a directory prefix.
 * @param dst Nonoverlapping destination.
 * @param cap Destination capacity including the NUL.
 * @param dir Directory prefix, or NULL if dir_len is zero.
 * @param dir_len Length of the prefix to copy.
 * @param separator Insert a slash between the prefix and name.
 * @param name NUL-terminated name.
 * @return True on success, or false with dst untouched if the result will not fit.
 */
bool ffw_join_path(char* dst, size_t cap, const char* dir, size_t dir_len,
                   bool separator, const char* name);
/** @brief Open a FatFs file and optionally wrap its handle in an AVR stdio stream.
 * FA_CREATE_ALWAYS checks for conflicting open files before truncation.
 * @param fil Caller-owned FatFs handle to initialize.
 * @param file Optional caller-owned stdio stream. The handle must stay alive and open
 * while the stream is in use.
 * @param filename NUL-terminated FAT path.
 * @param mode FatFs access and creation flags.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_open(FIL* fil, FILE* file, const TCHAR* filename, BYTE mode);
/** @brief Close an open FatFs file.
 * Stop using any stdio stream associated with the handle after closing it.
 * @param fil Open FatFs file handle.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_close(FIL* fil);
/** @brief Read bytes from the current file position.
 * @param fil Open FatFs file handle.
 * @param buff Destination with room for btr bytes.
 * @param btr Requested byte count.
 * @param br Actual bytes read, including a partial read before an error.
 * @return FatFs result. A successful short read is allowed at EOF. Prints a diagnostic on
 * failure.
 */
FRESULT ffw_read(FIL* fil, void* buff, UINT btr, UINT* br);
/** @brief Write exactly the requested byte count at the current position.
 * @param fil Open FatFs file handle.
 * @param buff Readable buffer containing at least btw bytes.
 * @param btw Requested byte count.
 * @param bw Actual byte count written, including bytes written before failure.
 * @return FatFs result, or FR_DENIED if FatFs reports success with a short write. Bytes
 * already written remain in the file.
 */
FRESULT ffw_write_exact(FIL* fil, const void* buff, UINT btw, UINT* bw);
/** @brief Write exactly the requested byte count and report errors to the console.
 * @param fil Open FatFs file handle.
 * @param buff Readable buffer containing at least btw bytes.
 * @param btw Requested byte count.
 * @param bw Actual byte count written, including bytes written before failure.
 * @return Result of ffw_write_exact().
 */
FRESULT ffw_write(FIL* fil, const void* buff, UINT btw, UINT* bw);
/** @brief Set the absolute byte position using FatFs seek rules.
 * @param fil Open FatFs file handle.
 * @param ofs Requested byte offset from the beginning. FatFs may clamp or extend the file
 * according to its mode.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_seek(FIL* fil, FSIZE_t ofs);
/** @brief Print a formatted FatFs diagnostic when fr is not FR_OK.
 * Formats `error <op>[ '<arg1>'[ to '<arg2>']]: <ffw_error(fr)>\n`.
 * @param fr FatFs result to check.
 * @param op Operation phrase in program memory (for example `PSTR("opening")`).
 * @param arg1 Optional primary path argument, or NULL.
 * @param arg2 Optional destination path argument, or NULL.
 * @return Original FatFs result.
 */
FRESULT ffw_check(FRESULT fr, PGM_P op, const char* arg1, const char* arg2);
/** @brief Print a deletion diagnostic for a failed FatFs operation.
 * @param fr FatFs result to check.
 * @param path Target path printed in single quotes.
 * @return Original FatFs result.
 */
FRESULT ffw_del_err(FRESULT fr, const char* path);
/** @brief Print a directory/file type mismatch diagnostic for deletion.
 * @param path Target path printed in single quotes.
 * @param want_dir True when a directory was required (`not a directory`),
 * false when a regular file was required (`is a directory`).
 */
void ffw_del_type_err(const char* path, bool want_dir);
/** @brief Delete a file or an empty directory.
 * @param path FAT path to remove.
 * @param dummy Unused second argument for operation_t callers.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_delete(const TCHAR* path, const TCHAR* dummy);
/** @brief Delete a regular file, rejecting directories.
 * @param path FAT path to remove.
 * @param dummy Unused second argument for operation_t callers.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_delete_file(const TCHAR* path, const TCHAR* dummy);
/** @brief Delete an empty directory, rejecting regular files.
 * @param path FAT path to remove.
 * @param dummy Unused second argument for operation_t callers.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_delete_dir(const TCHAR* path, const TCHAR* dummy);
#if FEAT_RECURSIVE
/** @brief Recursively delete a directory tree using constant stack space.
 * Refuses the root directory, the current directory, and ancestors of the
 * current directory. Stops immediately on read-only entries or active guards.
 * @param path FAT file or directory path to remove.
 * @param cancelled Optional pointer checked between entries to stop on Ctrl+C.
 * @return FR_OK on completion or cancellation, or the first FatFs error.
 */
FRESULT ffw_deltree(const TCHAR* path, const volatile bool* cancelled);
/** @brief Recursively copy a file or directory tree using constant stack space.
 * Refuses copying a directory into itself or any of its descendants.
 * @param src Source FAT file or directory path.
 * @param dst Destination FAT path (existing directories receive the basename of src).
 * @param overwrite Overwrite existing destination files when true.
 * @param cancelled Optional pointer checked between entries to stop on Ctrl+C.
 * @return FR_OK on completion or cancellation, or the first FatFs error.
 */
FRESULT ffw_copy_tree(const TCHAR* src, const TCHAR* dst, bool overwrite,
                      const volatile bool* cancelled);
#endif
#if FEAT_VOL_LABEL
/** @brief Read the current volume's label and serial number.
 * @param[out] label Destination receiving up to 11 characters plus NUL.
 * @param[out] vsn Optional destination for the 32-bit volume serial number.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_getlabel(char label[12], DWORD* vsn);
/** @brief Set or clear the current volume's label.
 * @param label New label (empty string clears it).
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_setlabel(const char* label);
#endif
/** @brief Update masked FAT attributes on a path after guarding active users.
 * @param path FAT path to update.
 * @param attr Attribute bits to apply.
 * @param mask Attribute mask to modify.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_chmod(const TCHAR* path, BYTE attr, BYTE mask);
/** @brief Create an empty file if missing, or stamp its modification time with get_fattime().
 * @param path FAT path to create or update.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_touch(const TCHAR* path);
/** @brief Flush pending SD card writes via disk_sync(DRV_MMC).
 * @return Mapped FatFs status (FR_OK, FR_NOT_READY, or FR_DISK_ERR).
 */
FRESULT ffw_sync(void);
/** @brief Move or rename a FAT directory entry.
 * @param path_old Source FAT path.
 * @param path_new Destination FAT path.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_rename(const TCHAR* path_old, const TCHAR* path_new);
/** @brief Copy a file, optionally overwriting an existing destination, and preserve its timestamp.
 * @param path_old Source FAT path.
 * @param path_new Destination FAT path.
 * @param overwrite True to replace an existing destination after guarding active users.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_copy_ex(const TCHAR* path_old, const TCHAR* path_new, bool overwrite);
/** @brief Copy a file into a newly created destination, preserving its timestamp.
 * An existing destination is rejected. On failure a newly created partial destination may
 * remain.
 * @param path_old Source FAT path.
 * @param path_new Destination FAT path.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_copy(const TCHAR* path_old, const TCHAR* path_new);
/** @brief Copy a file, overwriting an existing destination and preserving its timestamp.
 * @param path_old Source FAT path.
 * @param path_new Destination FAT path.
 * @return FatFs result, with a diagnostic on failure.
 */
FRESULT ffw_copy_overwrite(const TCHAR* path_old, const TCHAR* path_new);
/** @brief Run a context-aware filesystem operation on each FAT wildcard match.
 * Reports `file not found` when a pattern matches zero entries.
 * @param operation Callback that reports its own errors.
 * @param ctx Caller-owned context pointer forwarded to operation.
 * @param count Number of source patterns, up to 255.
 * @param file Writable NUL-terminated source patterns. Splitting may modify them in place.
 * @param dest Optional output path. An existing directory receives each matched basename.
 */
void ffw_iterate_ctx(ffw_ctx_op_t operation, void* ctx, int count, char* file[], char* dest);
/** @brief Run a filesystem operation on each FAT wildcard match.
 * Joined paths must fit 127 characters plus NUL. Callback errors allow enumeration to
 * continue.
 * @param operation Callback that reports its own errors. It receives a transient source
 * path and, when supplied, destination path.
 * @param count Number of source patterns, up to 255.
 * @param file Writable NUL-terminated source patterns. Splitting may modify them in place.
 * @param dest Optional output path. An existing directory receives each matched basename.
 * With NULL the callback ignores its second argument.
 */
void ffw_iterate(operation_t operation, int count, char* file[], char* dest);
/** @brief Look up diagnostic text for a FatFs status.
 * @param fr Valid FatFs result code.
 * @return Pointer into a static program-memory string table.
 */
const char* ffw_error(FRESULT fr);
/** @brief Mount the default volume immediately using a persistent FatFs work area. Print mount failures to the console.
 */
void ffw_init();

#endif
