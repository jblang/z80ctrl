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
#include "fcb.h"

const cpmfs_geom_t cpmfs_geom_2k = {
    .block_size = 2048,
    .records_per_blk = 16,
    .total_blocks = 4096,
    .dir_blocks = 16,
    .alv_bytes = 512,
};

const cpmfs_geom_t cpmfs_geom_4k = {
    .block_size = 4096,
    .records_per_blk = 32,
    .total_blocks = 2048,
    .dir_blocks = 8,
    .alv_bytes = 256,
};

const cpmfs_geom_t cpmfs_geom_8k = {
    .block_size = 8192,
    .records_per_blk = 64,
    .total_blocks = 1024,
    .dir_blocks = 4,
    .alv_bytes = 128,
};

static cpmfs_drive_t drives[CPMFS_MAX_DRIVES];
static cpmfs_cluster_guard_t cluster_guard;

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

void cpmfs_set_cluster_guard(cpmfs_cluster_guard_t guard)
{
    cluster_guard = guard;
}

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

bool cpmfs_normalize_root(char out[CPMFS_ROOT_MAX], const char* raw)
{
    if (raw == NULL || raw[0] == '\0') {
        out[0] = '.';
        out[1] = '\0';
        return true;
    }
    size_t len = strlen(raw);
    while (len > 1 && raw[len - 1] == '/')
        len--;
    if (len == 0 || len >= CPMFS_ROOT_MAX)
        return false;
    memcpy(out, raw, len);
    out[len] = '\0';
    return true;
}

bool cpmfs_build_path(char out[CPMFS_PATH_MAX], const char* root, const char* fatname)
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
    const char* r = dir_path(root);
    size_t rlen = strlen(r);
    while (rlen > 1 && r[rlen - 1] == '/')
        rlen--;
    if (rlen == 1 && r[0] == '/') {
        if (1 + flen >= CPMFS_PATH_MAX)
            return false;
        out[0] = '/';
        memcpy(out + 1, fatname, flen + 1);
        return true;
    }
    if (rlen + 1 + flen >= CPMFS_PATH_MAX)
        return false;
    memcpy(out, r, rlen);
    out[rlen] = '/';
    memcpy(out + rlen + 1, fatname, flen + 1);
    return true;
}

bool cpmfs_mount(uint8_t drive, const char* root, bool readonly)
{
    if (drive >= CPMFS_MAX_DRIVES)
        return false;
    char norm[CPMFS_ROOT_MAX];
    if (!cpmfs_normalize_root(norm, root))
        return false;
    if (drives[drive].mounted)
        cpmfs_close_all();
    memcpy(drives[drive].root, norm, sizeof drives[drive].root);
    drives[drive].mounted = true;
    drives[drive].readonly = readonly;
    return true;
}

void cpmfs_unmount(uint8_t drive)
{
    if (drive >= CPMFS_MAX_DRIVES || !drives[drive].mounted)
        return;
    cpmfs_close_all();
    memset(&drives[drive], 0, sizeof drives[drive]);
}

void cpmfs_unmount_all(void)
{
    cpmfs_close_all();
    memset(drives, 0, sizeof drives);
}

const cpmfs_drive_t* cpmfs_get_drive(uint8_t drive)
{
    if (drive >= CPMFS_MAX_DRIVES || !drives[drive].mounted)
        return NULL;
    return &drives[drive];
}

uint16_t cpmfs_login_vector(void)
{
    uint16_t vec = 0;
    for (uint8_t i = 0; i < CPMFS_MAX_DRIVES; i++) {
        if (drives[i].mounted)
            vec |= (uint16_t)(1U << i);
    }
    return vec;
}

uint16_t cpmfs_ro_vector(void)
{
    uint16_t vec = 0;
    for (uint8_t i = 0; i < CPMFS_MAX_DRIVES; i++) {
        if (drives[i].mounted && drives[i].readonly)
            vec |= (uint16_t)(1U << i);
    }
    return vec;
}

bool cpmfs_set_ro(uint8_t drive, bool readonly)
{
    if (drive >= CPMFS_MAX_DRIVES || !drives[drive].mounted)
        return false;
    drives[drive].readonly = readonly;
    return true;
}

void cpmfs_reset_ro_all(void)
{
    for (uint8_t i = 0; i < CPMFS_MAX_DRIVES; i++) {
        if (drives[i].mounted)
            drives[i].readonly = false;
    }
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

    const char* r = dir_path(root);
    size_t rlen = strlen(r);
    while (rlen > 1 && r[rlen - 1] == '/')
        rlen--;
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

static FRESULT close_named_path(const char* path, bool is_cwd)
{
    if (is_cached_path(path, is_cwd))
        return cpmfs_close_cache();
    return FR_OK;
}

static FRESULT check_cluster_guard_path(const char* path)
{
    if (!cluster_guard)
        return FR_OK;
    FIL tmp;
    memset(&tmp, 0, sizeof tmp);
    FRESULT fr = f_open(&tmp, path, FA_READ);
    if (fr != FR_OK)
        return fr == FR_NO_FILE ? FR_OK : fr;
    DWORD sclust = tmp.obj.sclust;
    f_close(&tmp);
    return cluster_guard(sclust) ? FR_DENIED : FR_OK;
}

static FRESULT open_cached_fcb(const char* root, const fcb_t* fcb, uint8_t mode)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, fcb->fn))
        return FR_INVALID_NAME;
    char fullpath[CPMFS_PATH_MAX];
    if (!cpmfs_build_path(fullpath, root, fatfn))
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
        if (cluster_guard && cluster_guard(cached_file.file.obj.sclust)) {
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

uint8_t cpmfs_open(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                   bool make_new, bool drive_ro, FRESULT* out_fr)
{
    FILINFO info;
    memset(&info, 0, sizeof info);
    uint8_t mode = FA_READ | FA_WRITE;

    if (!make_new) {
        FRESULT fr = lookup_file(root, fcb->fn, &info);
        if (fr != FR_OK) {
            set_fr(out_fr, fr);
            return CPMFS_ERROR;
        }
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
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    if (!make_new)
        file_attributes(fcb->fn, info.fattrib);
    update_fcb_extent(geom, fcb);
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

uint8_t cpmfs_close(const char* root, const fcb_t* fcb, FRESULT* out_fr)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, fcb->fn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }
    char path[CPMFS_PATH_MAX];
    if (!cpmfs_build_path(path, root, fatfn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }

    bool is_cwd = root_is_cwd(root);
    FRESULT fr;
    if (is_cached_path(path, is_cwd)) {
        fr = cpmfs_close_cache();
    } else {
        FILINFO info;
        fr = stat_file(path, &info);
    }
    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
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
    } else {
        if (++search.entry.ex == EXTCNT) {
            search.entry.ex = 0;
            search.entry.s2++;
        }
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

uint8_t cpmfs_read(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                   bool random_io, uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT) {
        set_fr(out_fr, FR_OK);
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_EOF;
    }

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    FIL* file = &cached_file.file;
    if (offset >= f_size(file)) {
        set_fr(out_fr, FR_OK);
        return random_io && offset / EXTSIZ > (f_size(file) ? (f_size(file) - 1) / EXTSIZ : 0)
            ? CPMFS_UNWRITTEN_EXTENT : CPMFS_EOF;
    }

    fr = seek_file(file, offset, false, rec_buf);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    UINT br = 0;
    fr = f_read(file, rec_buf, RECSIZ, &br);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }
    if (br == 0) {
        set_fr(out_fr, FR_OK);
        return CPMFS_EOF;
    }
    memset(rec_buf + br, 0x1a, RECSIZ - br);

    if (!random_io)
        offset += RECSIZ;
    fcb_setseq(fcb, offset);
    update_fcb_extent(geom, fcb);
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

uint8_t cpmfs_write(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb,
                    bool random_io, const uint8_t rec_buf[RECSIZ], FRESULT* out_fr)
{
    uint32_t offset = random_io ? fcb_randoffset(fcb) : fcb_seqoffset(fcb);
    if (offset >= FILE_LIMIT) {
        set_fr(out_fr, FR_OK);
        return random_io ? CPMFS_RECORD_RANGE : CPMFS_DISK_FULL;
    }

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    uint8_t zero_buf[RECSIZ];
    FIL* file = &cached_file.file;
    fr = seek_file(file, offset, true, zero_buf);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    UINT bw = 0;
    fr = ffw_write_exact(file, rec_buf, RECSIZ, &bw);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    if (!random_io)
        offset += RECSIZ;
    fcb_setseq(fcb, offset);
    update_fcb_extent(geom, fcb);
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

uint8_t cpmfs_delete(const char* root, const fcb_t* fcb, FRESULT* out_fr)
{
    DIR dir;
    FRESULT fr = f_opendir(&dir, dir_path(root));
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    bool is_cwd = root_is_cwd(root);
    uint8_t name[11];
    FILINFO info;
    bool matched = false;
    while ((fr = next_matching_file(&dir, fcb->fn, &info, name)) == FR_OK) {
        char path[CPMFS_PATH_MAX];
        if (!cpmfs_build_path(path, root, info.fname)) {
            fr = FR_INVALID_NAME;
            break;
        }
        matched = true;
        fr = check_cluster_guard_path(path);
        if (fr == FR_OK)
            fr = close_named_path(path, is_cwd);
        if (fr == FR_OK)
            fr = f_unlink(path);
        if (fr != FR_OK)
            break;
    }
    FRESULT closed = f_closedir(&dir);
    if (fr == FR_NO_FILE && matched)
        fr = closed;
    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

uint8_t cpmfs_rename(const char* root, const fcb_t* fcb, FRESULT* out_fr)
{
    char old_fat[13], new_fat[13];
    if (!fcb_fatname(old_fat, fcb->fn) || !fcb_fatname(new_fat, fcb->al + 1)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }
    char old_path[CPMFS_PATH_MAX], new_path[CPMFS_PATH_MAX];
    if (!cpmfs_build_path(old_path, root, old_fat) ||
        !cpmfs_build_path(new_path, root, new_fat)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }

    bool is_cwd = root_is_cwd(root);
    FILINFO info;
    FRESULT fr = stat_file(old_path, &info);
    if (fr == FR_OK && (info.fattrib & AM_RDO))
        fr = FR_DENIED;
    if (fr == FR_OK)
        fr = check_cluster_guard_path(old_path);
    if (fr == FR_OK)
        fr = check_cluster_guard_path(new_path);
    if (fr == FR_OK)
        fr = close_named_path(old_path, is_cwd);
    if (fr == FR_OK)
        fr = f_rename(old_path, new_path);
    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

uint8_t cpmfs_set_attrib(const char* root, const fcb_t* fcb, FRESULT* out_fr)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, fcb->fn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }
    char path[CPMFS_PATH_MAX];
    if (!cpmfs_build_path(path, root, fatfn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }

    bool is_cwd = root_is_cwd(root);
    FILINFO info;
    FRESULT fr = stat_file(path, &info);
    if (fr == FR_OK)
        fr = check_cluster_guard_path(path);
    if (fr == FR_OK)
        fr = close_named_path(path, is_cwd);
    if (fr == FR_OK) {
        BYTE attr = 0;
        if (fcb->fn[8] & 0x80)
            attr |= AM_RDO;
        if (fcb->fn[9] & 0x80)
            attr |= AM_SYS;
        fr = f_chmod(path, attr, AM_RDO | AM_SYS);
    }
    set_fr(out_fr, fr);
    return fr == FR_OK ? CPMFS_OK : CPMFS_ERROR;
}

uint8_t cpmfs_file_size(const char* root, fcb_t* fcb, FRESULT* out_fr)
{
    char fatfn[13];
    if (!fcb_fatname(fatfn, fcb->fn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }
    char path[CPMFS_PATH_MAX];
    if (!cpmfs_build_path(path, root, fatfn)) {
        set_fr(out_fr, FR_INVALID_NAME);
        return CPMFS_ERROR;
    }

    bool is_cwd = root_is_cwd(root);
    if (is_cached_path(path, is_cwd) && f_error(&cached_file.file) == FR_OK) {
        FRESULT fr = f_sync(&cached_file.file);
        if (fr != FR_OK) {
            set_fr(out_fr, fr);
            return CPMFS_ERROR;
        }
    }

    FILINFO info;
    FRESULT fr = lookup_file(root, fcb->fn, &info);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }
    if (info.fsize > FILE_LIMIT) {
        set_fr(out_fr, FR_OK);
        return CPMFS_ERROR;
    }
    fcb_setrand(fcb, record_count(info.fsize));
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}

void cpmfs_rand_record(fcb_t* fcb)
{
    fcb_setrand(fcb, record_count(fcb_seqoffset(fcb)));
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

FRESULT cpmfs_alloc_vector(const char* root, const cpmfs_geom_t* geom,
                           uint8_t* alv_buf, uint16_t alv_len)
{
    if (alv_len < geom->alv_bytes)
        return FR_INVALID_PARAMETER;
    uint16_t used = geom->total_blocks;
    FRESULT fr = cpmfs_count_used_blocks(root, geom, &used);
    cpmfs_fill_alv_bytes(&used, alv_buf, geom->alv_bytes);
    return fr;
}

uint8_t cpmfs_truncate(const char* root, const cpmfs_geom_t* geom, fcb_t* fcb, FRESULT* out_fr)
{
    uint32_t offset = fcb_randoffset(fcb);
    if (offset >= FILE_LIMIT) {
        set_fr(out_fr, FR_OK);
        return CPMFS_RECORD_RANGE;
    }

    FRESULT fr = open_cached_fcb(root, fcb, FA_READ | FA_WRITE);
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    FIL* file = &cached_file.file;
    if (offset > f_size(file)) {
        set_fr(out_fr, FR_OK);
        return CPMFS_ERROR;
    }
    if (offset < f_size(file)) {
        fr = f_lseek(file, offset);
        if (fr == FR_OK && f_tell(file) != offset)
            fr = FR_INT_ERR;
        if (fr == FR_OK)
            fr = f_truncate(file);
        if (fr == FR_OK)
            fr = f_sync(file);
        if (fr != FR_OK) {
            set_fr(out_fr, fr);
            return CPMFS_ERROR;
        }
    }

    fcb_setseq(fcb, offset);
    update_fcb_extent(geom, fcb);
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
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
    if (!cache_valid_for_root(root))
        return FR_OK;
    return f_sync(&cached_file.file);
}

uint8_t cpmfs_file_datetime(const char* root, const fcb_t* fcb,
                            cpm_stamp_t* out_access, cpm_stamp_t* out_update,
                            FRESULT* out_fr)
{
    FILINFO info;
    memset(&info, 0, sizeof info);
    FRESULT fr;

    if (memchr(fcb->fn, '?', sizeof fcb->fn)) {
        fr = lookup_file(root, fcb->fn, &info);
    } else {
        char fatfn[13];
        char path[CPMFS_PATH_MAX];
        if (!fcb_fatname(fatfn, fcb->fn) || !cpmfs_build_path(path, root, fatfn)) {
            set_fr(out_fr, FR_INVALID_NAME);
            return CPMFS_ERROR;
        }
        fr = stat_file(path, &info);
    }
    if (fr != FR_OK) {
        set_fr(out_fr, fr);
        return CPMFS_ERROR;
    }

    if (out_access)
        memset(out_access, 0, sizeof *out_access);
    if (out_update)
        fcb_fat_to_cpm_stamp(info.fdate, info.ftime, out_update);
    set_fr(out_fr, FR_OK);
    return CPMFS_OK;
}
