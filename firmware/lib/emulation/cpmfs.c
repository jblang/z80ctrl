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
 * @file cpmfs.c Shared CP/M-on-FatFs filesystem engine for legacy BDOS and CP/NET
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

const cpmfs_geom_t cpmfs_geom_2k = { 2048, 16, 4096, 16, 512 };
const cpmfs_geom_t cpmfs_geom_4k = { 4096, 32, 2048, 8, 256 };
const cpmfs_geom_t cpmfs_geom_8k = { 8192, 64, 1024, 4, 128 };

static struct {
    FIL file;
    char path[CPMFS_PATH_MAX];
    DWORD directory;
    uint8_t access;
    bool is_cwd;
    bool valid;
} cached_file;

static struct {
    DIR dir;
    dir_t entry;
    uint8_t mask[11];
    uint8_t extent;
    uint32_t bytesleft;
    uint16_t block;
    bool open;
} search;

static void set_fr(FRESULT* out_fr, FRESULT fr)
{
    if (out_fr)
        *out_fr = fr;
}

static const char* dir_path(const char* root)
{
    return (root == NULL || root[0] == '\0') ? "." : root;
}

static bool root_is_cwd(const char* root)
{
    const char* r = dir_path(root);
    return r[0] == '.' && r[1] == '\0';
}

static size_t root_trimmed(const char* root, const char** out_r)
{
    const char* r = dir_path(root);
    size_t len = strlen(r);
    while (len > 1 && r[len - 1] == '/')
        len--;
    *out_r = r;
    return len;
}

static bool build_path(char out[CPMFS_PATH_MAX], const char* root, const char* fatname)
{
    if (fatname == NULL || fatname[0] == '\0')
        return false;
    size_t flen = strlen(fatname);
    if (root_is_cwd(root)) {
        if (flen >= CPMFS_PATH_MAX)
            return false;
        memcpy(out, fatname, flen + 1);
        return true;
    }
    const char* r;
    size_t rlen = root_trimmed(root, &r);
    size_t sep = (rlen == 1 && r[0] == '/') ? 0 : 1;
    if (rlen + sep + flen >= CPMFS_PATH_MAX)
        return false;
    memcpy(out, r, rlen);
    if (sep)
        out[rlen] = '/';
    memcpy(out + rlen + sep, fatname, flen + 1);
    return true;
}

static bool build_fcb_path(char out[CPMFS_PATH_MAX], const char* root, const uint8_t* fn)
{
    char fatfn[13];
    return fcb_fatname(fatfn, fn) && build_path(out, root, fatfn);
}

FRESULT cpmfs_close_cache(void)
{
    if (!cached_file.valid)
        return FR_OK;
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
    FRESULT fr = f_closedir(&search.dir);
    if (fr == FR_OK || fr == FR_INVALID_OBJECT)
        search.open = false;
    return fr;
}

FRESULT cpmfs_close_all(void)
{
    FRESULT fr = cpmfs_close_cache();
    FRESULT closed = cpmfs_close_search();
    return fr == FR_OK ? closed : fr;
}

static bool cache_valid(void)
{
    const FATFS* fs = cached_file.file.obj.fs;
    return cached_file.valid && fs && cached_file.file.obj.id == fs->id &&
        (!cached_file.is_cwd || cached_file.directory == fs->cdir);
}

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

    const char* r;
    size_t rlen = root_trimmed(root, &r);
    if (rlen == 1 && r[0] == '/')
        return cached_file.path[0] == '/' && strchr(cached_file.path + 1, '/') == NULL;
    return strncmp(cached_file.path, r, rlen) == 0 &&
        cached_file.path[rlen] == '/' &&
        strchr(cached_file.path + rlen + 1, '/') == NULL;
}

static bool is_cached_path(const char* path, bool is_cwd)
{
    return cache_valid() && cached_file.is_cwd == is_cwd &&
        strcasecmp(cached_file.path, path) == 0;
}

static FRESULT open_cached_fcb(const char* root, const fcb_t* fcb, uint8_t mode)
{
    char fullpath[CPMFS_PATH_MAX];
    if (!build_fcb_path(fullpath, root, fcb->fn))
        return FR_INVALID_NAME;

    bool is_cwd = root_is_cwd(root);
    uint8_t access = mode & (FA_READ | FA_WRITE);
    if (is_cached_path(fullpath, is_cwd) && mode == access &&
        (cached_file.access & access) == access &&
        f_error(&cached_file.file) == FR_OK)
        return FR_OK;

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

static FRESULT next_matching_file(DIR* dir, const uint8_t* mask, FILINFO* info, uint8_t* name)
{
    for (;;) {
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

static FRESULT lookup_file(const char* root, const uint8_t* mask, FILINFO* info)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK)
        return fr;
    uint8_t name[11];
    fr = next_matching_file(&dir, mask, info, name);
    FRESULT closed = f_closedir(&dir);
    return fr == FR_OK ? closed : fr;
}

static FRESULT stat_file(const char* path, FILINFO* info)
{
    FRESULT fr = f_stat(path, info);
    return fr == FR_OK && (info->fattrib & AM_DIR) ? FR_NO_FILE : fr;
}

static uint8_t extent_records(uint32_t bytes)
{
    uint32_t records = record_count(bytes);
    return records > RECCNT ? RECCNT : (uint8_t)records;
}

static uint8_t blocks_for_records(const cpmfs_geom_t* geom, uint8_t records)
{
    return (uint8_t)((records + geom->records_per_blk - 1U) / geom->records_per_blk);
}

static void file_attributes(uint8_t* name, BYTE attr)
{
    name[8] &= 0x7f;
    name[9] &= 0x7f;
    if (attr & AM_RDO)
        name[8] |= 0x80;
    if (attr & AM_SYS)
        name[9] |= 0x80;
}

static void update_fcb_extent(const cpmfs_geom_t* geom, fcb_t* fcb)
{
    uint32_t position = fcb_seqoffset(fcb);
    uint32_t extent_start = position - position % EXTSIZ;
    uint32_t size = f_size(&cached_file.file);
    fcb->rc = extent_start < size ? extent_records(size - extent_start) : 0;
    memset(fcb->al, 0, sizeof fcb->al);
    uint8_t blocks = blocks_for_records(geom, fcb->rc);
    if (blocks > 8)
        blocks = 8;
    for (uint8_t i = 0; i < blocks; i++) {
        uint16_t blk = geom->dir_blocks + i;
        fcb->al[2 * i] = (uint8_t)(blk & 0xff);
        fcb->al[2 * i + 1] = (uint8_t)(blk >> 8);
    }
}

static FRESULT op_open(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                       bool make_new, bool drive_ro)
{
    FILINFO info = { 0 };
    uint8_t mode = FA_READ | FA_WRITE;

    if (!make_new) {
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

    FRESULT fr = open_cached_fcb(root, fcb, mode);
    if (fr != FR_OK)
        return fr;

    if (!make_new)
        file_attributes(fcb->fn, info.fattrib);
    update_fcb_extent(geom, fcb);
    return FR_OK;
}

static FRESULT op_close(const char* root, const fcb_t* fcb)
{
    char path[CPMFS_PATH_MAX];
    if (!build_fcb_path(path, root, fcb->fn))
        return FR_INVALID_NAME;

    if (is_cached_path(path, root_is_cwd(root)))
        return cpmfs_close_cache();
    FILINFO info;
    return stat_file(path, &info);
}

static uint8_t search_step(const cpmfs_geom_t* geom, dir_t* out_entry, FRESULT* out_fr)
{
    if (!search.open) {
        set_fr(out_fr, FR_NO_FILE);
        return CPMFS_ERROR;
    }

    if (search.bytesleft == 0) {
        FILINFO info;
        FRESULT fr;
        do {
            fr = next_matching_file(&search.dir, search.mask, &info, search.entry.fn);
            if (fr != FR_OK) {
                FRESULT closed = cpmfs_close_search();
                set_fr(out_fr, fr == FR_NO_FILE && closed != FR_OK ? closed : fr);
                return CPMFS_ERROR;
            }
        } while (search.extent != '?' && search.extent != 0 &&
                 (uint32_t)search.extent * EXTSIZ >= info.fsize);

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
    uint8_t blocks = blocks_for_records(geom, search.entry.rc);
    for (uint8_t i = 0; i < 8; i++)
        search.entry.al[i] = i < blocks && search.block < geom->total_blocks ? search.block++ : 0;
    if (search.bytesleft > EXTSIZ && search.extent == '?')
        search.bytesleft -= EXTSIZ;
    else
        search.bytesleft = 0;

    *out_entry = search.entry;
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

uint8_t cpmfs_search_first(const char* root, const cpmfs_geom_t* geom,
                           const fcb_t* fcb, dir_t* out_entry, FRESULT* out_fr)
{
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
    search.block = geom->dir_blocks;
    return search_step(geom, out_entry, out_fr);
}

uint8_t cpmfs_search_next(const cpmfs_geom_t* geom, dir_t* out_entry, FRESULT* out_fr)
{
    return search_step(geom, out_entry, out_fr);
}

static FRESULT seek_file(FIL* file, uint32_t offset, bool extend, uint8_t buf[RECSIZ])
{
    FRESULT fr;
    if (extend && offset > f_size(file)) {
        uint32_t eof = f_size(file);
        if (f_tell(file) != eof && (fr = f_lseek(file, eof)) != FR_OK)
            return fr;
        if (f_tell(file) != eof)
            return FR_INT_ERR;
        memset(buf, 0, RECSIZ);
        uint32_t remaining = offset - eof;
        while (remaining > 0) {
            UINT bw;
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

static uint8_t op_read(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                       bool random_io, uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT)
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_EOF;

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    FIL* file = &cached_file.file;
    if (offset >= f_size(file))
        return random_io && offset / EXTSIZ > (f_size(file) ? (f_size(file) - 1) / EXTSIZ : 0)
            ? CPMFS_UNWRITTEN_EXTENT : CPMFS_EOF;

    if ((fr = seek_file(file, offset, false, rec_buf)) != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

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
    update_fcb_extent(geom, fcb);
    return CPMFS_OK;
}

static uint8_t op_write(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                        bool random_io, const uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT)
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_DISK_FULL;

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    uint8_t zero_buf[RECSIZ];
    FIL* file = &cached_file.file;
    UINT bw = 0;
    if ((fr = seek_file(file, offset, true, zero_buf)) != FR_OK ||
        (fr = ffw_write_exact(file, rec_buf, RECSIZ, &bw)) != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

    if (!random_io)
        offset += RECSIZ;
    fcb_setseq(fcb, offset);
    update_fcb_extent(geom, fcb);
    return CPMFS_OK;
}

static FRESULT op_delete(const char* root, const fcb_t* fcb)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK)
        return fr;

    bool is_cwd = root_is_cwd(root);
    uint8_t name[11];
    FILINFO info;
    bool matched = false;
    while ((fr = next_matching_file(&dir, fcb->fn, &info, name)) == FR_OK) {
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
    FRESULT closed = f_closedir(&dir);
    return (fr == FR_NO_FILE && matched) ? closed : fr;
}

static FRESULT prepare_fcb_mutation(const char* root, const uint8_t* fn,
                                    char path[CPMFS_PATH_MAX], FILINFO* info)
{
    if (!build_fcb_path(path, root, fn))
        return FR_INVALID_NAME;
    FRESULT fr = stat_file(path, info);
    if (fr == FR_OK)
        fr = diskimg_probe_cluster(path, NULL);
    if (fr == FR_OK && is_cached_path(path, root_is_cwd(root)))
        fr = cpmfs_close_cache();
    return fr;
}

static FRESULT op_rename(const char* root, const fcb_t* fcb)
{
    char old_path[CPMFS_PATH_MAX], new_path[CPMFS_PATH_MAX];
    if (!build_fcb_path(new_path, root, fcb->al + 1))
        return FR_INVALID_NAME;

    FILINFO info;
    FRESULT fr = prepare_fcb_mutation(root, fcb->fn, old_path, &info);
    if (fr == FR_OK && (info.fattrib & AM_RDO))
        fr = FR_DENIED;
    if (fr == FR_OK)
        fr = diskimg_probe_cluster(new_path, NULL);
    if (fr == FR_OK)
        fr = f_rename(old_path, new_path);
    return fr;
}

static FRESULT op_set_attrib(const char* root, const fcb_t* fcb)
{
    char path[CPMFS_PATH_MAX];
    FILINFO info;
    FRESULT fr = prepare_fcb_mutation(root, fcb->fn, path, &info);
    if (fr != FR_OK)
        return fr;

    BYTE attr = 0;
    if (fcb->fn[8] & 0x80)
        attr |= AM_RDO;
    if (fcb->fn[9] & 0x80)
        attr |= AM_SYS;
    return f_chmod(path, attr, AM_RDO | AM_SYS);
}

static FRESULT op_file_size(const char* root, fcb_t* fcb)
{
    char path[CPMFS_PATH_MAX];
    if (!build_fcb_path(path, root, fcb->fn))
        return FR_INVALID_NAME;

    if (is_cached_path(path, root_is_cwd(root)) && f_error(&cached_file.file) == FR_OK) {
        FRESULT fr = f_sync(&cached_file.file);
        if (fr != FR_OK)
            return fr;
    }

    FILINFO info;
    FRESULT fr = lookup_file(root, fcb->fn, &info);
    if (fr != FR_OK)
        return fr;
    if (info.fsize > FILE_LIMIT)
        return FR_INVALID_PARAMETER;
    fcb_setrand(fcb, record_count(info.fsize));
    return FR_OK;
}

static uint8_t op_truncate(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb, FRESULT* out_fr)
{
    uint32_t offset = fcb_randoffset(fcb);
    if (offset >= FILE_LIMIT)
        return CPMFS_RECORD_RANGE;

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        *out_fr = fr;
        return CPMFS_ERROR;
    }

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
    update_fcb_extent(geom, fcb);
    return CPMFS_OK;
}

static FRESULT op_file_datetime(const char* root, fcb_t* fcb)
{
    FILINFO info = { 0 };
    FRESULT fr;
    if (memchr(fcb->fn, '?', sizeof fcb->fn)) {
        fr = lookup_file(root, fcb->fn, &info);
    } else {
        char path[CPMFS_PATH_MAX];
        if (!build_fcb_path(path, root, fcb->fn))
            return FR_INVALID_NAME;
        fr = stat_file(path, &info);
    }
    if (fr != FR_OK)
        return fr;

    cpm_stamp_t upd;
    fcb_fat_to_cpm_stamp(info.fdate, info.ftime, &upd);
    memset(&fcb->al[8], 0, 4);
    memcpy(&fcb->al[12], &upd, sizeof upd);
    fcb->cr = 0;
    return FR_OK;
}

uint8_t cpmfs_fcb_op(uint8_t op, const char* root, const cpmfs_geom_t* geom,
                     fcb_t* fcb, bool drive_ro, uint8_t* rec_buf, FRESULT* out_fr)
{
    FRESULT fr = FR_OK;
    uint8_t st = CPMFS_ERROR;
    switch (op) {
    case F_OPEN:
    case F_MAKE:
        fr = op_open(root, geom, fcb, op == F_MAKE, drive_ro);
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
        fcb_setrand(fcb, record_count(fcb_seqoffset(fcb)));
        fr = FR_OK;
        break;
    case F_TIMEDATE:
        fr = op_file_datetime(root, fcb);
        break;
    case F_READ:
    case F_READRAND:
        st = op_read(root, geom, fcb, op == F_READRAND, rec_buf, &fr);
        set_fr(out_fr, fr);
        return st;
    case F_WRITE:
    case F_WRITERAND:
    case F_WRITEZF:
        st = op_write(root, geom, fcb, op != F_WRITE, rec_buf, &fr);
        set_fr(out_fr, fr);
        return st;
    case F_TRUNC:
        st = op_truncate(root, geom, fcb, &fr);
        set_fr(out_fr, fr);
        return st;
    default:
        fr = FR_INVALID_PARAMETER;
        break;
    }

    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

FRESULT cpmfs_count_used_blocks(const char* root, const cpmfs_geom_t* geom, uint16_t* out_used)
{
    FRESULT fr = cache_valid_for_root(root) ? f_sync(&cached_file.file) : FR_OK;
    DIR dir;
    if (fr == FR_OK)
        fr = f_opendir(&dir, dir_path(root));

    uint16_t used = geom->dir_blocks;
    if (fr == FR_OK) {
        FILINFO info;
        while ((fr = f_readdir(&dir, &info)) == FR_OK && info.fname[0] != '\0') {
            if (!(info.fattrib & AM_DIR)) {
                uint32_t blocks = info.fsize / geom->block_size +
                    (info.fsize % geom->block_size != 0);
                if (blocks > (uint32_t)(geom->total_blocks - used)) {
                    used = geom->total_blocks;
                    break;
                }
                used += (uint16_t)blocks;
            }
        }
        FRESULT closed = f_closedir(&dir);
        if (fr == FR_OK)
            fr = closed;
    }
    if (fr != FR_OK)
        used = geom->total_blocks;
    *out_used = used;
    return fr;
}

void cpmfs_fill_alv_bytes(uint16_t* used_rem, uint8_t* buf, uint16_t len)
{
    uint16_t used = *used_rem;
    for (uint16_t i = 0; i < len; i++) {
        uint8_t bits = used > 8 ? 8 : (uint8_t)used;
        buf[i] = (uint8_t)(0xff00U >> bits);
        used -= bits;
    }
    *used_rem = used;
}

FRESULT cpmfs_free_space(const char* root, const cpmfs_geom_t* geom, uint32_t* out_records)
{
    uint16_t used = geom->total_blocks;
    FRESULT fr = cpmfs_count_used_blocks(root, geom, &used);
    if (fr != FR_OK) {
        *out_records = 0;
        return fr;
    }

    uint32_t logical_free = (uint32_t)(geom->total_blocks - used) * geom->records_per_blk;
    DWORD fre_clust = 0;
    FATFS* fs = NULL;
    if (f_getfree(dir_path(root), &fre_clust, &fs) == FR_OK && fs && fs->csize > 0) {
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
