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
 * @brief Monitor-managed FAT directory exports for BDOS drives.
 */

#ifndef EMULATION_CPNET_H
/** @brief Include guard for the export table. */
#define EMULATION_CPNET_H

#include <stdbool.h>
#include <stdint.h>

#include "cpmfs.h"

/** @brief Directory exports addressable as drive A: through H:. */
#define CPNET_MAX_DRIVES 8
/** @brief Capacity of a resolved export path, including its NUL. */
#define CPNET_ROOT_MAX   CPMFS_ROOT_MAX

#if FEAT_CPNET_FAT
/** @brief Get the FAT directory for an exported drive.
 * @param drive Zero-based drive number.
 * @return Borrowed path, or NULL for an empty or invalid slot.
 */
const char* cpnet_drive_root(uint8_t drive);
/** @brief Get the monitor's write-protection bitmap for mounted exports.
 * @return Bitmap with one bit per read-only export.
 */
uint8_t cpnet_readonly_drives(void);
/** @brief Export a FAT directory from the monitor.
 * @param drive Zero-based drive number, 0 through 7.
 * @param path Directory path. Relative paths start at the current FAT directory.
 * @param readonly Protect the export from writes until remounted.
 * @return True on success. Errors are printed at the monitor.
 */
bool cpnet_mount(uint8_t drive, const char* path, bool readonly);
/** @brief Flush and remove one directory export. Report a failure at the monitor.
 * @param drive Drive number, 0 through 7.
 */
void cpnet_unmount(uint8_t drive);
/** @brief Flush and remove all directory exports. Report a failure at the monitor.
 */
void cpnet_unmount_all(void);
/** @brief Print each exported drive's root path and write-protection state.
 */
void cpnet_list_mounts(void);
#endif

#endif
