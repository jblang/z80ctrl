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
 * @brief CP/M file deletion, rename, attributes and timestamps.
 */

#include <string.h>

#include "internal.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "compiler.h"

#if FEAT_CPM_FAT
/** @brief Update modification time using a caller-supplied path buffer.
 * Kept NOINLINE so the path buffer stays off this worker's frame.
 * @param root Drive root selector.
 * @param user CP/M user number.
 * @param name Eleven-byte exact FCB filename.
 * @param date Packed FAT modification date.
 * @param time Packed FAT modification time.
 * @param path Caller-supplied path scratch buffer.
 * @return FR_OK or a validation, conflict, close, or FatFs error.
 */
static NOINLINE FRESULT write_timestamp(const char* root, uint8_t user, const uint8_t* name,
                                        uint16_t date, uint16_t time, char path[BDOS_PATH_MAX])
{
    FILINFO info;
    FRESULT fr = path_resolve(root, user, name, path);
    if (fr != FR_OK)
        return fr;
    /* Flush pending writes before replacing their timestamp. */
    fr = fat_guard_mutation(path, true);
    if (fr != FR_OK)
        return fr;
    fr = path_stat_file(path, &info);
    if (fr != FR_OK)
        return fr;
    if (info.fattrib & AM_RDO)
        return FR_DENIED;
    info.fdate = date;
    info.ftime = time;
    return f_utime(path, &info);
}

/** @brief Set the FAT modification timestamp of a writable file.
 * @param root FAT drive root. NULL, empty, or a dot selects the current directory.
 * @param user Requested user number from zero through BDOS_MAX_USER.
 * @param name Eleven-byte exact FCB filename.
 * @param date Packed FAT modification date.
 * @param time Packed FAT modification time.
 * @return FR_OK or a validation, conflict, close, or FatFs error.
 */
NOINLINE FRESULT mutate_set_mtime(const char* root, uint8_t user, const uint8_t* name,
                                  uint16_t date, uint16_t time)
{
    char path[BDOS_PATH_MAX];
    return write_timestamp(root, user, name, date, time, path);
}

/** @brief Resolve a rename template by copying wildcard bytes from the source name.
 * @param root Normalized FAT directory.
 * @param pattern Eleven-byte target template.
 * @param name Eleven-byte source filename.
 * @param target Qualified target path.
 * @return FR_OK or FR_INVALID_NAME.
 */
static FRESULT rename_target(const char* root, const uint8_t* pattern, const uint8_t* name,
                             char target[BDOS_PATH_MAX])
{
    uint8_t merged[11];
    for (uint8_t i = 0; i < sizeof merged; i++)
        merged[i] = (pattern[i] & 0x7f) == '?' ? name[i] : pattern[i];
    return path_exact(root, merged, target);
}

/** @brief Check conflicts and apply an unlink, rename, or attribute change.
 * @param op CP/M mutation function number.
 * @param path Qualified source path.
 * @param target Qualified rename target for F_RENAME.
 * @param fcb Attribute bits for F_ATTRIB.
 * @return FatFs operation or search cleanup status.
 */
static FRESULT apply_change(uint8_t op, const char* path, const char* target, const fcb_t* fcb)
{
    FRESULT fr = fat_guard_mutation(path, true);
    if (fr != FR_OK)
        return fr;
    if (op == F_DELETE)
        fr = f_unlink(path);
    else if (op == F_RENAME)
        fr = f_rename(path, target);
    else
        fr = f_chmod(path, fcb_attributes(fcb->fn), AM_RDO | AM_SYS | AM_ARC);
    if (fr == FR_OK)
        fr = search_close_path(path);
    return fr;
}

/* Validate every destination before any rename. A second source resolving to
 * the same destination must be rejected even when that name has no entry. */
/** @brief Reject rename conflicts before changing the directory.
 * @param root Normalized FAT directory.
 * @param fcb Source and destination rename patterns.
 * @param old Source FAT metadata.
 * @param name Concrete source filename in FCB format.
 * @param source Qualified source path.
 * @param target Qualified target path.
 * @return FR_OK, FR_EXIST for a collision, or a FatFs error.
 */
static FRESULT preflight_rename(const char* root, const fcb_t* fcb, const FILINFO* old,
                                const uint8_t name[11], const char* source, const char* target)
{
    FRESULT fr = fat_guard_mutation(source, false);
    if (fr != FR_OK)
        return fr;
    if (old->fattrib & AM_RDO)
        return FR_DENIED;
    if (strcasecmp(source, target) == 0)
        return FR_OK;
    fr = fat_guard_mutation(target, false);
    if (fr != FR_OK)
        return fr;
    FILINFO info;
    fr = f_stat(target, &info);
    if (!ffw_missing(fr))
        return fr == FR_OK ? FR_EXIST : fr;

    /* A retained destination byte constrains the matching source byte.
     * When every wildcard is retained, each target has at most one source. */
    if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS)
        return FR_OK; /* Both names are exact. */
    uint8_t same_target[11];
    bool may_collide = false;
    for (uint8_t i = 0; i < sizeof same_target; i++) {
        if ((fcb->al[i + 1] & 0x7f) == '?') {
            same_target[i] = name[i];
        } else {
            same_target[i] = fcb->fn[i];
            may_collide |= (fcb->fn[i] & 0x7f) == '?';
        }
    }
    if (!may_collide)
        return FR_OK;

    DIR dir;
    fr = f_opendir(&dir, root);
    if (fr != FR_OK)
        return fr;
    uint8_t other_name[11];
    while ((fr = path_next_match(&dir, same_target, &info, other_name)) == FR_OK) {
        if (memcmp(name, other_name, sizeof other_name) != 0) {
            fr = FR_EXIST;
            break;
        }
    }
    FRESULT closed = f_closedir(&dir);
    return fr == FR_NO_FILE ? closed : fr;
}

/** @brief Preflight or apply a mutation to one matching file.
 * @param root Normalized FAT directory.
 * @param op CP/M mutation function number.
 * @param fcb Source pattern and operation-specific fields.
 * @param info FAT metadata of the match.
 * @param name Eleven-byte name of the match.
 * @param source Qualified source path.
 * @param preflight_only True to validate a rename without applying it.
 * @return FR_OK or the validation or FatFs error.
 */
static FRESULT process_match(const char* root, uint8_t op, const fcb_t* fcb,
                             const FILINFO* info, const uint8_t name[11], const char* source,
                             bool preflight_only)
{
    char target[BDOS_PATH_MAX];
    if (op == F_RENAME) {
        FRESULT fr = rename_target(root, fcb->al + 1, name, target);
        if (fr != FR_OK)
            return fr;
        if (preflight_only)
            return preflight_rename(root, fcb, info, name, source, target);
        /* A destination already visited by this traversal retains its name
         * under the same template. Skip it if FatFs enumerates it again. */
        if (strcasecmp(source, target) == 0)
            return FR_OK;
    }
    return apply_change(op, source, target, fcb);
}

/** @brief Visit all matching files for a wildcard mutation.
 * @param root Normalized FAT directory.
 * @param op CP/M mutation function number.
 * @param fcb Source pattern and operation-specific fields.
 * @param preflight_only True to validate rename destinations without changing files.
 * @return FR_NO_FILE if no file matches, otherwise operation or FatFs close status.
 */
static FRESULT scan_matches(const char* root, uint8_t op, const fcb_t* fcb,
                            bool preflight_only)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, root);
    if (fr != FR_OK)
        return fr;
    FILINFO info;
    uint8_t name[11];
    bool matched = false;
    while ((fr = path_next_match(&dir, fcb->fn, &info, name)) == FR_OK) {
        char source[BDOS_PATH_MAX];
        if (!path_join(source, sizeof source, root, info.fname)) {
            fr = FR_INVALID_NAME;
            break;
        }
        fr = process_match(root, op, fcb, &info, name, source, preflight_only);
        if (fr != FR_OK)
            break;
        matched = true;
    }
    FRESULT closed = f_closedir(&dir);
    return fr == FR_NO_FILE && matched ? closed : fr;
}

/** @brief Dispatch an exact or wildcard unlink, rename, or attribute change.
 * @param root Normalized FAT directory.
 * @param op CP/M mutation function number.
 * @param fcb File pattern and operation-specific fields.
 * @return FR_OK or a validation or FatFs error.
 */
FRESULT mutate_files(const char* root, uint8_t op, const fcb_t* fcb)
{
    FRESULT fr;
    if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS && op == F_RENAME && path_wildcard(fcb->al + 1))
        return FR_INVALID_NAME;
    if (path_wildcard(fcb->fn)) {
        if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS && op != F_DELETE)
            return FR_INVALID_NAME;
        if (op == F_RENAME && (fr = scan_matches(root, op, fcb, true)) != FR_OK)
            return fr;
        return scan_matches(root, op, fcb, false);
    }
    char path[BDOS_PATH_MAX];
    FILINFO info;
    fr = path_exact(root, fcb->fn, path);
    if (fr == FR_OK)
        fr = path_stat_file(path, &info);
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fcb_setname(name, info.fname);
    if (op == F_RENAME && (fr = process_match(root, op, fcb, &info, name, path, true)) != FR_OK)
        return fr;
    return process_match(root, op, fcb, &info, name, path, false);
}

#endif
