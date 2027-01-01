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

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "ffwrap.h"
#include "harvard.h"

#include "internal.h"

#if FEAT_CPM_FAT

/** @brief Directory path for each export. An empty path denotes an available slot. */
static char roots[BDOS_MAX_DRIVES][BDOS_ROOT_MAX];
/** @brief Persistent monitor protection for mounted exports. */
static uint8_t readonly_drives;

/** @brief Get the FAT directory for an exported drive.
 * @param drive Zero-based drive number.
 * @return Borrowed path, or NULL for an empty or invalid slot.
 */
const char* share_drive_root(uint8_t drive)
{
    return drive < BDOS_MAX_DRIVES && roots[drive][0] ? roots[drive] : NULL;
}

/** @brief Get the monitor's write-protection bitmap for mounted exports.
 * @return Bitmap with one bit per read-only export.
 */
uint8_t share_readonly_drives(void)
{
    return readonly_drives;
}

/** @brief Close cached files and the search cursor without removing the share.
 * @param drive Valid zero-based drive number.
 * @return First close error, or FR_OK on success or for an empty slot.
 */
static FRESULT close_drive_files(uint8_t drive)
{
    const char* root = roots[drive];
    return root[0] ? cache_close_root(root) : FR_OK;
}

/** @brief Print the supported range of export drives. */
static void print_drive_range(void)
{
    printf_P(PSTR("error: valid share drives are A-H (0-%d)\n"), BDOS_MAX_DRIVES - 1);
}

bool bdos_share(uint8_t drive, const char* path, bool readonly)
{
    if (drive >= BDOS_MAX_DRIVES) {
        print_drive_range();
        return false;
    }
    char resolved[BDOS_ROOT_MAX];
    FRESULT fr = resolve_absolute(path, resolved, sizeof resolved);
    if (fr == FR_OK && resolved[1]) {
        FILINFO info;
        fr = f_stat(resolved, &info);
        if (fr == FR_OK && !(info.fattrib & AM_DIR)) {
            printf_P(PSTR("error mounting %c: '"), 'A' + drive);
            ffw_print_path(resolved);
            puts_P(PSTR("' is a file. Specify a directory."));
            return false;
        }
    }
    if (fr == FR_OK)
        fr = close_drive_files(drive);
    if (fr != FR_OK) {
        if (fr == FR_INVALID_DRIVE)
            print_drive_range();
        else
            printf_P(PSTR("error mounting %c:: %S\n"), 'A' + drive, ffw_error(fr));
        return false;
    }
    strcpy(roots[drive], resolved);
    uint8_t bit = 1u << drive;
    if (readonly)
        readonly_drives |= bit;
    else
        readonly_drives &= ~bit;
    printf_P(PSTR("mounted %c: -> "), 'A' + drive);
    ffw_print_path(resolved);
    putchar('\n');
    return true;
}

void bdos_unshare(uint8_t drive)
{
    if (drive >= BDOS_MAX_DRIVES) {
        print_drive_range();
        return;
    }
    FRESULT fr = close_drive_files(drive);
    if (fr == FR_OK) {
        roots[drive][0] = '\0';
        readonly_drives &= ~(1u << drive);
        printf_P(PSTR("unmounted %c:\n"), 'A' + drive);
    } else
        printf_P(PSTR("error unmounting %c: %S\n"), 'A' + drive, ffw_error(fr));
}

void bdos_unshare_all(void)
{
    for (uint8_t drive = 0; drive < BDOS_MAX_DRIVES; drive++) {
        FRESULT fr = close_drive_files(drive);
        if (fr != FR_OK) {
            printf_P(PSTR("error removing shares: %S\n"), ffw_error(fr));
            return;
        }
    }
    /* Commit all removals together after every close succeeds. */
    memset(roots, 0, sizeof roots);
    readonly_drives = 0;
    puts_P(PSTR("removed all shares"));
}

void bdos_drop_shares(void)
{
    memset(roots, 0, sizeof roots);
    readonly_drives = 0;
}

void bdos_list_shares(void)
{
    /* Whether any mounted exports were printed. */
    bool any = false;
    uint8_t protection = readonly_drives;
    for (uint8_t i = 0; i < BDOS_MAX_DRIVES; i++, protection >>= 1) {
        if (roots[i][0]) {
            printf_P(PSTR("%c: "), 'A' + i);
            ffw_print_path(roots[i]);
            printf_P(PSTR(" (%S)\n"), (protection & 1) ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
    }
    if (!any)
        puts_P(PSTR("no directories shared"));
}
#endif
