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

#include "cpnet.h"

#if FEAT_CPNET_FAT

/** @brief Directory path for each export. An empty path denotes an available slot. */
static char roots[CPNET_MAX_DRIVES][CPNET_ROOT_MAX];
/** @brief Persistent monitor protection for mounted exports. */
static uint8_t readonly_drives;

const char* cpnet_drive_root(uint8_t drive)
{
    return drive < CPNET_MAX_DRIVES && roots[drive][0] ? roots[drive] : NULL;
}

uint8_t cpnet_readonly_drives(void)
{
    return readonly_drives;
}

/** @brief Close files in an export before replacing or unmounting it.
 * @param drive Valid export slot.
 * @return First close error or FR_OK for an empty or successfully released slot.
 */
static FRESULT release_export(uint8_t drive)
{
    const char* root = roots[drive];
    return root[0] ? cpmfs_close_root(root) : FR_OK;
}

/** @brief Print the supported range of export drives. */
static void invalid_drive(void)
{
    printf_P(PSTR("error: valid CP/NET drives are A-H (0-%d)\n"), CPNET_MAX_DRIVES - 1);
}

bool cpnet_mount(uint8_t drive, const char* path, bool readonly)
{
    if (drive >= CPNET_MAX_DRIVES) {
        invalid_drive();
        return false;
    }
    char resolved[CPNET_ROOT_MAX];
    FRESULT fr = resolve_absolute(path, resolved, sizeof resolved);
    if (fr == FR_OK && resolved[1]) {
        FILINFO info;
        fr = f_stat(resolved, &info);
        if (fr == FR_OK && !(info.fattrib & AM_DIR)) {
            printf_P(PSTR("error mounting %c: '%s' is a file. Specify a directory.\n"), 'A' + drive, resolved);
            return false;
        }
    }
    if (fr == FR_OK)
        fr = release_export(drive);
    if (fr != FR_OK) {
        if (fr == FR_INVALID_DRIVE)
            invalid_drive();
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
    printf_P(PSTR("mounted %c: -> %s\n"), 'A' + drive, resolved);
    return true;
}

void cpnet_unmount(uint8_t drive)
{
    if (drive >= CPNET_MAX_DRIVES) {
        invalid_drive();
        return;
    }
    FRESULT fr = release_export(drive);
    if (fr == FR_OK) {
        roots[drive][0] = '\0';
        readonly_drives &= ~(1u << drive);
        printf_P(PSTR("unmounted %c:\n"), 'A' + drive);
    } else
        printf_P(PSTR("error unmounting %c: %S\n"), 'A' + drive, ffw_error(fr));
}

void cpnet_unmount_all(void)
{
    for (uint8_t drive = 0; drive < CPNET_MAX_DRIVES; drive++) {
        FRESULT fr = release_export(drive);
        if (fr != FR_OK) {
            printf_P(PSTR("error unmounting CP/NET drives: %S\n"), ffw_error(fr));
            return;
        }
    }
    /* Commit all removals together after every close succeeds. */
    memset(roots, 0, sizeof roots);
    readonly_drives = 0;
    printf_P(PSTR("unmounted all CP/NET drives\n"));
}

void cpnet_list_mounts(void)
{
    /* Whether any mounted exports were printed. */
    bool any = false;
    uint8_t protection = readonly_drives;
    for (uint8_t i = 0; i < CPNET_MAX_DRIVES; i++, protection >>= 1) {
        if (roots[i][0]) {
            printf_P(PSTR("%c: %s (%S)\n"), 'A' + i, roots[i],
                     (protection & 1) ? PSTR("R/O") : PSTR("R/W"));
            any = true;
        }
    }
    if (!any)
        printf_P(PSTR("no network drives mounted\n"));
}
#endif
