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
 * @brief Two-slot CP/M file cache, handle reuse, eviction and synchronization.
 */

#include <stdio.h>
#include <string.h>

#include "internal.h"
#include "simh/image.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "compiler.h"
#include "harvard.h"

#if FEAT_CPM_FAT
/** @brief Number of simultaneously cached open files. */
#define FILE_SLOTS 2

/** @brief File slots shared by standalone and exported drives. */
static file_slot_t files[FILE_SLOTS];
/** @brief Index of the most recently used slot. */
static uint8_t last_file;

/** @brief Check the volume and working directory of a cached path.
 * @param slot Cache slot to check.
 * @return True when the file remains on the current volume and a relative path retains its original base.
 */
static bool mount_valid(const file_slot_t* slot)
{
    const FFOBJID* obj = &slot->file.obj;
    return obj->fs && obj->fs->fs_type && obj->fs->id == obj->id &&
        (slot->path[0] == '/' || obj->fs->cdir == slot->cdir);
}

/** @brief Close an occupied file slot and release it on success or a stale object.
 * @param slot Cache slot to close. I/O failures preserve it for retry.
 * @return FatFs close result, or FR_OK for a free slot.
 */
FRESULT cache_close_slot(file_slot_t* slot)
{
    if (!slot->valid)
        return FR_OK;
    FRESULT fr = f_close(&slot->file);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        slot->valid = false;
    return fr;
}

/** @brief Flush or close the cached files in a drive directory.
 * @param root Drive root selector, or NULL for all slots.
 * @param close True to close files, false to synchronize valid files.
 * @return First FatFs error, or FR_OK.
 */
static FRESULT sync_or_close(const char* root, bool close)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < FILE_SLOTS; i++) {
        file_slot_t* slot = &files[i];
        if (!slot->valid || !path_in_drive(slot->path, root))
            continue;
        FRESULT fr = close ? cache_close_slot(slot) :
            mount_valid(slot) ? f_sync(&slot->file) : FR_OK;
        if (result == FR_OK)
            result = fr;
    }
    return result;
}

FRESULT bdos_close_cache(void)
{
    return sync_or_close(NULL, true);
}

void bdos_drop_cache(void)
{
    for (uint8_t i = 0; i < FILE_SLOTS; i++)
        files[i].valid = false;
    search_drop();
}

/** @brief Close cached files and an active directory search in a drive directory.
 * @param root Drive root to match, or NULL to close all cached files.
 * @return First FatFs close error, or FR_OK.
 */
FRESULT cache_close_root(const char* root)
{
    FRESULT fr = sync_or_close(root, true);
    if (fr == FR_OK)
        fr = search_close_root(root);
    return fr;
}

/** @brief Sync cached files whose paths belong to the requested drive.
 * @param root Drive root to match, or NULL to sync all cached files.
 * @return First FatFs sync error, or FR_OK.
 */
FRESULT cache_sync(const char* root)
{
    return sync_or_close(root, false);
}

FRESULT bdos_close_all(bool force_search_close)
{
    FRESULT files = bdos_close_cache();
    if (files != FR_OK && !force_search_close)
        return files;
    FRESULT directory = search_close();
    return files == FR_OK ? directory : files;
}

/** @brief Find an occupied slot by pathname in the current FAT context.
 * @param path Validated FAT path.
 * @return The matching slot, or NULL.
 */
static file_slot_t* find_by_path(const char* path)
{
    for (uint8_t i = 0; i < FILE_SLOTS; i++)
        if (files[i].valid && mount_valid(&files[i]) &&
            strcasecmp(files[i].path, path) == 0)
            return &files[i];
    return NULL;
}

/** @brief Find an occupied cache slot by the FatFs directory entry or start cluster.
 * @param file Open FatFs object for comparison.
 * @return The matching slot, or NULL.
 */
static file_slot_t* find_by_identity(const FIL* file)
{
    for (uint8_t i = 0; i < FILE_SLOTS; i++)
        if (files[i].valid && ffw_same_file(&files[i].file, file))
            return &files[i];
    return NULL;
}

FRESULT bdos_close_file(const FIL* file, bool writers_only)
{
    file_slot_t* slot = find_by_identity(file);
    return slot && (!writers_only || (slot->file.flag & FA_WRITE)) ? cache_close_slot(slot) : FR_OK;
}

/** @brief Find a cached file by pathname or by probing its FAT identity.
 * @param path Validated FAT path.
 * @param out Matching slot, or NULL when no slot is found.
 * @return FR_OK if the lookup completes, or an error from opening or closing the probe.
 */
FRESULT cache_find_alias(const char* path, file_slot_t** out)
{
    *out = find_by_path(path);
    if (*out)
        return FR_OK;

    uint8_t i = 0;
    while (i < FILE_SLOTS && !files[i].valid)
        i++;
    if (i == FILE_SLOTS)
        return FR_OK;

    FIL probe;
    FRESULT fr = f_open(&probe, path, FA_READ);
    if (fr != FR_OK)
        return ffw_missing(fr) ? FR_OK : fr;
    *out = find_by_identity(&probe);
    return f_close(&probe);
}

/** @brief Select a free slot if possible and otherwise select the least recently used file.
 * @return The slot to reuse.
 */
static file_slot_t* eviction_slot(void)
{
    file_slot_t* next = &files[(last_file + 1) % FILE_SLOTS];
    return next->valid && !files[last_file].valid ? &files[last_file] : next;
}

/** @brief Reuse a compatible open file or install a new FatFs object in the cache.
 * @param path Validated FAT path.
 * @param mode FatFs access and creation flags.
 * @param fallback_ro True to fall back to FA_READ on a read-only file or write conflict.
 * @param out Open cache slot on success.
 * @return FR_OK or the FatFs status from the open, conflict check, or cache eviction.
 */
FRESULT cache_open(const char* path, uint8_t mode, bool fallback_ro, file_slot_t** out)
{
    file_slot_t* slot = NULL;
    for (uint8_t i = 0; i < FILE_SLOTS; i++) {
        file_slot_t* entry = &files[i];
        if (!entry->valid)
            continue;
        if (!mount_valid(entry)) {
            FRESULT fr = cache_close_slot(entry);
            if (fr != FR_OK && fr != FR_INVALID_OBJECT)
                return fr;
        } else if (slot == NULL && strcasecmp(entry->path, path) == 0) {
            slot = entry;
        }
    }
    uint8_t access = mode & (FA_READ | FA_WRITE);
    if (slot && fallback_ro && (slot->attr & AM_RDO)) {
        mode = access = FA_READ;
        fallback_ro = false;
    }
    if (slot && mode == access && (slot->file.flag & access) == access &&
        f_error(&slot->file) == FR_OK) {
        goto done;
    }
    if (slot) {
        FRESULT fr = cache_close_slot(slot);
        if (fr != FR_OK && fr != FR_INVALID_OBJECT)
            return fr;
    }
    if (!slot && (mode & FA_CREATE_NEW)) {
        slot = eviction_slot();
        FRESULT fr = cache_close_slot(slot);
        if (fr != FR_OK && fr != FR_INVALID_OBJECT)
            return fr;
    }

    FIL candidate;
    BYTE attr;
    FRESULT fr;
    for (;;) {
        fr = f_open(&candidate, path, mode);
        if (fr == FR_OK) {
            /* Capture DIR_Attr before any later call moves FatFs's shared window. */
            attr = (mode & FA_CREATE_NEW) ? AM_ARC :
                (candidate.dir_ptr ? candidate.dir_ptr[11] : candidate.obj.attr);
            if (simh_image_has_file(&candidate)) {
                f_close(&candidate);
                return FR_DENIED;
            }
            fr = fat_check_open(&candidate, (access & FA_WRITE) != 0);
            if (fr == FR_OK)
                break;
            f_close(&candidate);
        }
        if (!fallback_ro || (fr != FR_DENIED && fr != FR_WRITE_PROTECTED && fr != FR_LOCKED))
            return fr;
        fallback_ro = false;
        mode = access = FA_READ;
    }
    if (mode == access && f_size(&candidate) > FILE_LIMIT) {
        f_close(&candidate);
        printf_P(PSTR("CP/M file exceeds the maximum length: %s\n"), path);
        return FR_INVALID_PARAMETER;
    }

    file_slot_t* alias = find_by_identity(&candidate);
    if (alias) {
        slot = alias;
        fr = f_close(&candidate);
        if (fr != FR_OK)
            return fr;
        if ((slot->file.flag & access) == access && f_error(&slot->file) == FR_OK) {
            goto done;
        }
        fr = cache_close_slot(slot);
        if (fr != FR_OK)
            return fr;
        fr = f_open(&candidate, path, mode);
        if (fr != FR_OK)
            return fr;
        attr = candidate.dir_ptr ? candidate.dir_ptr[11] : candidate.obj.attr;
    }

    if (!slot) {
        slot = eviction_slot();
        fr = cache_close_slot(slot);
        if (fr != FR_OK && fr != FR_INVALID_OBJECT) {
            f_close(&candidate);
            return fr;
        }
    }

    slot->file = candidate;
    slot->cdir = candidate.obj.fs ? candidate.obj.fs->cdir : 0;
    slot->attr = attr;
    slot->valid = true;
    strcpy(slot->path, path);
    const char* slash = strrchr(path, '/');
    slot->dir_len = slash == NULL ? 0 : slash == path ? 1 : (uint8_t)(slash - path);
    fcb_setname(slot->fn, slash ? slash + 1 : path);
done:
    last_file = (uint8_t)(slot - files);
    *out = slot;
    return FR_OK;
}

/** @brief Check whether an occupied slot can satisfy a warm record lookup.
 * Unusual root spellings, lowercase or invalid FCB names, and stale mounts
 * return false so the caller falls back to path_exact() and cache_open().
 * @param slot Cache slot to check.
 * @param root Normalized drive root from path_root().
 * @param fn Eleven-byte FCB filename and attributes.
 * @param access Required FatFs access flags (FA_READ and optional FA_WRITE).
 * @return True when the slot unambiguously matches the request.
 */
static bool slot_matches(const file_slot_t* slot, const char* root, const uint8_t fn[11],
                         uint8_t access)
{
    if (!slot->valid || (slot->file.flag & access) != access || f_error(&slot->file) != FR_OK)
        return false;
    const uint8_t* s = slot->fn;
    for (uint8_t i = sizeof slot->fn; i; i--)
        if ((*fn++ & 0x7f) != *s++)
            return false;
    uint8_t dlen = slot->dir_len;
    if (dlen == 0) {
        if (root[0] != '.' || root[1] != '\0')
            return false;
    } else {
        const char* p = slot->path;
        do {
            if (*root++ != *p++)
                return false;
        } while (--dlen);
        if (*root != '\0')
            return false;
    }
    return mount_valid(slot);
}

/** @brief Resolve and open a record file when the warm-hit check misses.
 * Marked NOINLINE to keep the path buffer off the record transfer stack frame.
 * @param root Normalized FAT directory.
 * @param fn Eleven-byte FCB filename and attributes.
 * @param access Required FatFs access flags.
 * @param slot Open cache slot on success.
 * @return FR_OK or a path or FatFs error.
 */
static NOINLINE FRESULT open_on_miss(const char* root, const uint8_t fn[11],
                                     uint8_t access, file_slot_t** slot)
{
    char path[BDOS_PATH_MAX];
    FRESULT fr = path_exact(root, fn, path);
    if (fr != FR_OK)
        return fr;
    return cache_open(path, access, false, slot);
}

/** @brief Get an exact file with the access needed for record I/O.
 * @param root Normalized FAT directory.
 * @param fcb FCB holding an exact filename.
 * @param writing True when write access is required.
 * @param slot Open cache slot on success.
 * @return FR_OK or a path or FatFs error.
 */
FRESULT cache_open_record(const char* root, const fcb_t* fcb, bool writing, file_slot_t** slot)
{
    uint8_t access = FA_READ | (writing ? FA_WRITE : 0);
    for (uint8_t n = 0; n < FILE_SLOTS; n++) {
        uint8_t idx = (uint8_t)((last_file + n) % FILE_SLOTS);
        if (slot_matches(&files[idx], root, fcb->fn, access)) {
            last_file = idx;
            *slot = &files[idx];
            return FR_OK;
        }
    }
    return open_on_miss(root, fcb->fn, access, slot);
}
#endif
