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
 * @brief Shared CP/M-on-FatFs filesystem engine for legacy BDOS and CP/NET.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ff.h"
#include "ffwrap.h"
#include "strutil.h"

#include "cpmfs.h"
#include "diskimg.h"
#include "fcb.h"

/** @brief Shared one-file cache for the BDOS and CP/NET adapters. */
static struct {
    FIL file;                    /**< Open FatFs file object. */
    /* Local FAT path after qualifying the filename with the drive root. */
    char path[CPMFS_PATH_MAX];    /**< Normalized path used to open the file. */
    DWORD directory;            /**< FatFs current-directory cluster at open time. */
    uint8_t access;             /**< Effective read and write access flags. */
    bool is_cwd;                /**< Whether path is relative to the FAT working directory. */
    bool valid;                 /**< Whether the cache owns the file object. */
} cached_file; /**< Cached file shared by BDOS and CP/NET. */

/** @brief Shared directory-search cursor and virtual extent state. */
static struct {
    /* Local directory scan cursor, independent of the persistent Search First/Next cursor. */
    DIR dir;           /**< Open FatFs directory cursor. */
    dir_t entry;       /**< Synthesized extent returned by the current search step. */
    uint8_t mask[11];  /**< Space-padded CP/M wildcard pattern. */
    uint8_t extent;    /**< Requested extent, or question mark to enumerate all extents. */
    uint32_t bytesleft; /**< File bytes left from the current extent onward. */
    uint16_t block;     /**< Next synthetic allocation block number. */
    bool open;          /**< Whether the search owns an open cursor. */
} search; /**< Active CP/M directory search shared by both adapters. */

/** @brief Store an optional FatFs result for the adapter.
 * @param out_fr Destination or NULL.
 * @param fr Result to store.
 */
static void set_fr(FRESULT* out_fr, FRESULT fr)
{
    if (out_fr)
        *out_fr = fr;
}

/** @brief Select the FatFs path for the virtual drive.
 * @param root FAT path, potentially NULL or empty.
 * @return Drive root, using a dot for the current directory.
 */
static const char* dir_path(const char* root)
{
    return (root == NULL || root[0] == '\0') ? "." : root;
}

/** @brief Recognize roots that refer to the FAT working directory.
 * @param root Resolved root or NULL.
 * @return True for a current-directory root.
 */
static bool root_is_cwd(const char* root)
{
    /* Directory string selected for this root. */
    const char* r = dir_path(root);
    return r[0] == '.' && r[1] == '\0';
}

/** @brief Measure a root path without redundant trailing slashes.
 * @param root Drive root or current-directory selector.
 * @param out_r Pointer to the selected root string.
 * @return Usable path length excluding NUL.
 */
static size_t root_trimmed(const char* root, const char** out_r)
{
    /* Directory string selected for this root. */
    const char* r = dir_path(root);
    /* Root length before trimming trailing slashes. */
    size_t len = strlen(r);
    while (len > 1 && r[len - 1] == '/')
        len--;
    *out_r = r;
    return len;
}

/** @brief Join a concrete FAT name to the requested drive root.
 * @param out Buffer of CPMFS_PATH_MAX bytes.
 * @param root Drive root or current-directory selector.
 * @param fatname Concrete short filename.
 * @return True when the complete path fits.
 */
static bool build_path(char out[CPMFS_PATH_MAX], const char* root, const char* fatname)
{
    if (fatname == NULL || fatname[0] == '\0')
        return false;
    /* Filename length excluding NUL. */
    size_t flen = strlen(fatname);
    if (root_is_cwd(root)) {
        if (flen >= CPMFS_PATH_MAX)
            return false;
        memcpy(out, fatname, flen + 1);
        return true;
    }
    /* Resolved root string. rlen is its length after trimming. */
    const char* r;
    size_t rlen = root_trimmed(root, &r);
    /* Extra slash needed between the root and short filename. */
    size_t sep = (rlen == 1 && r[0] == '/') ? 0 : 1;
    if (rlen + sep + flen >= CPMFS_PATH_MAX)
        return false;
    memcpy(out, r, rlen);
    if (sep)
        out[rlen] = '/';
    memcpy(out + rlen + sep, fatname, flen + 1);
    return true;
}

/** @brief Convert an exact FCB name to a resolved FAT path.
 * @param out Buffer of CPMFS_PATH_MAX bytes.
 * @param root Drive root.
 * @param fn Eleven-byte FCB filename.
 * @return True on success, false for an invalid name or excess length.
 */
static bool build_fcb_path(char out[CPMFS_PATH_MAX], const char* root, const uint8_t* fn)
{
    /* Converted FAT 8.3 name, including its terminator. */
    char fatfn[13];
    return fcb_fatname(fatfn, fn) && build_path(out, root, fatfn);
}

FRESULT cpmfs_close_cache(void)
{
    if (!cached_file.valid)
        return FR_OK;
    /* Close result controls whether to retain the cache for retry. */
    FRESULT fr = f_close(&cached_file.file);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        cached_file.valid = false;
    return fr;
}

FRESULT cpmfs_close_search(void)
{
    search.bytesleft = 0;
    if (!search.open)
        return FR_OK;
    /* Close result controls whether the FatFs cursor remains registered. */
    FRESULT fr = f_closedir(&search.dir);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search.open = false;
    return fr;
}

FRESULT cpmfs_close_all(void)
{
    /* Cached file close status. */
    FRESULT fr = cpmfs_close_cache();
    /* Search cleanup status after reaching the end or a read error. */
    FRESULT closed = cpmfs_close_search();
    return fr == FR_OK ? closed : fr;
}

/** @brief Check that the cache still belongs to the current FatFs context.
 * @return True while the volume identity and any relative directory match the cached
 * object.
 */
static bool cache_valid(void)
{
    /* FatFs volume used to check cache identity and the current directory. */
    const FATFS* fs = cached_file.file.obj.fs;
    return cached_file.valid && fs && cached_file.file.obj.id == fs->id &&
        (!cached_file.is_cwd || cached_file.directory == fs->cdir);
}

/** @brief Check whether the cached file is in the supplied drive root.
 * @param root Drive root, or NULL to match any valid cache.
 * @return True for a valid cache in the requested root.
 */
static bool cache_valid_for_root(const char* root)
{
    if (!cache_valid())
        return false;
    if (root == NULL)
        return true;
    if (root_is_cwd(root))
        return cached_file.is_cwd;
    if (cached_file.is_cwd)
        return false;

    /* Resolved root string. rlen is its length after trimming. */
    const char* r;
    size_t rlen = root_trimmed(root, &r);
    if (rlen == 1 && r[0] == '/')
        return cached_file.path[0] == '/' && strchr(cached_file.path + 1, '/') == NULL;
    return strncmp(cached_file.path, r, rlen) == 0 &&
        cached_file.path[rlen] == '/' &&
        strchr(cached_file.path + rlen + 1, '/') == NULL;
}

/** @brief Compare a resolved path to the valid current cache entry.
 * @param path Candidate FAT path.
 * @param is_cwd Whether the path is relative to the current directory.
 * @return True for the same directory context and case-insensitive path.
 */
static bool is_cached_path(const char* path, bool is_cwd)
{
    return cache_valid() && cached_file.is_cwd == is_cwd &&
        strcasecmp(cached_file.path, path) == 0;
}

/** @brief Reuse or replace the cached FatFs file for an exact name.
 * @param root Drive root.
 * @param fcb FCB supplying the filename.
 * @param mode FatFs access and creation flags.
 * @return FatFs result, including FR_DENIED for a mounted image.
 */
static FRESULT open_cached_fcb(const char* root, const fcb_t* fcb, uint8_t mode)
{
    /* Validated pathname used to identify the cache entry and open the FAT file. */
    char fullpath[CPMFS_PATH_MAX];
    if (!build_fcb_path(fullpath, root, fcb->fn))
        return FR_INVALID_NAME;

    /* Whether pathname identity depends on the current FAT directory. */
    bool is_cwd = root_is_cwd(root);
    /* Access flags used to decide whether the cached object can be reused. */
    uint8_t access = mode & (FA_READ | FA_WRITE);
    if (is_cached_path(fullpath, is_cwd) && mode == access &&
        (cached_file.access & access) == access &&
        f_error(&cached_file.file) == FR_OK)
        return FR_OK;

    /* Cached file close status. */
    FRESULT fr = cpmfs_close_cache();
    if (fr != FR_OK && fr != FR_INVALID_OBJECT)
        return fr;

    fr = f_open(&cached_file.file, fullpath, mode);
    if (fr == FR_OK) {
        if (diskimg_is_cluster_mounted(cached_file.file.obj.sclust)) {
            f_close(&cached_file.file);
            return FR_DENIED;
        }
        strcpy(cached_file.path, fullpath);
        cached_file.directory = cached_file.file.obj.fs ? cached_file.file.obj.fs->cdir : 0;
        cached_file.access = access;
        cached_file.is_cwd = is_cwd;
        cached_file.valid = true;
    }
    return fr;
}

/** @brief Advance the directory cursor to a matching regular file.
 * @param dir Open directory cursor.
 * @param mask Eleven-byte CP/M filename pattern.
 * @param info Metadata returned for the match.
 * @param name Writable eleven-byte CP/M representation of the match.
 * @return FR_OK for a match, FR_NO_FILE at exhaustion, or a FatFs error.
 */
static FRESULT next_matching_file(DIR* dir, const uint8_t* mask, FILINFO* info, uint8_t* name)
{
    for (;;) {
        /* Read result for the next entry examined. */
        FRESULT fr = f_readdir(dir, info);
        if (fr != FR_OK)
            return fr;
        if (info->fname[0] == '\0')
            return FR_NO_FILE;
        if (!(info->fattrib & AM_DIR)) {
            fcb_setname(name, info->fname);
            if (fcb_match(mask, name))
                return FR_OK;
        }
    }
}

/** @brief Look up the first matching file within the drive root.
 * @param root FAT directory.
 * @param mask CP/M filename pattern.
 * @param info Matched file metadata.
 * @return FatFs result from directory scanning and cleanup.
 */
static FRESULT lookup_file(const char* root, const uint8_t* mask, FILINFO* info)
{
    /* Local directory scan cursor, independent of the persistent Search First/Next cursor. */
    DIR dir;
    /* Result of opening the drive root for a scan. */
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK)
        return fr;
    /* Scratch for converting the current FAT entry to the CP/M filename format. */
    uint8_t name[11];
    fr = next_matching_file(&dir, mask, info, name);
    /* Result of closing the local scan. */
    FRESULT closed = f_closedir(&dir);
    return fr == FR_OK ? closed : fr;
}

/** @brief Look up a regular file by an exact FAT path.
 * @param path File path to check.
 * @param info Result metadata.
 * @return FatFs result, or FR_NO_FILE if the path is a directory.
 */
static FRESULT stat_file(const char* path, FILINFO* info)
{
    /* Exact FAT lookup result before filtering out directories. */
    FRESULT fr = f_stat(path, info);
    return fr == FR_OK && (info->fattrib & AM_DIR) ? FR_NO_FILE : fr;
}

/** @brief Count records represented by bytes in one extent.
 * @param bytes Remaining file bytes from the start of the extent.
 * @return Rounded-up record count capped at RECCNT.
 */
static uint8_t extent_records(uint32_t bytes)
{
    /* Rounded-up record count before capping it at one extent. */
    uint32_t records = fcb_record_count(bytes);
    return records > RECCNT ? RECCNT : (uint8_t)records;
}

/** @brief Round a record count up to whole virtual blocks.
 * @param records Records to represent.
 * @return Virtual allocation block count.
 */
static uint8_t blocks_for_records(uint8_t records)
{
    return (uint8_t)((records + CPMFS_RECORDS_PER_BLK - 1u) >> CPMFS_REC_SHIFT);
}

/** @brief Encode FAT read-only and system attributes in the CP/M name.
 * @param name Mutable eleven-byte CP/M filename.
 * @param attr FatFs attributes to translate.
 */
static void file_attributes(uint8_t* name, BYTE attr)
{
    name[8] &= 0x7f;
    name[9] &= 0x7f;
    if (attr & AM_RDO)
        name[8] |= 0x80;
    if (attr & AM_SYS)
        name[9] |= 0x80;
}

/** @brief Populate record count and synthetic allocation entries for the current extent.
 * @param fcb Mutable FCB for the cached file.
 */
static void update_fcb_extent(fcb_t* fcb)
{
    /* Current byte position, its containing extent start, and the cached file size. */
    uint32_t position = fcb_seqoffset(fcb);
    uint32_t extent_start = position - position % EXTSIZ;
    uint32_t size = f_size(&cached_file.file);
    fcb->rc = extent_start < size ? extent_records(size - extent_start) : 0;
    memset(fcb->al, 0, sizeof fcb->al);
    /* Number of allocation words to synthesize for this extent. */
    uint8_t blocks = blocks_for_records(fcb->rc);
    if (blocks > 8)
        blocks = 8;
    for (uint8_t i = 0; i < blocks; i++) {
        /* Synthetic allocation block for word i, beyond the reserved directory. */
        uint16_t blk = CPMFS_DIR_BLOCKS + i;
        fcb->al[2 * i] = (uint8_t)(blk & 0xff);
        fcb->al[2 * i + 1] = (uint8_t)(blk >> 8);
    }
}

/** @brief Open an existing matching file or create a new exact name.
 * @param root FAT drive root.
 * @param fcb Mutable file name and extent state.
 * @param make_new Create a new file instead of looking up an existing file.
 * @param drive_ro Read-only drive flag for opening existing files.
 * @return FatFs result.
 */
static FRESULT op_open(const char* root, fcb_t* fcb, bool make_new, bool drive_ro)
{
    /* Metadata for the matched FAT file. */
    FILINFO info = { 0 };
    /* Requested open mode, narrowed for write protection or augmented for creation. */
    uint8_t mode = FA_READ | FA_WRITE;

    if (!make_new) {
        /* Lookup status for the requested filename or pattern. */
        FRESULT fr = lookup_file(root, fcb->fn, &info);
        if (fr != FR_OK)
            return fr;
        if ((info.fattrib & AM_RDO) || drive_ro)
            mode = FA_READ;
        if (memchr(fcb->fn, '?', sizeof fcb->fn))
            fcb_setname(fcb->fn, info.fname);
        fcb->s2 = 0;
    } else {
        mode |= FA_CREATE_NEW;
        fcb_setseq(fcb, 0);
        fcb->s1 = 0;
    }

    /* Status of ensuring the correct file and mode are cached. */
    FRESULT fr = open_cached_fcb(root, fcb, mode);
    if (fr != FR_OK)
        return fr;

    if (!make_new)
        file_attributes(fcb->fn, info.fattrib);
    update_fcb_extent(fcb);
    return FR_OK;
}

/** @brief Close the cached file for the target if present, or check that it exists.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_close(const char* root, const fcb_t* fcb)
{
    /* Local FAT path after qualifying the filename with the drive root. */
    char path[CPMFS_PATH_MAX];
    if (!build_fcb_path(path, root, fcb->fn))
        return FR_INVALID_NAME;

    if (is_cached_path(path, root_is_cwd(root)))
        return cpmfs_close_cache();
    /* Metadata for the directory entry or file being examined. */
    FILINFO info;
    return stat_file(path, &info);
}

/** @brief Return the next matching extent and advance the search state.
 * @param out_entry Synthesized directory result.
 * @param out_fr Optional FatFs result, including FR_NO_FILE when exhausted.
 * @return CPMFS_OK for a match, otherwise CPMFS_ERROR.
 */
static uint8_t search_step(dir_t* out_entry, FRESULT* out_fr)
{
    if (!search.open) {
        set_fr(out_fr, FR_NO_FILE);
        return CPMFS_ERROR;
    }

    if (search.bytesleft == 0) {
        /* Metadata for the directory entry or file being examined. */
        FILINFO info;
        /* FatFs status from the current file or directory operation. */
        FRESULT fr;
        do {
            fr = next_matching_file(&search.dir, search.mask, &info, search.entry.fn);
            if (fr != FR_OK) {
                /* Search cleanup status after reaching the end or a read error. */
                FRESULT closed = cpmfs_close_search();
                set_fr(out_fr, fr == FR_NO_FILE && closed != FR_OK ? closed : fr);
                return CPMFS_ERROR;
            }
        } while (search.extent != '?' && search.extent != 0 &&
                 (uint32_t)search.extent * EXTSIZ >= info.fsize);

        /* Matched file size clipped to the largest representable CP/M file. */
        uint32_t size = info.fsize > FILE_LIMIT ? FILE_LIMIT : info.fsize;
        search.entry.uu = 0;
        search.entry.s1 = 0;
        search.entry.s2 = 0;
        search.entry.ex = search.extent == '?' ? 0 : search.extent;
        search.bytesleft = size - (uint32_t)search.entry.ex * EXTSIZ;
        file_attributes(search.entry.fn, info.fattrib);
    } else if (++search.entry.ex == EXTCNT) {
        search.entry.ex = 0;
        search.entry.s2++;
    }

    search.entry.rc = extent_records(search.bytesleft);
    /* Virtual blocks in this extent. i selects allocation words to fill. */
    uint8_t blocks = blocks_for_records(search.entry.rc);
    for (uint8_t i = 0; i < 8; i++)
        search.entry.al[i] = i < blocks && search.block < CPMFS_TOTAL_BLOCKS ? search.block++ : 0;
    if (search.bytesleft > EXTSIZ && search.extent == '?')
        search.bytesleft -= EXTSIZ;
    else
        search.bytesleft = 0;

    *out_entry = search.entry;
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

uint8_t cpmfs_search_first(const char* root, const fcb_t* fcb, dir_t* out_entry,
                           FRESULT* out_fr)
{
    /* Status of closing the prior search before opening the new root. */
    FRESULT fr = cpmfs_close_search();
    if (fr != FR_OK && fr != FR_INVALID_OBJECT) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }
    fr = f_opendir(&search.dir, dir_path(root));
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }
    search.open = true;
    if ((fcb->dr & 0x7f) == '?') {
        memset(search.mask, '?', sizeof search.mask);
        search.extent = '?';
    } else {
        memcpy(search.mask, fcb->fn, sizeof search.mask);
        search.extent = fcb->ex;
    }
    search.block = CPMFS_DIR_BLOCKS;
    return search_step(out_entry, out_fr);
}

uint8_t cpmfs_search_next(dir_t* out_entry, FRESULT* out_fr)
{
    return search_step(out_entry, out_fr);
}

/** @brief Position the file and optionally fill the gap with zero bytes.
 * @param file Open file object.
 * @param offset Requested byte position.
 * @param extend Fill a gap beyond EOF when true.
 * @param buf Scratch for one zero-filled record when extending.
 * @return FatFs result or FR_INT_ERR if the cursor did not reach the requested position.
 */
static FRESULT seek_file(FIL* file, uint32_t offset, bool extend, uint8_t buf[RECSIZ])
{
    /* FatFs status from the current file or directory operation. */
    FRESULT fr;
    if (extend && offset > f_size(file)) {
        /* Current file length, used as the starting point for zero fill. */
        uint32_t eof = f_size(file);
        if (f_tell(file) != eof && (fr = f_lseek(file, eof)) != FR_OK)
            return fr;
        if (f_tell(file) != eof)
            return FR_INT_ERR;
        memset(buf, 0, RECSIZ);
        /* Gap bytes still to write before the requested record. */
        uint32_t remaining = offset - eof;
        while (remaining > 0) {
            /* Actual zero-fill bytes written for this chunk. */
            UINT bw;
            /* Next write size, bounded by the scratch record. */
            UINT chunk = remaining < RECSIZ ? (UINT)remaining : RECSIZ;
            if ((fr = ffw_write_exact(file, buf, chunk, &bw)) != FR_OK)
                return fr;
            remaining -= chunk;
        }
    }
    if (offset != f_tell(file)) {
        fr = f_lseek(file, offset);
        if (fr != FR_OK)
            return fr;
        if (f_tell(file) != offset)
            return FR_INT_ERR;
    }
    return FR_OK;
}

/** @brief Read one record and fill any partial tail with CP/M EOF bytes.
 * @param root FAT drive root.
 * @param fcb Mutable file and record position.
 * @param random_io Use the random record fields when true.
 * @param rec_buf Destination for one 128-byte record.
 * @param out_fr FatFs status on a filesystem failure.
 * @return CP/M result code.
 */
static uint8_t op_read(const char* root, fcb_t* fcb, bool random_io,
                       uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    /* Byte position selected by the FCB for the transfer or truncation. */
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT)
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_EOF;

    /* Status of ensuring the correct file and mode are cached. */
    FRESULT fr = open_cached_fcb(root, fcb, FA_READ);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    /* Cached FatFs file positioned for the current operation. */
    FIL* file = &cached_file.file;
    if (offset >= f_size(file))
        return random_io && offset / EXTSIZ > (f_size(file) ? (f_size(file) - 1) / EXTSIZ : 0)
            ? CPMFS_UNWRITTEN_EXTENT : CPMFS_EOF;

    if ((fr = seek_file(file, offset, false, rec_buf)) != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    /* Actual record bytes read before adding EOF padding. */
    UINT br = 0;
    if ((fr = f_read(file, rec_buf, RECSIZ, &br)) != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }
    if (br == 0)
        return CPMFS_EOF;
    memset(rec_buf + br, 0x1a, RECSIZ - br);

    if (!random_io)
        offset += RECSIZ;
    fcb_setseq(fcb, offset);
    update_fcb_extent(fcb);
    return CPMFS_OK;
}

/** @brief Write one CP/M record, zero-filling a gap before it.
 * @param root FAT drive root.
 * @param fcb Mutable file and record position.
 * @param random_io Use the random record fields when true.
 * @param rec_buf Source containing one 128-byte record.
 * @param out_fr FatFs status on a filesystem failure.
 * @return CP/M result code.
 */
static uint8_t op_write(const char* root, fcb_t* fcb, bool random_io,
                        const uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    /* Byte position selected by the FCB for the transfer or truncation. */
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT)
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_DISK_FULL;

    /* Status of ensuring the correct file and mode are cached. */
    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    /* Scratch for filling the gap before a sparse CP/M write. */
    uint8_t zero_buf[RECSIZ];
    /* Cached FatFs file positioned for the current operation. */
    FIL* file = &cached_file.file;
    /* Actual record bytes FatFs accepted. */
    UINT bw = 0;
    if ((fr = seek_file(file, offset, true, zero_buf)) != FR_OK ||
        (fr = ffw_write_exact(file, rec_buf, RECSIZ, &bw)) != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    if (!random_io)
        offset += RECSIZ;
    fcb_setseq(fcb, offset);
    update_fcb_extent(fcb);
    return CPMFS_OK;
}

/** @brief Delete matching regular files after checking each for mount conflicts.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_delete(const char* root, const fcb_t* fcb)
{
    /* Local directory scan cursor, independent of the persistent Search First/Next cursor. */
    DIR dir;
    /* Result of opening the drive root for a scan. */
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK)
        return fr;

    /* Whether pathname identity depends on the current FAT directory. */
    bool is_cwd = root_is_cwd(root);
    /* Scratch for converting the current FAT entry to the CP/M filename format. */
    uint8_t name[11];
    /* Metadata for the directory entry or file being examined. */
    FILINFO info;
    /* Whether deletion found a matching file before ending the scan. */
    bool matched = false;
    while ((fr = next_matching_file(&dir, fcb->fn, &info, name)) == FR_OK) {
        /* Local FAT path after qualifying the filename with the drive root. */
        char path[CPMFS_PATH_MAX];
        if (!build_path(path, root, info.fname)) {
            fr = FR_INVALID_NAME;
            break;
        }
        matched = true;
        if ((fr = diskimg_probe_cluster(path, NULL)) == FR_OK && is_cached_path(path, is_cwd))
            fr = cpmfs_close_cache();
        if (fr == FR_OK)
            fr = f_unlink(path);
        if (fr != FR_OK)
            break;
    }
    /* Result of closing the local scan. */
    FRESULT closed = f_closedir(&dir);
    return (fr == FR_NO_FILE && matched) ? closed : fr;
}

/** @brief Resolve a regular file for mutation and close a matching cache.
 * @param root FAT drive root.
 * @param fn Exact CP/M filename.
 * @param path Output path with CPMFS_PATH_MAX capacity.
 * @param info Resolved file metadata.
 * @return FatFs result or protection error for a mounted image.
 */
static FRESULT prepare_fcb_mutation(const char* root, const uint8_t* fn,
                                    char path[CPMFS_PATH_MAX], FILINFO* info)
{
    if (!build_fcb_path(path, root, fn))
        return FR_INVALID_NAME;
    /* Exact lookup result before checking protection. */
    FRESULT fr = stat_file(path, info);
    if (fr == FR_OK)
        fr = diskimg_probe_cluster(path, NULL);
    if (fr == FR_OK && is_cached_path(path, root_is_cwd(root)))
        fr = cpmfs_close_cache();
    return fr;
}

/** @brief Rename an existing file to the new name in the FCB's allocation bytes.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_rename(const char* root, const fcb_t* fcb)
{
    /* Resolved FAT source and destination paths for a rename. */
    char old_path[CPMFS_PATH_MAX], new_path[CPMFS_PATH_MAX];
    if (!build_fcb_path(new_path, root, fcb->al + 1))
        return FR_INVALID_NAME;

    /* Metadata for the directory entry or file being examined. */
    FILINFO info;
    /* Mutation preflight result after checking the image and cache guards. */
    FRESULT fr = prepare_fcb_mutation(root, fcb->fn, old_path, &info);
    if (fr == FR_OK && (info.fattrib & AM_RDO))
        fr = FR_DENIED;
    if (fr == FR_OK)
        fr = diskimg_probe_cluster(new_path, NULL);
    if (fr == FR_OK)
        fr = f_rename(old_path, new_path);
    return fr;
}

/** @brief Set the FAT read-only and system bits from the CP/M attributes.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_set_attrib(const char* root, const fcb_t* fcb)
{
    /* Local FAT path after qualifying the filename with the drive root. */
    char path[CPMFS_PATH_MAX];
    /* Metadata for the directory entry or file being examined. */
    FILINFO info;
    /* Mutation preflight result after checking the image and cache guards. */
    FRESULT fr = prepare_fcb_mutation(root, fcb->fn, path, &info);
    if (fr != FR_OK)
        return fr;

    /* FAT attributes derived from the extension's high bits. */
    BYTE attr = 0;
    if (fcb->fn[8] & 0x80)
        attr |= AM_RDO;
    if (fcb->fn[9] & 0x80)
        attr |= AM_SYS;
    return f_chmod(path, attr, AM_RDO | AM_SYS);
}

/** @brief Return file size as a record count in the random record fields.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_file_size(const char* root, fcb_t* fcb)
{
    /* Local FAT path after qualifying the filename with the drive root. */
    char path[CPMFS_PATH_MAX];
    if (!build_fcb_path(path, root, fcb->fn))
        return FR_INVALID_NAME;

    if (is_cached_path(path, root_is_cwd(root)) && f_error(&cached_file.file) == FR_OK) {
        /* Sync status before querying length through the directory entry. */
        FRESULT fr = f_sync(&cached_file.file);
        if (fr != FR_OK)
            return fr;
    }

    /* Metadata for the directory entry or file being examined. */
    FILINFO info;
    /* Lookup status for the requested filename or pattern. */
    FRESULT fr = lookup_file(root, fcb->fn, &info);
    if (fr != FR_OK)
        return fr;
    if (info.fsize > FILE_LIMIT)
        return FR_INVALID_PARAMETER;
    fcb_setrand(fcb, fcb_record_count(info.fsize));
    return FR_OK;
}

/** @brief Shrink a file at its random record offset and sync the result.
 * @param root FAT drive root.
 * @param fcb Mutable FCB selecting the file and cut point.
 * @param out_fr FatFs status on a filesystem failure.
 * @return CP/M result code. An offset past EOF is rejected.
 */
static uint8_t op_truncate(const char* root, fcb_t* fcb, FRESULT* out_fr)
{
    /* Byte position selected by the FCB for the transfer or truncation. */
    uint32_t offset = fcb_randoffset(fcb);
    if (offset >= FILE_LIMIT)
        return CPMFS_RECORD_RANGE;

    /* Status of ensuring the correct file and mode are cached. */
    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    /* Cached FatFs file positioned for the current operation. */
    FIL* file = &cached_file.file;
    if (offset > f_size(file))
        return CPMFS_ERROR;
    if (offset < f_size(file)) {
        if ((fr = seek_file(file, offset, false, NULL)) != FR_OK ||
            (fr = f_truncate(file)) != FR_OK ||
            (fr = f_sync(file)) != FR_OK) {
            *out_fr = fr;
            return CPMFS_ERROR;
        }
    }

    fcb_setseq(fcb, offset);
    update_fcb_extent(fcb);
    return CPMFS_OK;
}

/** @brief Return the FAT modification time in the FCB's CP/M 3 timestamp fields.
 * @param root FAT directory representing the CP/M drive, or the monitor's current
 * directory when NULL or empty.
 * @param fcb File control block supplying the file or pattern.
 * @return FatFs result.
 */
static FRESULT op_file_datetime(const char* root, fcb_t* fcb)
{
    /* Metadata for the matched FAT file. */
    FILINFO info = { 0 };
    /* FatFs status from the current file or directory operation. */
    FRESULT fr;
    if (memchr(fcb->fn, '?', sizeof fcb->fn)) {
        fr = lookup_file(root, fcb->fn, &info);
    } else {
        /* Local FAT path after qualifying the filename with the drive root. */
        char path[CPMFS_PATH_MAX];
        if (!build_fcb_path(path, root, fcb->fn))
            return FR_INVALID_NAME;
        fr = stat_file(path, &info);
    }
    if (fr != FR_OK)
        return fr;

    /* Converted FAT modification date and time for the FCB. */
    cpm_stamp_t upd;
    fcb_fat_to_cpm_stamp(info.fdate, info.ftime, &upd);
    memset(&fcb->al[8], 0, 4);
    memcpy(&fcb->al[12], &upd, sizeof upd);
    fcb->cr = 0;
    return FR_OK;
}

uint8_t cpmfs_fcb_op(uint8_t op, const char* root, fcb_t* fcb, bool drive_ro,
                     uint8_t* rec_buf, FRESULT* out_fr)
{
    /* FatFs diagnostic status, kept separately from the CP/M result st. */
    FRESULT fr = FR_OK;
    uint8_t st = CPMFS_ERROR;
    switch (op) {
    case F_OPEN:
    case F_MAKE:
        fr = op_open(root, fcb, op == F_MAKE, drive_ro);
        break;
    case F_CLOSE:
        fr = op_close(root, fcb);
        break;
    case F_DELETE:
        fr = op_delete(root, fcb);
        break;
    case F_RENAME:
        fr = op_rename(root, fcb);
        break;
    case F_ATTRIB:
        fr = op_set_attrib(root, fcb);
        break;
    case F_SIZE:
        fr = op_file_size(root, fcb);
        break;
    case F_RANDREC:
        fcb_setrand(fcb, fcb_record_count(fcb_seqoffset(fcb)));
        fr = FR_OK;
        break;
    case F_TIMEDATE:
        fr = op_file_datetime(root, fcb);
        break;
    case F_READ:
    case F_READRAND:
        st = op_read(root, fcb, op == F_READRAND, rec_buf, &fr);
        set_fr(out_fr, fr);
        return st;
    case F_WRITE:
    case F_WRITERAND:
    case F_WRITEZF:
        st = op_write(root, fcb, op != F_WRITE, rec_buf, &fr);
        set_fr(out_fr, fr);
        return st;
    case F_TRUNC:
        st = op_truncate(root, fcb, &fr);
        set_fr(out_fr, fr);
        return st;
    default:
        fr = FR_INVALID_PARAMETER;
        break;
    }

    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

FRESULT cpmfs_count_used_blocks(const char* root, uint16_t* out_used)
{
    /* Status of syncing this drive's cached file before counting blocks. */
    FRESULT fr = cache_valid_for_root(root) ? f_sync(&cached_file.file) : FR_OK;
    /* Local directory scan cursor, independent of the persistent Search First/Next cursor. */
    DIR dir;
    if (fr == FR_OK)
        fr = f_opendir(&dir, dir_path(root));

    /* Used blocks, beginning with the reserved directory blocks. */
    uint16_t used = CPMFS_DIR_BLOCKS;
    if (fr == FR_OK) {
        /* Metadata for the directory entry or file being examined. */
        FILINFO info;
        while ((fr = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') {
            if (!(info.fattrib & AM_DIR)) {
                /* Virtual blocks consumed by the current file after rounding up. */
                uint32_t blocks = (info.fsize >> CPMFS_BLOCK_SHIFT) +
                    ((info.fsize & (CPMFS_BLOCK_SIZE - 1u)) != 0);
                if (blocks > (uint32_t)(CPMFS_TOTAL_BLOCKS - used)) {
                    used = CPMFS_TOTAL_BLOCKS;
                    break;
                }
                used += (uint16_t)blocks;
            }
        }
        /* Result of closing the local scan. */
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        used = CPMFS_TOTAL_BLOCKS;
    *out_used = used;
    return fr;
}

void cpmfs_fill_alv_bytes(uint16_t* used_rem, uint8_t* buf, uint16_t len)
{
    /* Remaining allocated blocks. i selects each output byte and bits is its occupied count. */
    uint16_t used = *used_rem;
    for (uint16_t i = 0; i < len; i++) {
        uint8_t bits = used > 8 ? 8 : (uint8_t)used;
        buf[i] = (uint8_t)(0xff00U >> bits);
        used -= bits;
    }
    *used_rem = used;
}

FRESULT cpmfs_free_space(const char* root, uint32_t* out_records)
{
    /* Count of used virtual blocks, initially full. fr is the directory accounting result. */
    uint16_t used = CPMFS_TOTAL_BLOCKS;
    FRESULT fr = cpmfs_count_used_blocks(root, &used);
    if (fr != FR_OK) {
        *out_records = 0;
        return fr;
    }

    /* Logical record capacity, possibly limited by physical FAT capacity. */
    uint32_t logical_free = (uint32_t)(CPMFS_TOTAL_BLOCKS - used) << CPMFS_REC_SHIFT;
    /* Available FAT clusters. fs supplies the sectors per cluster. */
    DWORD fre_clust = 0;
    FATFS* fs = NULL;
    if (f_getfree(dir_path(root), &fre_clust, &fs) == FR_OK && fs && fs->csize > 0) {
        /* Number of 128-byte records per FAT cluster. */
        uint32_t recs_per_clust = (uint32_t)fs->csize * 4UL;
        if (fre_clust < logical_free / recs_per_clust)
            logical_free = (uint32_t)fre_clust * recs_per_clust;
    }
    *out_records = logical_free;
    return FR_OK;
}

FRESULT cpmfs_sync(const char* root)
{
    return cache_valid_for_root(root) ? f_sync(&cached_file.file) : FR_OK;
}
