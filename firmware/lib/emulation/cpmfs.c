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
 * @brief Shared CP/M filesystem operations over FatFs.
 *
 * Path resolution and file identity checks feed the two-slot file cache.
 * Record helpers operate on the cached FIL objects and encode CP/M extent
 * state in the FCB. Directory helpers use separate cursors for standalone
 * sectors and CP/NET entries.
 */

#include <stdio.h>
#include <string.h>

#include "cpmfs.h"
#include "diskimg.h"
#include "fat.h"
#include "ffwrap.h"
#include "compiler.h"
#include "harvard.h"

#if FEAT_CPM_FAT
/** @brief Number of simultaneously cached open files. */
#define FILE_SLOTS 2
/** @brief Byte span covered by a physical directory entry. */
#define PHYSICAL_EXTENT (CPMFS_EXTENTS_PER_ENTRY * EXTSIZ)
_Static_assert(FILE_LIMIT / PHYSICAL_EXTENT <= UINT8_MAX, "physical extent index must fit");

/** @brief File object and the context needed to reuse its path safely. */
typedef struct {
    FIL file; /**< Cached FatFs object. */
    DWORD cdir; /**< FAT working directory cluster at open time. */
    uint8_t fn[11]; /**< Canonical uppercase 7-bit CP/M filename. */
    uint8_t dir_len; /**< Directory prefix length in path, or zero for the current directory. */
    bool valid; /**< Whether the slot owns an open object. */
    BYTE attr; /**< Cached FAT directory attributes (with AM_ARC set after writes). */
    char path[CPMFS_PATH_MAX]; /**< Qualified path used to open the file. */
} file_slot_t;

/** @brief File slots shared by the standalone and CP/NET adapters. */
static file_slot_t files[FILE_SLOTS];
/** @brief Index of the most recently used slot. */
static uint8_t last_file;

/** @brief FAT directory cursor and CP/M extent enumeration state. */
typedef struct {
    DIR dir; /**< Open FatFs directory object. */
    char root[CPMFS_ROOT_MAX]; /**< Search directory path. */
    uint8_t name[11]; /**< Current file's CP/M name and attributes. */
    uint8_t mask[11]; /**< Name filter used when match_all is false. */
    uint8_t user; /**< User number returned in synthesized entries. */
    uint8_t extent; /**< Requested extent, or a question mark for all extents. */
    uint32_t size; /**< Current file size in bytes. */
    uint8_t physical; /**< Index of the next 64 KiB physical extent, up to 128 at EOF. */
    bool match_all; /**< Whether to skip the name filter. */
    bool open; /**< Whether the FatFs directory object still needs closing. */
} search_t;

/** @brief FAT write date/time shared by all extents of the current standalone file. */
static uint8_t entry_mtime[4];
/** @brief Active FAT directory cursor for both BDOS clients. */
static search_t directory_search;

/** @brief Prefix full CP/M 3 searches with a directory label. */
#if FEAT_CPNET_FAT_CPM3
static bool directory_label;
#else
static const bool directory_label = false;
#endif

/** @brief Reserve slot three for ZSDOS modification stamps on standalone searches. */
#if FEAT_CPNET_FAT
static bool directory_stamped;
#else
static const bool directory_stamped = true;
#endif

static struct {
    dir_t entries[4]; /**< Four directory slots, including optional label or stamps. */
    uint8_t matches; /**< Bit mask of matching slots still to return. */
    uint8_t slot; /**< Most recently returned matching slot. */
    uint8_t extent; /**< Requested extent, or a question mark for all extents. */
    uint16_t sectors; /**< Number of sectors generated so far. */
    FRESULT pending; /**< Status to return after all pending slots are delivered. */
} directory_record; /**< Sector buffer and state for pending matches. */

/** @brief Resolve the default drive directory.
 * @param root Root selector or NULL.
 * @return The requested path, or a dot for the current FAT directory.
 */
static const char* dir_path(const char* root)
{
    return root == NULL || root[0] == '\0' ? "." : root;
}

/** @brief Measure a normalized directory path.
 * @param root Nonempty FAT path.
 * @return Length excluding the NUL and redundant trailing slashes.
 */
static size_t root_length(const char* root)
{
    size_t len = strlen(root);
    while (len > 1 && root[len - 1] == '/')
        len--;
    return len;
}

/** @brief Append a short filename to a drive directory.
 * @param out Destination path buffer.
 * @param capacity Buffer capacity including the NUL.
 * @param dir FAT directory path.
 * @param name NUL-terminated FAT short filename.
 * @return True when the complete path fits.
 */
static bool join_path(char* out, size_t capacity, const char* dir, const char* name)
{
    size_t len = root_length(dir);
    if (len == 1 && dir[0] == '.')
        len = 0;
    bool slash = len > 0 && dir[len - 1] != '/';
    size_t name_len = strlen(name);
    if (len + slash + name_len >= capacity)
        return false;
    memcpy(out, dir, len);
    if (slash)
        out[len++] = '/';
    memcpy(out + len, name, name_len + 1);
    return true;
}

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

/** @brief Recognize a missing file or directory.
 * @param fr FatFs result.
 * @return True for FR_NO_FILE or FR_NO_PATH.
 */
static bool missing(FRESULT fr)
{
    return fr == FR_NO_FILE || fr == FR_NO_PATH;
}

/** @brief Close an occupied file slot and release it on success or a stale object.
 * @param slot Cache slot to close. I/O failures preserve it for retry.
 * @return FatFs close result, or FR_OK for a free slot.
 */
static FRESULT close_slot(file_slot_t* slot)
{
    if (!slot->valid)
        return FR_OK;
    FRESULT fr = f_close(&slot->file);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        slot->valid = false;
    return fr;
}

/** @brief Check whether a path belongs directly to a drive directory.
 * @param path Cached or proposed FAT file path.
 * @param root Drive root selector, or NULL to match any file.
 * @return True if the file is directly within the selected directory.
 */
static bool in_drive(const char* path, const char* root)
{
    if (root == NULL)
        return true;
    root = dir_path(root);
    size_t len = root_length(root);
    if (len == 1 && root[0] == '.') {
        if (path[0] == '/')
            return false;
    } else {
        if (strncasecmp(path, root, len) != 0)
            return false;
        if (root[len - 1] != '/' && path[len++] != '/')
            return false;
        path += len;
    }

    return strchr(path, '/') == NULL;
}

/** @brief Flush or close the cached files in a drive directory.
 * @param root Drive root selector, or NULL for all slots.
 * @param close True to close files, false to synchronize valid files.
 * @return First FatFs error, or FR_OK.
 */
static FRESULT cache_action(const char* root, bool close)
{
    FRESULT result = FR_OK;
    for (uint8_t i = 0; i < FILE_SLOTS; i++) {
        file_slot_t* slot = &files[i];
        if (!slot->valid || !in_drive(slot->path, root))
            continue;
        FRESULT fr = close ? close_slot(slot) :
            mount_valid(slot) ? f_sync(&slot->file) : FR_OK;
        if (result == FR_OK)
            result = fr;
    }
    return result;
}

FRESULT cpmfs_close_cache(void)
{
    return cache_action(NULL, true);
}

FRESULT cpmfs_close_root(const char* root)
{
    FRESULT fr = cache_action(root, true);
    if (fr == FR_OK && (directory_search.open || directory_record.matches) &&
        (!root || !strcasecmp(root, directory_search.root)))
        fr = cpmfs_close_search();
    return fr;
}

FRESULT cpmfs_sync(const char* root)
{
    return cache_action(root, false);
}

/** @brief Find an occupied slot by pathname in the current FAT context.
 * @param path Validated FAT path.
 * @return The matching slot, or NULL.
 */
static file_slot_t* cached_path(const char* path)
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
static file_slot_t* cached_file(const FIL* file)
{
    for (uint8_t i = 0; i < FILE_SLOTS; i++)
        if (files[i].valid && ffw_same_file(&files[i].file, file))
            return &files[i];
    return NULL;
}

FRESULT cpmfs_close_file(const FIL* file, bool writers_only)
{
    file_slot_t* slot = cached_file(file);
    return slot && (!writers_only || (slot->file.flag & FA_WRITE)) ? close_slot(slot) : FR_OK;
}

/** @brief Find a cached file by pathname or by probing its FAT identity.
 * @param path Validated FAT path.
 * @param out Matching slot, or NULL when no slot is found.
 * @return FR_OK if the lookup completes, or an error from opening or closing the probe.
 */
static FRESULT cached_alias(const char* path, file_slot_t** out)
{
    *out = cached_path(path);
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
        return missing(fr) ? FR_OK : fr;
    *out = cached_file(&probe);
    return f_close(&probe);
}

/** @brief Release the FatFs cursor and retain it for retry on a close error.
 * @param search Search state holding the cursor.
 * @return FatFs close result, or FR_OK if no cursor is open.
 */
static FRESULT close_search_area(search_t* search)
{
    if (!search->open)
        return FR_OK;
    FRESULT fr = f_closedir(&search->dir);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search->open = false;
    return fr;
}

FRESULT cpmfs_close_search(void)
{
    cpmfs_invalidate();
    return close_search_area(&directory_search);
}

/** @brief End a directory search affected by a mutation.
 * @param path Qualified FAT filename being changed.
 * @return FatFs close status, or FR_OK when the search is unaffected.
 */
static FRESULT close_searches_for_path(const char* path)
{
    if ((directory_search.open || directory_record.matches) && in_drive(path, directory_search.root))
        return cpmfs_close_search();
    return FR_OK;
}

void cpmfs_invalidate(void)
{
    directory_record.matches = 0;
    directory_record.pending = FR_NO_FILE;
}

FRESULT cpmfs_close_all(void)
{
    FRESULT files = cpmfs_close_cache();
    FRESULT directory = cpmfs_close_search();
    return files == FR_OK ? directory : files;
}

/** @brief Check the limits shared by the file adapters.
 * @param root Normalized FAT directory path.
 * @param user Requested CP/M user number.
 * @return True when the directory path and user number fit.
 */
static bool valid_root_user(const char* root, uint8_t user)
{
    return user <= CPMFS_MAX_USER && root_length(root) < CPMFS_ROOT_MAX;
}

/** @brief Convert a concrete FCB filename into a qualified path.
 * @param root Normalized drive root.
 * @param name Eleven-byte CP/M filename.
 * @param path Destination FAT path.
 * @return FR_OK or FR_INVALID_NAME.
 */
static FRESULT exact_path(const char* root, const uint8_t* name,
                          char path[CPMFS_PATH_MAX])
{
    char short_name[13];
    if (!fcb_fatname(short_name, name))
        return FR_INVALID_NAME;
    return join_path(path, CPMFS_PATH_MAX, root, short_name) ? FR_OK : FR_INVALID_NAME;
}

/** @brief Validate a drive and resolve a concrete FCB filename.
 * @param root Drive root selector.
 * @param user Requested CP/M user number.
 * @param name Eleven-byte CP/M filename.
 * @param out Destination FAT path.
 * @return FR_OK, FR_INVALID_PARAMETER for an invalid root or user, or FR_INVALID_NAME.
 */
static FRESULT file_path(const char* root, uint8_t user, const uint8_t* name,
                       char out[CPMFS_PATH_MAX])
{
    root = dir_path(root);
    return valid_root_user(root, user) ? exact_path(root, name, out) : FR_INVALID_PARAMETER;
}

/** @brief Detect a CP/M wildcard in an FCB name.
 * @param name Eleven-byte FCB filename and attributes.
 * @return True if any byte encodes a question mark after masking its attribute bit.
 */
static bool wildcard(const uint8_t* name)
{
    for (uint8_t i = 0; i < 11; i++)
        if ((name[i] & 0x7f) == '?')
            return true;
    return false;
}

/* Round-trip the short name before matching so OEM bytes and other names
 * outside the CP/M namespace cannot alias a guest filename. */
/** @brief Convert a regular FAT file whose short name fits the CP/M namespace.
 * @param info FAT directory entry.
 * @param name Destination for the eleven-byte name.
 * @return True if the entry is an exposed file.
 */
static bool exposed(const FILINFO* info, uint8_t name[11])
{
    if (info->fattrib & AM_DIR)
        return false;
    char short_name[13];
    return fcb_short_name(info->fname, name, short_name);
}

/** @brief Report and reject files beyond the supported extent range.
 * @param info FAT file metadata.
 * @return True if the size can be represented in CP/M.
 */
static bool representable(const FILINFO* info)
{
    if (info->fsize <= FILE_LIMIT)
        return true;
    printf_P(PSTR("CP/M file exceeds the maximum length: %s\n"), info->fname);
    return false;
}

/** @brief Read directory entries until a regular CP/M short name is found.
 * @param dir Open FAT directory.
 * @param info Metadata of the matching entry.
 * @param name Eleven-byte name of the matching entry.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_exposed(DIR* dir, FILINFO* info, uint8_t name[11])
{
    for (;;) {
        FRESULT fr = f_readdir(dir, info);
        if (fr != FR_OK)
            return fr;
        if (info->fname[0] == '\0')
            return FR_NO_FILE;
        if (exposed(info, name))
            return FR_OK;
    }
}

/** @brief Find the next representable file that matches the CP/M pattern.
 * @param dir Open FAT directory.
 * @param mask Eleven-byte CP/M search pattern.
 * @param info Metadata of the matching entry.
 * @param name Eleven-byte name of the matching entry.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_match(DIR* dir, const uint8_t* mask, FILINFO* info,
                          uint8_t name[11])
{
    FRESULT fr;
    while ((fr = next_exposed(dir, info, name)) == FR_OK)
        if (fcb_match(mask, name) && representable(info))
            break;
    return fr;
}

/** @brief Read regular-file metadata for a qualified path within the CP/M size limit.
 * @param path FAT path to examine.
 * @param info Resulting metadata.
 * @return FR_OK, FR_NO_FILE for a directory, FR_INVALID_PARAMETER for excess size, or a FatFs error.
 */
static FRESULT stat_file(const char* path, FILINFO* info)
{
    FRESULT fr = f_stat(path, info);
    if (fr == FR_OK && (info->fattrib & AM_DIR))
        return FR_NO_FILE;
    if (fr == FR_OK && !representable(info))
        return FR_INVALID_PARAMETER;
    return fr;
}

/** @brief Resolve the first representable file that matches a wildcard.
 * @param root Normalized FAT directory.
 * @param mask Eleven-byte CP/M filename pattern.
 * @param info Matching file metadata.
 * @param path Qualified path of the match.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a path or FatFs error.
 */
static FRESULT lookup_pattern(const char* root, const uint8_t* mask, FILINFO* info,
                              char path[CPMFS_PATH_MAX])
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, root);
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fr = next_match(&dir, mask, info, name);
    FRESULT closed = f_closedir(&dir);
    if (fr == FR_OK && !join_path(path, CPMFS_PATH_MAX, root, info->fname))
        return FR_INVALID_NAME;
    return fr == FR_OK ? closed : fr;
}

/** @brief Resolve file metadata through exact stat or a wildcard directory scan.
 * @param root Normalized FAT directory.
 * @param name Eleven-byte CP/M filename or pattern.
 * @param info Matching file metadata.
 * @param path Qualified path of the match.
 * @return FR_OK for a match, or a path or FatFs error.
 */
static FRESULT lookup_file(const char* root, const uint8_t* name, FILINFO* info,
                           char path[CPMFS_PATH_MAX])
{
    if (wildcard(name))
        return lookup_pattern(root, name, info, path);
    FRESULT fr = exact_path(root, name, path);
    return fr == FR_OK ? stat_file(path, info) : fr;
}

FRESULT cpmfs_find_file(const char* root, uint8_t user, const uint8_t* name,
                       char out[CPMFS_PATH_MAX], FILINFO* info)
{
    root = dir_path(root);
    if (!valid_root_user(root, user))
        return FR_INVALID_PARAMETER;
    return lookup_file(root, name, info, out);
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
static FRESULT open_cached(const char* path, uint8_t mode, bool fallback_ro, file_slot_t** out)
{
    file_slot_t* slot = NULL;
    for (uint8_t i = 0; i < FILE_SLOTS; i++) {
        file_slot_t* entry = &files[i];
        if (!entry->valid)
            continue;
        if (!mount_valid(entry)) {
            FRESULT fr = close_slot(entry);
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
        FRESULT fr = close_slot(slot);
        if (fr != FR_OK && fr != FR_INVALID_OBJECT)
            return fr;
    }
    if (!slot && (mode & FA_CREATE_NEW)) {
        slot = eviction_slot();
        FRESULT fr = close_slot(slot);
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
            if (diskimg_has_file(&candidate)) {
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

    file_slot_t* alias = cached_file(&candidate);
    if (alias) {
        slot = alias;
        fr = f_close(&candidate);
        if (fr != FR_OK)
            return fr;
        if ((slot->file.flag & access) == access && f_error(&slot->file) == FR_OK) {
            goto done;
        }
        fr = close_slot(slot);
        if (fr != FR_OK)
            return fr;
        fr = f_open(&candidate, path, mode);
        if (fr != FR_OK)
            return fr;
        attr = candidate.dir_ptr ? candidate.dir_ptr[11] : candidate.obj.attr;
    }

    if (!slot) {
        slot = eviction_slot();
        fr = close_slot(slot);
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

/** @brief Compute the record count of one logical extent.
 * @param bytes File length remaining from the extent start.
 * @return The rounded-up record count, capped at 128.
 */
static uint8_t extent_records(uint32_t bytes)
{
    if (bytes >= EXTSIZ)
        return RECCNT;
    return ((uint16_t)bytes + (uint16_t)(RECSIZ - 1)) / (uint16_t)RECSIZ;
}

/** @brief Encode FAT read-only, system, and archive attributes in an FCB extension.
 * @param name Eleven-byte FCB filename and attributes.
 * @param attr FAT attribute bits.
 */
static void file_attributes(uint8_t* name, BYTE attr)
{
    name[8] = (name[8] & 0x7f) | ((attr & AM_RDO) ? 0x80 : 0);
    name[9] = (name[9] & 0x7f) | ((attr & AM_SYS) ? 0x80 : 0);
    name[10] = (name[10] & 0x7f) | ((attr & AM_ARC) ? 0 : 0x80);
}

/* Allocation words represent offsets within one file, with zero unused. */
/** @brief Write eight little-endian allocation words, with zero for unused blocks.
 * @param out Destination for the sixteen allocation bytes.
 * @param position Byte position within the physical extent.
 * @param size File size in bytes.
 */
static void fill_allocation(uint8_t* out, uint32_t position, uint32_t size)
{
    uint16_t word = CPMFS_DIR_BLOCKS +
        ((position / PHYSICAL_EXTENT * PHYSICAL_EXTENT) >> CPMFS_BLOCK_SHIFT);
    uint16_t end = CPMFS_DIR_BLOCKS + ((size + CPMFS_BLOCK_SIZE - 1) >> CPMFS_BLOCK_SHIFT);
    if (end > CPMFS_TOTAL_BLOCKS)
        end = CPMFS_TOTAL_BLOCKS;
    for (uint8_t i = 0; i < 8; i++, word++) {
        uint16_t entry = word < end ? word : 0;
        *out++ = (uint8_t)entry;
        *out++ = entry >> 8;
    }
}

/** @brief Refresh record count and allocation words for an FCB position.
 * @param fcb FCB to update.
 * @param slot Open file supplying its current size.
 * @param position Byte position within the file.
 */
static void update_fcb_extent(fcb_t* fcb, const file_slot_t* slot, uint32_t position)
{
    uint32_t extent_start = position - position % EXTSIZ;
    uint32_t size = f_size(&slot->file);
    fcb->rc = extent_start < size ? extent_records(size - extent_start) : 0;
    fill_allocation(fcb->al, position, size);
}

/** @brief Set the sequential fields and refresh their extent metadata.
 * @param fcb FCB to update.
 * @param slot Open file supplying its current size.
 * @param position New sequential byte position.
 */
static void update_fcb_position(fcb_t* fcb, const file_slot_t* slot, uint32_t position)
{
    fcb_setseq(fcb, position);
    update_fcb_extent(fcb, slot, position);
}

/** @brief Open or create a file and populate the CP/M extent and attributes.
 * @param root Normalized FAT directory.
 * @param fcb File name or open pattern and extent to update.
 * @param make True to create a new file.
 * @param drive_ro Effective drive write protection.
 * @param byte_count Optional last-record byte-count destination.
 * @return FR_OK or a path or FatFs error.
 */
static FRESULT op_open(const char* root, fcb_t* fcb, bool make, bool drive_ro,
                       uint8_t* byte_count)
{
    uint8_t mode = FA_READ | FA_WRITE;
    FRESULT fr;
    char path[CPMFS_PATH_MAX];

    if (!make && wildcard(fcb->fn)) {
        FILINFO info;
        fr = lookup_pattern(root, fcb->fn, &info, path);
        if (fr != FR_OK)
            return fr;
        fcb_setname(fcb->fn, info.fname);
        if ((info.fattrib & AM_RDO) || drive_ro)
            mode = FA_READ;
    } else {
        fr = exact_path(root, fcb->fn, path);
        if (fr != FR_OK)
            return fr;
        if (make)
            mode |= FA_CREATE_NEW;
        else if (drive_ro)
            mode = FA_READ;
    }

    file_slot_t* slot;
    fr = open_cached(path, mode, !make && (mode & FA_WRITE) != 0, &slot);
    if (fr != FR_OK)
        return fr;
    if (make) {
        fr = close_searches_for_path(path);
        if (fr != FR_OK)
            return fr;
        fcb_setseq(fcb, 0);
        fcb->s1 = 0;
    } else {
        fcb->s2 = 0;
        file_attributes(fcb->fn, slot->attr);
    }
    update_fcb_extent(fcb, slot, fcb_seqoffset(fcb));
    if (byte_count)
        *byte_count = FEAT_CPNET_FAT_CPM3 ? f_size(&slot->file) % RECSIZ : 0;
    return FR_OK;
}

FRESULT cpmfs_user_open(const char* root, uint8_t user, fcb_t* fcb, bool drive_ro,
                        uint8_t* byte_count)
{
    root = dir_path(root);
    return valid_root_user(root, user) ? op_open(root, fcb, false, drive_ro, byte_count) :
        FR_INVALID_PARAMETER;
}

/** @brief Close a cached file or validate an uncached file by its exact FCB name.
 * @param root Normalized FAT directory.
 * @param fcb FCB holding an exact filename.
 * @return FR_OK or the lookup or close status.
 */
static FRESULT op_close(const char* root, const fcb_t* fcb)
{
    char path[CPMFS_PATH_MAX];
    FRESULT fr = exact_path(root, fcb->fn, path);
    if (fr != FR_OK)
        return fr;
    file_slot_t* slot;
    fr = cached_alias(path, &slot);
    if (fr != FR_OK)
        return fr;
    if (slot)
        return close_slot(slot);
    FILINFO info;
    return stat_file(path, &info);
}

/** @brief Check whether an occupied slot can satisfy a warm record lookup.
 * Unusual root spellings, lowercase or invalid FCB names, and stale mounts
 * return false so the caller falls back to exact_path() and open_cached().
 * @param slot Cache slot to check.
 * @param root Normalized drive root from dir_path().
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
 * Marked NOINLINE to keep the path buffer off record_io()'s stack frame.
 * @param root Normalized FAT directory.
 * @param fn Eleven-byte FCB filename and attributes.
 * @param access Required FatFs access flags.
 * @param slot Open cache slot on success.
 * @return FR_OK or a path or FatFs error.
 */
static NOINLINE FRESULT open_record_slow(const char* root, const uint8_t fn[11],
                                         uint8_t access, file_slot_t** slot)
{
    char path[CPMFS_PATH_MAX];
    FRESULT fr = exact_path(root, fn, path);
    if (fr != FR_OK)
        return fr;
    return open_cached(path, access, false, slot);
}

/** @brief Get an exact file with the access needed for record I/O.
 * @param root Normalized FAT directory.
 * @param fcb FCB holding an exact filename.
 * @param writing True when write access is required.
 * @param slot Open cache slot on success.
 * @return FR_OK or a path or FatFs error.
 */
static FRESULT open_record(const char* root, const fcb_t* fcb, bool writing, file_slot_t** slot)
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
    return open_record_slow(root, fcb->fn, access, slot);
}

/** @brief Position a file at an exact byte offset, skipping redundant seeks.
 * @param file Open FatFs file.
 * @param offset Required byte position.
 * @return FR_OK, FR_INT_ERR if the seek was clipped, or a FatFs error.
 */
static FRESULT seek_file(FIL* file, uint32_t offset)
{
    if (offset == f_tell(file))
        return FR_OK;
    FRESULT fr = f_lseek(file, offset);
    return fr == FR_OK && offset != f_tell(file) ? FR_INT_ERR : fr;
}

/** @brief Extend a file with zero bytes up to a requested position.
 * @param file Writable FatFs file.
 * @param offset First byte past the zero-filled gap.
 * @return FR_OK or the seek or write error.
 */
static FRESULT fill_gap(FIL* file, uint32_t offset)
{
    uint8_t zero[RECSIZ] = { 0 };
    FRESULT fr = seek_file(file, f_size(file));
    while (fr == FR_OK && f_tell(file) < offset) {
        uint32_t remaining = offset - f_tell(file);
        UINT count, length = remaining < RECSIZ ? (UINT)remaining : RECSIZ;
        fr = ffw_write_exact(file, zero, length, &count);
    }
    return fr;
}

uint8_t cpmfs_transfer_record(const char* root, uint8_t user, fcb_t* fcb, uint8_t mode,
                              uint8_t buffer[RECSIZ], FRESULT* out_fr)
{
    FRESULT ignored;
    FRESULT* fr = out_fr ? out_fr : &ignored;
    *fr = FR_OK;
    root = dir_path(root);
    if (!valid_root_user(root, user)) {
        *fr = FR_INVALID_PARAMETER;
        return CPMFS_ERROR;
    }
    bool random = mode & CPMFS_RANDOM_READ;
    bool writing = mode & CPMFS_SEQ_WRITE;
    uint32_t offset = random ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT) {
        if (random)
            return CPMFS_RECORD_RANGE;
        return writing ? CPMFS_DISK_FULL : CPMFS_EOF;
    }

    file_slot_t* slot;
    *fr = open_record(root, fcb, writing, &slot);
    if (*fr != FR_OK)
        return CPMFS_ERROR;

    FIL* file = &slot->file;
    uint32_t size = f_size(file);
    if (!writing && offset >= size)
        return random && offset / EXTSIZ > (size ? (size - 1) / EXTSIZ : 0)
            ? CPMFS_UNWRITTEN_EXTENT : CPMFS_EOF;

    *fr = offset > size ? fill_gap(file, offset) : seek_file(file, offset);
    UINT count;
    if (writing) {
        if (*fr == FR_OK)
            *fr = ffw_write_exact(file, buffer, RECSIZ, &count);
        if (*fr != FR_OK)
            return *fr == FR_DENIED ? CPMFS_DISK_FULL : CPMFS_ERROR;
        slot->attr |= AM_ARC;
    } else {
        if (*fr == FR_OK)
            *fr = f_read(file, buffer, RECSIZ, &count);
        if (*fr != FR_OK)
            return CPMFS_ERROR;
        if (!count)
            return CPMFS_EOF;
        memset(buffer + count, 0x1a, RECSIZ - count);
    }
    update_fcb_position(fcb, slot, random ? offset : offset + RECSIZ);
    return CPMFS_OK;
}

#if FEAT_CPNET_FAT_CPM3
/** @brief Truncate and synchronize a writable cached file.
 * @param slot Writable cache slot.
 * @param offset Desired file length in bytes.
 * @return FR_OK or the seek, truncate, or sync error.
 */
static FRESULT shrink_file(file_slot_t* slot, uint32_t offset)
{
    FRESULT fr = seek_file(&slot->file, offset);
    if (fr == FR_OK)
        fr = f_truncate(&slot->file);
    if (fr == FR_OK) {
        slot->attr |= AM_ARC;
        fr = f_sync(&slot->file);
    }
    return fr;
}

/** @brief Truncate at the FCB random record position and refresh its extent fields.
 * @param root Normalized FAT directory.
 * @param fcb Filename and random position, with sequential fields updated on success.
 * @param fr FatFs status when a file operation is attempted.
 * @return CP/M success, range, or error status.
 */
static uint8_t op_truncate(const char* root, fcb_t* fcb, FRESULT* fr)
{
    uint32_t offset = fcb_randoffset(fcb);
    if (offset >= FILE_LIMIT)
        return CPMFS_RECORD_RANGE;

    file_slot_t* slot;
    *fr = open_record(root, fcb, true, &slot);
    if (*fr != FR_OK)
        return CPMFS_ERROR;

    if (offset > f_size(&slot->file))
        return CPMFS_ERROR;
    if (offset < f_size(&slot->file))
        *fr = shrink_file(slot, offset);
    if (*fr != FR_OK)
        return CPMFS_ERROR;

    update_fcb_position(fcb, slot, offset);
    return CPMFS_OK;
}

FRESULT cpmfs_set_byte_count(const char* root, uint8_t user, const uint8_t* name, uint8_t count)
{
    if (count >= RECSIZ)
        return FR_INVALID_PARAMETER;
    char path[CPMFS_PATH_MAX];
    FRESULT fr = file_path(root, user, name, path);
    if (fr != FR_OK)
        return fr;

    file_slot_t* slot;
    fr = open_cached(path, FA_READ | FA_WRITE, false, &slot);
    if (fr != FR_OK)
        return fr;
    uint32_t size = f_size(&slot->file);
    if (size == 0)
        return count == 0 ? FR_OK : FR_INVALID_PARAMETER;
    uint32_t end = (fcb_record_count(size) - 1) * RECSIZ + (count ? count : RECSIZ);
    if (end < size)
        return shrink_file(slot, end);
    if (end > size) {
        fr = fill_gap(&slot->file, end);
        if (fr == FR_OK) {
            slot->attr |= AM_ARC;
            fr = f_sync(&slot->file);
        }
    }
    return fr;
}

#endif

/** @brief Store the rounded-up record count of an exact or wildcard file in the FCB.
 * @param root Normalized FAT directory.
 * @param fcb File selector and destination random record fields.
 * @return FR_OK or a lookup or synchronization error.
 */
static FRESULT op_file_size(const char* root, fcb_t* fcb)
{
    char path[CPMFS_PATH_MAX];
    FILINFO info;
    bool pattern = wildcard(fcb->fn);
    FRESULT fr = pattern ? lookup_pattern(root, fcb->fn, &info, path) :
        exact_path(root, fcb->fn, path);
    if (fr != FR_OK)
        return fr;

    file_slot_t* slot;
    fr = cached_alias(path, &slot);
    if (fr != FR_OK)
        return fr;
    if (slot) {
        info.fsize = f_size(&slot->file);
    } else if (!pattern) {
        fr = stat_file(path, &info);
    }
    if (fr == FR_OK)
        fcb_setrand(fcb, fcb_record_count(info.fsize));
    return fr;
}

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
static NOINLINE FRESULT set_mtime_buf(const char* root, uint8_t user, const uint8_t* name,
                                      uint16_t date, uint16_t time, char path[CPMFS_PATH_MAX])
{
    FILINFO info;
    FRESULT fr = file_path(root, user, name, path);
    if (fr != FR_OK)
        return fr;
    /* Flush pending writes before replacing their timestamp. */
    fr = fat_guard_mutation(path, true);
    if (fr != FR_OK)
        return fr;
    fr = stat_file(path, &info);
    if (fr != FR_OK)
        return fr;
    if (info.fattrib & AM_RDO)
        return FR_DENIED;
    info.fdate = date;
    info.ftime = time;
    return f_utime(path, &info);
}

NOINLINE FRESULT cpmfs_set_mtime(const char* root, uint8_t user, const uint8_t* name,
                                 uint16_t date, uint16_t time)
{
    char path[CPMFS_PATH_MAX];
    return set_mtime_buf(root, user, name, date, time, path);
}

/** @brief Resolve a rename template by copying wildcard bytes from the source name.
 * @param root Normalized FAT directory.
 * @param pattern Eleven-byte target template.
 * @param name Eleven-byte source filename.
 * @param target Qualified target path.
 * @return FR_OK or FR_INVALID_NAME.
 */
static FRESULT rename_target(const char* root, const uint8_t* pattern, const uint8_t* name,
                             char target[CPMFS_PATH_MAX])
{
    uint8_t merged[11];
    for (uint8_t i = 0; i < sizeof merged; i++)
        merged[i] = (pattern[i] & 0x7f) == '?' ? name[i] : pattern[i];
    return exact_path(root, merged, target);
}

/** @brief Check conflicts and apply an unlink, rename, or attribute change.
 * @param op CP/M mutation function number.
 * @param path Qualified source path.
 * @param target Qualified rename target for F_RENAME.
 * @param fcb Attribute bits for F_ATTRIB.
 * @return FatFs operation or search cleanup status.
 */
static FRESULT mutate_file(uint8_t op, const char* path, const char* target, const fcb_t* fcb)
{
    FRESULT fr = fat_guard_mutation(path, true);
    if (fr != FR_OK)
        return fr;
    if (op == F_DELETE)
        fr = f_unlink(path);
    else if (op == F_RENAME)
        fr = f_rename(path, target);
    else {
        BYTE attr = 0;
        if (fcb->fn[8] & 0x80)
            attr |= AM_RDO;
        if (fcb->fn[9] & 0x80)
            attr |= AM_SYS;
        if (!(fcb->fn[10] & 0x80))
            attr |= AM_ARC;
        fr = f_chmod(path, attr, AM_RDO | AM_SYS | AM_ARC);
    }
    if (fr == FR_OK)
        fr = close_searches_for_path(path);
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
    if (!missing(fr))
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
    while ((fr = next_match(&dir, same_target, &info, other_name)) == FR_OK) {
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
static FRESULT mutate_one(const char* root, uint8_t op, const fcb_t* fcb,
                          const FILINFO* info, const uint8_t name[11], const char* source,
                          bool preflight_only)
{
    char target[CPMFS_PATH_MAX];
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
    return mutate_file(op, source, target, fcb);
}

/** @brief Visit all matching files for a wildcard mutation.
 * @param root Normalized FAT directory.
 * @param op CP/M mutation function number.
 * @param fcb Source pattern and operation-specific fields.
 * @param preflight_only True to validate rename destinations without changing files.
 * @return FR_NO_FILE if no file matches, otherwise operation or FatFs close status.
 */
static FRESULT mutate_pattern(const char* root, uint8_t op, const fcb_t* fcb,
                              bool preflight_only)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, root);
    if (fr != FR_OK)
        return fr;
    FILINFO info;
    uint8_t name[11];
    bool matched = false;
    while ((fr = next_match(&dir, fcb->fn, &info, name)) == FR_OK) {
        char source[CPMFS_PATH_MAX];
        if (!join_path(source, sizeof source, root, info.fname)) {
            fr = FR_INVALID_NAME;
            break;
        }
        fr = mutate_one(root, op, fcb, &info, name, source, preflight_only);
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
static FRESULT op_mutate(const char* root, uint8_t op, const fcb_t* fcb)
{
    FRESULT fr;
    if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS && op == F_RENAME && wildcard(fcb->al + 1))
        return FR_INVALID_NAME;
    if (wildcard(fcb->fn)) {
        if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS && op != F_DELETE)
            return FR_INVALID_NAME;
        if (op == F_RENAME && (fr = mutate_pattern(root, op, fcb, true)) != FR_OK)
            return fr;
        return mutate_pattern(root, op, fcb, false);
    }
    char path[CPMFS_PATH_MAX];
    FILINFO info;
    fr = exact_path(root, fcb->fn, path);
    if (fr == FR_OK)
        fr = stat_file(path, &info);
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fcb_setname(name, info.fname);
    if (op == F_RENAME && (fr = mutate_one(root, op, fcb, &info, name, path, true)) != FR_OK)
        return fr;
    return mutate_one(root, op, fcb, &info, name, path, false);
}

/** @brief Store the next matching file and its first requested extent.
 * @param search Open search cursor and matching state.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static NOINLINE FRESULT next_search_match(search_t* search)
{
    FILINFO info;
    for (;;) {
        FRESULT fr = next_exposed(&search->dir, &info, search->name);
        if (fr != FR_OK)
            return fr;
        if ((!search->match_all && !fcb_match(search->mask, search->name)) ||
            !representable(&info))
            continue;

        uint8_t physical = search->extent == '?' ? 0 : search->extent / CPMFS_EXTENTS_PER_ENTRY;
        if (physical && (uint32_t)physical * PHYSICAL_EXTENT >= info.fsize)
            continue;

        if (directory_stamped) {
            memcpy(entry_mtime, &info.fdate, 2);
            memcpy(entry_mtime + 2, &info.ftime, 2);
        }
        search->size = info.fsize;
        search->physical = physical;
        file_attributes(search->name, info.fattrib);
        return FR_OK;
    }
}

/** @brief Synthesize one directory extent and advance the cursor.
 * @param search Search state to advance.
 * @param out_entry Destination for the matching directory entry.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT search_step(search_t* search, dir_t* out_entry)
{
    if (!search->open)
        return FR_NO_FILE;
    if (search->extent != '?' || (uint32_t)search->physical * PHYSICAL_EXTENT >= search->size) {
        FRESULT fr = next_search_match(search);
        if (fr != FR_OK) {
            FRESULT closed = close_search_area(search);
            return fr == FR_NO_FILE && closed != FR_OK ? closed : fr;
        }
    }
    uint32_t offset = (uint32_t)search->physical * PHYSICAL_EXTENT;
    uint32_t remaining = search->size - offset;
    /* EX and RC describe the last occupied 128-byte record within this entry. */
    uint16_t last_record = remaining >= PHYSICAL_EXTENT ? PHYSICAL_EXTENT / RECSIZ - 1 :
        remaining ? (remaining - 1) / RECSIZ : 0;
    uint16_t last_logical = search->physical * CPMFS_EXTENTS_PER_ENTRY + last_record / RECCNT;
    out_entry->uu = search->user == UINT8_MAX ? 0 : search->user;
    memcpy(out_entry->fn, search->name, sizeof out_entry->fn);
    out_entry->ex = last_logical % EXTCNT;
    out_entry->s1 = 0;
    out_entry->s2 = last_logical / EXTCNT;
    out_entry->rc = remaining ? last_record % RECCNT + 1 : 0;
    fill_allocation((uint8_t*)out_entry->al, offset, search->size);
    search->physical++;
    return FR_OK;
}

/** @brief Replace a cursor after flushing cached files in the drive directory.
 * @param search Search state to replace.
 * @param root Drive root selector.
 * @param user Requested CP/M user number.
 * @param fcb Filename pattern and extent selector.
 * @param whole_record True to scan every file and extent while assembling standalone directory sectors.
 * @return FR_OK or a validation, sync, or FatFs error.
 */
static FRESULT begin_search(search_t* search, const char* root, uint8_t user,
                            const fcb_t* fcb, bool whole_record)
{
    bool all_names = (fcb->dr & 0x7f) == '?';
    search->user = all_names ? UINT8_MAX : user;
    FRESULT fr = close_search_area(search);
    if (fr != FR_OK && fr != FR_INVALID_OBJECT)
        return fr;
    root = dir_path(root);
    size_t len = root_length(root);
    if (len >= CPMFS_ROOT_MAX || user > (whole_record ? CPMFS_MAX_USER : 15))
        return FR_INVALID_PARAMETER;
    fr = cpmfs_sync(root);
    if (fr != FR_OK)
        return fr;

    memcpy(search->root, root, len);
    search->root[len] = '\0';
    fr = f_opendir(&search->dir, search->root);
    if (fr != FR_OK)
        return fr;
    search->open = true;
    search->size = 0;
    if (all_names)
        memset(search->mask, '?', sizeof search->mask);
    else
        memcpy(search->mask, fcb->fn, sizeof search->mask);
    directory_record.extent = all_names || fcb->ex == '?' ? '?' : fcb->ex & 0x1f;
    /* Standalone sectors preserve adjacent entries, including nonmatches.
     * Export searches can discard nonmatches while reading the directory. */
    search->match_all = whole_record || all_names;
    search->extent = whole_record ? '?' : directory_record.extent;
    return FR_OK;
}

/** @brief Apply the standalone filename and physical extent filter to a sector slot.
 * @param entry Synthesized directory entry.
 * @return True if the entry matches the current standalone search.
 */
static bool matching_extent(const dir_t* entry)
{
    uint8_t extent = directory_record.extent;
    if (extent != '?' && (entry->s2 ||
        entry->ex / CPMFS_EXTENTS_PER_ENTRY != extent / CPMFS_EXTENTS_PER_ENTRY))
        return false;
    return fcb_match(directory_search.mask, entry->fn);
}

/** @brief Return the next matching slot, generating directory sectors as needed.
 * @param out_entry Optional copy of the matching directory entry.
 * @return FR_OK for a result, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_slot(dir_t* out_entry)
{
    while (directory_record.matches == 0 && directory_record.pending == FR_OK) {
        if ((directory_stamped || directory_label) &&
            directory_record.sectors == CPMFS_DIR_ENTRIES / 4) {
            FRESULT closed = close_search_area(&directory_search);
            directory_record.pending = closed == FR_OK ? FR_NO_FILE : closed;
            break;
        }
        memset(directory_record.entries, 0xe5, sizeof directory_record.entries);
        /* The fourth entry holds three 10-byte stamp records. zsdos.bin converts
         * each modification field from FAT to CP/M format before returning it. */
        uint8_t* stamps = (uint8_t*)&directory_record.entries[3];
        uint8_t slot = 0;
        uint8_t slots = 4;
        if (directory_stamped) {
            memset(stamps, 0, sizeof(dir_t));
            stamps[0] = 0x21;
            slots = 3;
        } else if (directory_label && !directory_record.sectors) {
            dir_t* label = &directory_record.entries[0];
            memset(label, 0, sizeof *label);
            label->uu = 0x20;
            memcpy_P(label->fn, PSTR("Z80CTRL    "), 11);
            label->ex = 1;
            directory_record.matches = 1;
            slot = 1;
        }
        directory_record.sectors++;
        for (; slot < slots; slot++) {
            dir_t* entry = &directory_record.entries[slot];
            directory_record.pending = search_step(&directory_search, entry);
            if (directory_record.pending != FR_OK)
                break;
            if (directory_stamped)
                memcpy(stamps + 5 + 10 * slot, entry_mtime, sizeof entry_mtime);
            else if (FEAT_CPNET_FAT_CPM3)
                entry->s1 = directory_search.size % RECSIZ;
            if (!directory_stamped || matching_extent(entry))
                directory_record.matches |= 1u << slot;
        }
        if (directory_record.pending != FR_OK && directory_record.pending != FR_NO_FILE)
            directory_record.matches = 0;
    }
    if (!directory_record.matches)
        return directory_record.pending;
    for (uint8_t slot = 0; slot < 4; slot++) {
        uint8_t bit = 1u << slot;
        if (!(directory_record.matches & bit))
            continue;
        directory_record.matches &= ~bit;
        directory_record.slot = slot;
        if (out_entry)
            *out_entry = directory_record.entries[slot];
        break;
    }
    return FR_OK;
}

FRESULT cpmfs_search_begin(const char* root, uint8_t user, bool stamped,
                           const fcb_t* fcb, dir_t* entry)
{
#if FEAT_CPNET_FAT
    directory_stamped = stamped;
#else
    (void)stamped;
#endif
#if FEAT_CPNET_FAT_CPM3
    directory_label = !stamped && fcb->dr == 0xbf;
#endif
    directory_record.matches = 0;
    directory_record.sectors = 0;
    directory_record.pending = begin_search(&directory_search, root, user, fcb, directory_stamped);
    return next_slot(entry);
}

FRESULT cpmfs_search_next(uint8_t user, dir_t* entry)
{
    if (!directory_stamped && directory_search.user != UINT8_MAX &&
        user != directory_search.user)
        return FR_NO_FILE;
    return next_slot(entry);
}

uint8_t cpmfs_search_result(const dir_t** data, uint8_t* bytes)
{
    uint8_t slot = directory_record.slot;
    if (!directory_stamped && !directory_label) {
        *data = &directory_record.entries[slot];
        *bytes = sizeof(dir_t);
        return 0;
    }
    *data = directory_record.entries;
    *bytes = directory_stamped || !slot ? RECSIZ : 0;
    return slot;
}

NOINLINE uint8_t cpmfs_metadata(uint8_t op, const char* root, uint8_t user, fcb_t* fcb, FRESULT* out_fr)
{
    FRESULT fr = FR_OK;
    uint8_t status = CPMFS_ERROR;
    root = dir_path(root);
    if (!valid_root_user(root, user)) {
        fr = FR_INVALID_PARAMETER;
#if FEAT_CPNET_FAT_CPM3
    } else if (op == F_TRUNC) {
        status = op_truncate(root, fcb, &fr);
#endif
    } else {
        switch (op) {
        case F_MAKE:
            fr = op_open(root, fcb, true, false, NULL);
            break;
        case F_CLOSE:
            fr = op_close(root, fcb);
            break;
        case F_DELETE:
        case F_RENAME:
        case F_ATTRIB:
            fr = op_mutate(root, op, fcb);
            break;
        case F_SIZE:
            fr = op_file_size(root, fcb);
            break;
        default:
            fr = FR_INVALID_PARAMETER;
            break;
        }
        status = fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
    }
    if (out_fr)
        *out_fr = fr;
    return status;
}

FRESULT cpmfs_submit_present(const char* root, bool* present)
{
    *present = false;
    DIR dir;
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK)
        return fr;
    FILINFO info;
    uint8_t name[11];
    while ((fr = next_exposed(&dir, &info, name)) == FR_OK) {
        if (name[0] == '$') {
            *present = true;
            break;
        }
    }
    FRESULT closed = f_closedir(&dir);
    return fr == FR_NO_FILE || fr == FR_OK ? closed : fr;
}
#endif
