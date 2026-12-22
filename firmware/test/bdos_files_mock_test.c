#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "bdos/internal.h"
#include "simh/image.h"
#include "diskio.h"
#include "ff.h"

#define MAX_VFILES (BDOS_DIR_ENTRIES + 10)

typedef struct {
    char dir[BDOS_ROOT_MAX];
    char name[16];
    uint32_t size;
    uint32_t cap;
    uint8_t* data;
    WORD date, time;
    BYTE attr;
    DWORD sclust;
    bool present;
} mock_file_t;

static mock_file_t vfiles[MAX_VFILES];
static FATFS mock_fs;
static UINT write_limit;
static bool fail_close;
static unsigned syncs;
static unsigned stats;
static unsigned dir_reads;
static unsigned opens;
static DWORD next_cluster;

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

int putchar(int c)
{
    return c;
}

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    (void)stream;
    (void)put;
    (void)get;
    (void)mode;
}

void fdev_set_udata(FILE* stream, void* data)
{
    (void)stream;
    (void)data;
}

void* fdev_get_udata(FILE* stream)
{
    (void)stream;
    return NULL;
}

static void split_vpath(const char* path, char out_dir[BDOS_ROOT_MAX], char out_name[16])
{
    const char* slash = strrchr(path, '/');
    if (slash == NULL) {
        strcpy(out_dir, ".");
        assert(strlen(path) < 16);
        strcpy(out_name, path);
    } else if (slash == path) {
        strcpy(out_dir, "/");
        assert(strlen(slash + 1) < 16);
        strcpy(out_name, slash + 1);
    } else {
        size_t dlen = (size_t)(slash - path);
        assert(dlen < BDOS_ROOT_MAX);
        memcpy(out_dir, path, dlen);
        out_dir[dlen] = '\0';
        assert(strlen(slash + 1) < 16);
        strcpy(out_name, slash + 1);
    }
}

static mock_file_t* find_vfile(const char* path)
{
    char d[BDOS_ROOT_MAX], n[16];
    split_vpath(path, d, n);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (vfiles[i].present &&
            strcasecmp(vfiles[i].dir, d) == 0 &&
            strcasecmp(vfiles[i].name, n) == 0) {
            return &vfiles[i];
        }
    }
    return NULL;
}

static mock_file_t* file_from_fil(FIL* fp)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (vfiles[i].present && vfiles[i].sclust == fp->obj.sclust)
            return &vfiles[i];
    }
    assert(0);
    return NULL;
}

static void ensure_cap(mock_file_t* mf, uint32_t need)
{
    if (need <= mf->cap)
        return;
    uint32_t new_cap = need < 256u ? 256u : need * 2u;
    mf->data = realloc(mf->data, new_cap);
    assert(mf->data != NULL);
    memset(mf->data + mf->cap, 0, new_cap - mf->cap);
    mf->cap = new_cap;
}

static void add_vfile(const char* dir, const char* name, DWORD sclust,
                      uint8_t fill, uint32_t size, BYTE attr)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (!vfiles[i].present) {
            assert(strlen(dir) < sizeof vfiles[i].dir);
            assert(strlen(name) < sizeof vfiles[i].name);
            strcpy(vfiles[i].dir, dir);
            strcpy(vfiles[i].name, name);
            vfiles[i].sclust = sclust;
            vfiles[i].size = size;
            vfiles[i].cap = size ? size : 256u;
            free(vfiles[i].data);
            vfiles[i].data = calloc(vfiles[i].cap, 1);
            assert(vfiles[i].data != NULL);
            if (size)
                memset(vfiles[i].data, fill, size);
            vfiles[i].attr = attr;
            vfiles[i].present = true;
            return;
        }
    }
    assert(0);
}

static void reset_fs(void)
{
    fail_close = false;
    bdos_close_all(true);
    for (uint8_t u = 0; u < SIMH_IMAGE_COUNT; u++)
        simh_image_unmount(u);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_file_t){ 0 };
    }
    mock_fs = (FATFS){ .id = 1, .fs_type = FS_FAT32, .cdir = 0, .csize = 64 };
    write_limit = UINT_MAX;
    syncs = 0;
    stats = 0;
    dir_reads = 0;
    opens = 0;
    next_cluster = 100;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    opens++;
    mock_file_t* mf = find_vfile(path);
    if (mode & FA_CREATE_NEW) {
        if (mf)
            return FR_EXIST;
        char d[BDOS_ROOT_MAX], n[16];
        split_vpath(path, d, n);
        add_vfile(d, n, next_cluster++, 0, 0, 0);
        mf = find_vfile(path);
        assert(mf != NULL);
    } else if (!mf) {
        return FR_NO_FILE;
    }
    if (mf->attr & AM_DIR)
        return FR_NO_FILE;
    if ((mode & FA_WRITE) && (mf->attr & AM_RDO))
        return FR_DENIED;
    memset(fp, 0, sizeof *fp);
    fp->obj.fs = &mock_fs;
    fp->obj.id = mock_fs.id;
    fp->obj.attr = mf->attr;
    fp->obj.sclust = mf->sclust;
    fp->obj.objsize = mf->size;
    fp->fptr = 0;
    fp->flag = mode;
    fp->err = FR_OK;
    return FR_OK;
}

FRESULT f_close(FIL* fp)
{
    if (fp->obj.sclust == 0)
        return FR_INVALID_OBJECT;
    file_from_fil(fp);
    if (fail_close)
        return FR_DISK_ERR;
    fp->obj.sclust = 0;
    return FR_OK;
}

FRESULT f_lseek(FIL* fp, FSIZE_t ofs)
{
#if FF_USE_FASTSEEK
    if (ofs == CREATE_LINKMAP && fp->cltbl)
        return FR_NOT_ENOUGH_CORE;
#endif
    mock_file_t* mf = file_from_fil(fp);
    if (ofs > mf->size)
        return FR_INVALID_PARAMETER;
    fp->fptr = ofs;
    return FR_OK;
}

FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    mock_file_t* mf = file_from_fil(fp);
    FSIZE_t rem = fp->fptr < mf->size ? mf->size - fp->fptr : 0;
    *br = btr < rem ? btr : (UINT)rem;
    if (*br > 0) {
        memcpy(buff, mf->data + fp->fptr, *br);
        fp->fptr += *br;
    }
    return FR_OK;
}

FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw)
{
    mock_file_t* mf = file_from_fil(fp);
    if (mf->attr & AM_RDO)
        return FR_DENIED;
    if (btw > write_limit)
        btw = write_limit;
    uint32_t end = (uint32_t)fp->fptr + btw;
    ensure_cap(mf, end);
    memcpy(mf->data + fp->fptr, buff, btw);
    fp->fptr = end;
    if (end > mf->size)
        mf->size = fp->obj.objsize = end;
    *bw = btw;
    return FR_OK;
}

FRESULT f_sync(FIL* fp)
{
    file_from_fil(fp);
    syncs++;
    return FR_OK;
}

DRESULT disk_sync(BYTE pdrv)
{
    (void)pdrv;
    return RES_OK;
}

FRESULT f_truncate(FIL* fp)
{
    mock_file_t* mf = file_from_fil(fp);
    mf->size = fp->obj.objsize = (uint32_t)fp->fptr;
    return FR_OK;
}

FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    memset(dp, 0, sizeof *dp);
    dp->obj.fs = &mock_fs;
    dp->obj.id = mock_fs.id;
    dp->dptr = 0;
    dp->sect = 0;
    /* Encode matched dir path index is not stored in DIR; reuse dir->obj.sclust = hash/index via static */
    dp->obj.sclust = 0;
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (vfiles[i].present && strcasecmp(vfiles[i].dir, path) == 0) {
            dp->obj.sclust = i + 1;
            break;
        }
    }
    /* Keep exact dir string in static slot per open search (host tests open one DIR at a time) */
    dp->dir = (BYTE*)(uintptr_t)path;
    return FR_OK;
}

FRESULT f_closedir(DIR* dp)
{
    (void)dp;
    return FR_OK;
}

FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    dir_reads++;
    const char* target = (const char*)(uintptr_t)dp->dir;
    while (dp->dptr < MAX_VFILES) {
        const mock_file_t* mf = &vfiles[dp->dptr++];
        if (mf->present && strcasecmp(mf->dir, target) == 0) {
            strcpy(fno->fname, mf->name);
            fno->fsize = mf->size;
            fno->fattrib = mf->attr;
            fno->fdate = mf->date;
            fno->ftime = mf->time;
            return FR_OK;
        }
    }
    fno->fname[0] = '\0';
    return FR_OK;
}

FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    stats++;
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
    if (fno) {
        strcpy(fno->fname, mf->name);
        fno->fsize = mf->size;
        fno->fattrib = mf->attr;
    }
    return FR_OK;
}

FRESULT f_unlink(const TCHAR* path)
{
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
    if (mf->attr & AM_RDO)
        return FR_DENIED;
    mf->present = false;
    return FR_OK;
}

FRESULT f_rename(const TCHAR* old_path, const TCHAR* new_path)
{
    mock_file_t* mf = find_vfile(old_path);
    if (!mf)
        return FR_NO_FILE;
    if (find_vfile(new_path))
        return FR_EXIST;
    char d[BDOS_ROOT_MAX], n[16];
    split_vpath(new_path, d, n);
    strcpy(mf->dir, d);
    strcpy(mf->name, n);
    return FR_OK;
}

FRESULT f_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
    mf->attr = (mf->attr & ~mask) | (attr & mask);
    return FR_OK;
}

static fcb_t make_fcb(const char* name)
{
    fcb_t fcb;
    memset(&fcb, 0, sizeof fcb);
    fcb_setname(fcb.fn, name);
    return fcb;
}

static void test_multiroot_isolation(void)
{
    reset_fs();
    add_vfile("/D1", "SAME.TXT", 10, 0x11, 256, 0);
    add_vfile("/D10", "SAME.TXT", 11, 0x33, 128, 0);
    add_vfile("/D2", "SAME.TXT", 12, 0x22, 128, 0);

    fcb_t f0 = make_fcb("SAME.TXT");
    fcb_t f1 = make_fcb("SAME.TXT");
    fcb_t f2 = make_fcb("SAME.TXT");
    uint8_t buf[RECSIZ];
    FRESULT fr = FR_OK;

    assert(metadata_open("/D1", 0, &f0, false, NULL) == FR_OK);
    memset(buf, 0xA5, sizeof buf);
    assert(record_transfer("/D1", 0, &f0, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);

    /* Reading same filename in /D2 and /D10 must not hit /D1 cache */
    assert(record_transfer("/D2", 0, &f1, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x22);

    assert(record_transfer("/D10", 0, &f2, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x33);

    /* Root prefix check: /D10 is cached now, so cache_sync("/D1") must not sync /D10 */
    unsigned before = syncs;
    assert(cache_sync("/D1") == FR_OK && syncs == before);
    assert(cache_sync("/D10") == FR_OK && syncs == before + 1);

    /* Re-reading record 0 of /D1/SAME.TXT must return the updated 0xA5 byte */
    f0 = make_fcb("SAME.TXT");
    assert(record_transfer("/D1", 0, &f0, BDOS_RANDOM_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xA5);
}

static void test_cluster_guard_with_image(void)
{
    reset_fs();
    add_vfile("/ROMWBW", "HD0.IMG", 42, 0xE5, 1024u * SIMH_BLOCK_SIZE, 0);
    add_vfile("/ROMWBW", "SAFE.TXT", 43, 0x5A, 128, 0);

    assert(simh_image_mount(1, "/ROMWBW/HD0.IMG", 0));

    fcb_t f = make_fcb("HD0.IMG");
    uint8_t buf[RECSIZ] = { 0 };
    FRESULT fr = FR_OK;

    assert(metadata_open("/ROMWBW", 0, &f, false, NULL) == FR_DENIED);
    assert(record_transfer("/ROMWBW", 0, &f, BDOS_SEQ_READ, buf, &fr) == BDOS_ERROR && fr == FR_DENIED);
    assert(record_transfer("/ROMWBW", 0, &f, BDOS_SEQ_WRITE, buf, &fr) == BDOS_ERROR && fr == FR_DENIED);
    assert(metadata_apply(F_DELETE, "/ROMWBW", 0, &f, &fr) == BDOS_ERROR && fr == FR_DENIED);
    assert(metadata_apply(F_ATTRIB, "/ROMWBW", 0, &f, &fr) == BDOS_ERROR && fr == FR_DENIED);
    assert(metadata_apply(F_TRUNC, "/ROMWBW", 0, &f, &fr) == BDOS_ERROR && fr == FR_DENIED);

    /* Rename rejected when mounted image is source OR target */
    fcb_t ren_src = make_fcb("HD0.IMG");
    fcb_setname(ren_src.al + 1, "OTHER.IMG");
    assert(metadata_apply(F_RENAME, "/ROMWBW", 0, &ren_src, &fr) == BDOS_ERROR && fr == FR_DENIED);

    fcb_t ren_dst = make_fcb("SAFE.TXT");
    fcb_setname(ren_dst.al + 1, "HD0.IMG");
    assert(metadata_apply(F_RENAME, "/ROMWBW", 0, &ren_dst, &fr) == BDOS_ERROR && fr == FR_DENIED);

    /* Unmounted file on same directory succeeds */
    fcb_t safe = make_fcb("SAFE.TXT");
    assert(record_transfer("/ROMWBW", 0, &safe, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x5A);

    /* Unmounting image slot 1 restores BDOS access */
    assert(simh_image_unmount(1) == FR_OK);
    f = make_fcb("HD0.IMG");
    assert(metadata_open("/ROMWBW", 0, &f, false, NULL) == FR_OK);
    assert(metadata_apply(F_CLOSE, "/ROMWBW", 0, &f, &fr) == BDOS_OK);
}

static void test_cpm3_helpers(void)
{
    reset_fs();
    add_vfile("/WORK", "DATA.BIN", 50, 0x3c, 4 * RECSIZ, 0);

    /* CP/M 3 BDOS 99 truncate */
    fcb_t f = make_fcb("DATA.BIN");
    FRESULT fr = FR_OK;
    f.r0 = 2;
    assert(metadata_apply(F_TRUNC, "/WORK", 0, &f, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/DATA.BIN")->size == 2 * RECSIZ);
    assert(f.cr == 2);

    /* Truncate at exact EOF succeeds */
    assert(metadata_apply(F_TRUNC, "/WORK", 0, &f, &fr) == BDOS_OK);

    /* Truncate past EOF fails */
    f.r0 = 3;
    assert(metadata_apply(F_TRUNC, "/WORK", 0, &f, &fr) == BDOS_ERROR && fr == FR_OK);

    /* Truncate out of 8 MiB range */
    f.r2 = 1;
    f.r0 = 0;
    assert(metadata_apply(F_TRUNC, "/WORK", 0, &f, &fr) == BDOS_RECORD_RANGE);

    /* Former CP/M 3 file date request is unsupported. */
    f = make_fcb("DATA.BIN");
    fcb_t before = f;
    assert(metadata_apply(102, "/WORK", 0, &f, &fr) == BDOS_ERROR);
    assert(fr == FR_INVALID_PARAMETER && memcmp(&f, &before, sizeof f) == 0);
}

static dir_t matched_entry(void)
{
    const dir_t* data;
    uint8_t bytes;
    uint8_t slot = search_result(&data, &bytes);
    assert(bytes == sizeof(dir_t) || bytes == RECSIZ);
    return data[slot];
}

static void test_shared_user_directory(void)
{
    reset_fs();
    static const uint8_t users[] = { 0, 1, 15, 16, 31 };
    uint8_t buffer[RECSIZ];
    fcb_t file = make_fcb("SAME.TXT");
    FRESULT fr;

    assert(record_transfer("/WORK", 15, &file, BDOS_SEQ_READ, buffer, &fr) == BDOS_ERROR);
    assert(fr == FR_NO_FILE && stats == 0 && dir_reads == 0);
    fcb_t invalid = make_fcb("BAD?.TXT");
    assert(metadata_apply(F_MAKE, "/WORK", 15, &invalid, &fr) == BDOS_ERROR);
    assert(fr == FR_INVALID_NAME && find_vfile("/WORK/_USERS.CPM") == NULL);

    assert(metadata_apply(F_MAKE, "/WORK", 31, &file, &fr) == BDOS_OK);
    memset(buffer, 0x81, sizeof buffer);
    assert(record_transfer("/WORK", 31, &file, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/SAME.TXT") && find_vfile("/WORK/_USERS.CPM") == NULL);

    file = make_fcb("SAME.TXT");
    assert(metadata_apply(F_MAKE, "/WORK", 0, &file, &fr) == BDOS_ERROR);
    assert(fr == FR_EXIST);
    assert(metadata_open("/WORK", 0, &file, false, NULL) == FR_OK);
    unsigned before_stats = stats, before_reads = dir_reads, before_opens = opens;
    for (unsigned i = 0; i < sizeof users; i++) {
        file = make_fcb("SAME.TXT");
        assert(record_transfer("/WORK", users[i], &file, BDOS_SEQ_READ, buffer, &fr) == BDOS_OK);
        assert(buffer[0] == 0x81);
    }
    assert(stats == before_stats && opens == before_opens && dir_reads == before_reads);

    fcb_t other = make_fcb("OTHER.TXT");
    assert(metadata_apply(F_MAKE, "/WORK", 1, &other, &fr) == BDOS_OK);
    memset(buffer, 0x42, sizeof buffer);
    assert(record_transfer("/WORK", 16, &other, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK);

    fcb_t pattern = { .dr = '?' };
    dir_t entry;
    assert(search_begin("/WORK", 31, true, &pattern) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 0 && entry.al[0] == BDOS_DIR_BLOCKS);

    assert(search_next(15) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 0 && entry.al[0] == BDOS_DIR_BLOCKS);
    assert(search_next(15) == FR_NO_FILE);
    dir_t network_entry;
    fcb_t mask = make_fcb("SAME.TXT");
    assert(search_begin("/WORK", 15, false, &mask) == FR_OK);
    network_entry = matched_entry();
    assert(network_entry.uu == 15 && network_entry.al[0] == entry.al[0]);
    assert(search_next(15) == FR_NO_FILE);

    assert(search_begin("/WORK", 31, true, &mask) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 31 && entry.al[0] == BDOS_DIR_BLOCKS);
    assert(search_next(15) == FR_NO_FILE);

    assert(search_begin("/WORK", 15, false, &pattern) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 0 && entry.al[0] == BDOS_DIR_BLOCKS);
    assert(search_next(15) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 0 && entry.al[0] == BDOS_DIR_BLOCKS);
    assert(search_next(15) == FR_NO_FILE);

    /* A Search Next by another export user must leave the buffered match available. */
    fcb_t any_name = make_fcb("????????.???");
    assert(search_begin("/WORK", 15, false, &any_name) == FR_OK);
    assert(search_next(14) == FR_NO_FILE);
    assert(search_next(15) == FR_OK);
    assert(matched_entry().uu == 15);

    fcb_t rename = make_fcb("SAME.TXT");
    fcb_setname(rename.al + 1, "MOVED.TXT");
    assert(metadata_apply(F_RENAME, "/WORK", 16, &rename, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/SAME.TXT") == NULL);
    file = make_fcb("MOVED.TXT");
    assert(record_transfer("/WORK", 0, &file, BDOS_SEQ_READ, buffer, &fr) == BDOS_OK);
    assert(buffer[0] == 0x81);
    file.fn[9] |= 0x80;
    assert(metadata_apply(F_ATTRIB, "/WORK", 15, &file, &fr) == BDOS_OK);
    assert((find_vfile("/WORK/MOVED.TXT")->attr & AM_SYS) != 0);
    fcb_t erase = make_fcb("MOVE?.TXT");
    assert(metadata_apply(F_DELETE, "/WORK", 1, &erase, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/MOVED.TXT") == NULL && find_vfile("/WORK/OTHER.TXT"));
}

static void test_ordinary_files_and_subdirectories(void)
{
    reset_fs();
    FRESULT fr;
    uint8_t buffer[RECSIZ];
    fcb_t file = make_fcb("_users.cpm");
    file.fn[8] |= 0x80;
    assert(metadata_apply(F_MAKE, "/WORK", 31, &file, &fr) == BDOS_OK);
    memset(buffer, 0x42, sizeof buffer);
    assert(record_transfer("/WORK", 0, &file, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK);
    assert(metadata_apply(F_DELETE, "/WORK", 15, &file, &fr) == BDOS_OK);

    add_vfile("/WORK", "SAFE.TXT", 10, 0x12, RECSIZ, 0);
    fcb_t rename = make_fcb("SAFE.TXT");
    memcpy(rename.al + 1, file.fn, sizeof file.fn);
    assert(metadata_apply(F_RENAME, "/WORK", 0, &rename, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/_USERS.CPM")->data[0] == 0x12);
    assert(metadata_open("/WORK", 1, &file, false, NULL) == FR_OK);

    add_vfile("/WORK", "\xc1.TXT", 14, 0x16, RECSIZ, 0);
    fcb_t all = make_fcb("????????.???");
    all.fn[9] |= 0x80;
    assert(metadata_apply(F_ATTRIB, "/WORK", 0, &all, &fr) == (FEAT_BDOS_FAT_WILDCARD_MUTATIONS ? BDOS_OK : BDOS_ERROR));
    assert(!!(find_vfile("/WORK/_USERS.CPM")->attr & AM_SYS) == FEAT_BDOS_FAT_WILDCARD_MUTATIONS);
    assert(find_vfile("/WORK/\xc1.TXT")->attr == 0);
    assert(metadata_apply(F_DELETE, "/WORK", 0, &all, &fr) == BDOS_OK);
    assert(find_vfile("/WORK/_USERS.CPM") == NULL);
    assert(find_vfile("/WORK/\xc1.TXT")->data[0] == 0x16);

    add_vfile("/BLOCK", "_USERS.CPM", 15, 0, 0, AM_DIR);
    add_vfile("/BLOCK/_USERS.CPM", "LAYOUT.ID", 16, 0x61, 4, 0);
    add_vfile("/BLOCK/_USERS.CPM", "NESTED.TXT", 17, 0x71, RECSIZ, 0);
    add_vfile("/BLOCK", "SAFE.TXT", 18, 0x21, RECSIZ, 0);
    assert((fr = metadata_open("/BLOCK", 1, &file, false, NULL)) != FR_OK);
    assert(fr == FR_NO_FILE);
    fcb_t nested = make_fcb("NESTED.TXT");
    assert((fr = metadata_open("/BLOCK", 31, &nested, false, NULL)) != FR_OK);
    assert(fr == FR_NO_FILE);

    fcb_t directory = { .dr = '?' };
    dir_t entry;
    assert(search_begin("/BLOCK", 31, true, &directory) == FR_OK);
    entry = matched_entry();
    assert(entry.uu == 0 && memcmp(entry.fn, "SAFE    TX", 10) == 0);
    assert(search_next(15) == FR_NO_FILE);
    assert(metadata_apply(F_DELETE, "/BLOCK", 15, &all, &fr) == BDOS_OK);
    assert(find_vfile("/BLOCK/SAFE.TXT") == NULL);
    assert(find_vfile("/BLOCK/_USERS.CPM")->attr == AM_DIR);
    assert(find_vfile("/BLOCK/_USERS.CPM/LAYOUT.ID")->size == 4);
    assert(find_vfile("/BLOCK/_USERS.CPM/NESTED.TXT")->data[0] == 0x71);
}

static void test_wildcard_rename(void)
{
    reset_fs();
    add_vfile("/WORK", "FILE1.TXT", 20, 1, RECSIZ, 0);
    add_vfile("/WORK", "FILE2.TXT", 21, 2, RECSIZ, 0);
    fcb_t rename = make_fcb("FILE?.TXT");
    FRESULT fr;
    fcb_setname(rename.al + 1, "SAME.TXT");
    assert(metadata_apply(F_RENAME, "/WORK", 0, &rename, &fr) == BDOS_ERROR);
    if (!FEAT_BDOS_FAT_WILDCARD_MUTATIONS) {
        assert(fr == FR_INVALID_NAME);
        rename = make_fcb("FILE1.TXT");
        fcb_setname(rename.al + 1, "?????.BIN");
        assert(metadata_apply(F_RENAME, "/WORK", 0, &rename, &fr) == BDOS_ERROR);
        assert(fr == FR_INVALID_NAME && find_vfile("/WORK/FILE1.TXT") && find_vfile("/WORK/FILE2.TXT"));
        return;
    }
    assert(fr == FR_EXIST && find_vfile("/WORK/FILE1.TXT") && find_vfile("/WORK/FILE2.TXT"));

    unsigned reads_before = dir_reads;
    fcb_setname(rename.al + 1, "?????.BIN");
    assert(metadata_apply(F_RENAME, "/WORK", 0, &rename, &fr) == BDOS_OK);
    /* Two source files and EOF, once for validation and once for renaming. */
    assert(dir_reads == reads_before + 6);
    assert(find_vfile("/WORK/FILE1.BIN")->data[0] == 1);
    assert(find_vfile("/WORK/FILE2.BIN")->data[0] == 2);
    assert(find_vfile("/WORK/FILE1.TXT") == NULL && find_vfile("/WORK/FILE2.TXT") == NULL);
}

static void test_warm_pair_and_seek(void)
{
    reset_fs();
    enum { RECORDS = 130 };
    add_vfile("/WORK", "SOURCE.BIN", 30, 0x65, RECORDS * RECSIZ, 0);
    fcb_t source = make_fcb("SOURCE.BIN");
    fcb_t copy = make_fcb("COPY.BIN");
    FRESULT fr;
    assert(metadata_open("/WORK", 0, &source, false, NULL) == FR_OK);
    assert((source.al[0] | (uint16_t)source.al[1] << 8) == BDOS_DIR_BLOCKS);
    assert(metadata_apply(F_MAKE, "/WORK", 31, &copy, &fr) == BDOS_OK);

    uint8_t buffer[RECSIZ];
    unsigned open_count = opens;
    unsigned dir_count = dir_reads;
    unsigned stat_count = stats;
    unsigned sync_count = syncs;
    for (unsigned i = 0; i < RECORDS; i++) {
        assert(record_transfer("/WORK", 0, &source, BDOS_SEQ_READ, buffer, &fr) == BDOS_OK);
        assert(record_transfer("/WORK", 31, &copy, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK);
    }
    assert(opens == open_count && dir_reads == dir_count);
    assert(stats == stat_count && syncs == sync_count);

    fcb_setrand(&copy, 0);
    assert(record_transfer("/WORK", 31, &copy, BDOS_RANDOM_READ, buffer, &fr) == BDOS_OK);
    uint16_t first_block = copy.al[0] | (uint16_t)copy.al[1] << 8;
    assert(first_block == BDOS_DIR_BLOCKS);
    fcb_setrand(&copy, RECORDS - 1);
    assert(record_transfer("/WORK", 31, &copy, BDOS_RANDOM_READ, buffer, &fr) == BDOS_OK);
    assert(opens == open_count && dir_reads == dir_count);

    assert(bdos_close_cache() == FR_OK);
    assert(metadata_open("/WORK", 31, &copy, false, NULL) == FR_OK);
    assert((copy.al[0] | (uint16_t)copy.al[1] << 8) == first_block);
    const mock_file_t* result = find_vfile("/WORK/COPY.BIN");
    assert(result && result->size == RECORDS * RECSIZ);
    assert(memcmp(result->data, find_vfile("/WORK/SOURCE.BIN")->data, result->size) == 0);
}

static void test_directory_sectors(void)
{
    reset_fs();
    static const char* names[] = { "FIRST.TXT", "SECOND.TXT", "THIRD.TXT", "FOURTH.TXT", "FIFTH.TXT" };
    for (uint8_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        add_vfile("/WORK", names[i], 30 + i, i + 1, RECSIZ, 0);
        vfiles[i].date = 0x5821 + i;  /* 2024-01-01 through 2024-01-05 */
        vfiles[i].time = 0x73e0;       /* 14:31 */
    }

    fcb_t pattern = make_fcb("FOURTH.TXT");
    dir_t entry;
    const dir_t* sector;
    uint8_t bytes;
    assert(search_begin("/WORK", 0, true, &pattern) == FR_OK);
    assert(search_result(&sector, &bytes) == 0 && bytes == RECSIZ);
    assert(fcb_match(pattern.fn, sector[0].fn));
    assert(search_next(15) == FR_NO_FILE);

    pattern = (fcb_t){ .dr = '?' };
    assert(search_begin("/WORK", 0, true, &pattern) == FR_OK);
    for (uint8_t i = 0; i < 5; i++) {
        if (i != 0)
            assert(search_next(15) == FR_OK);
        entry = matched_entry();
        uint8_t slot = i % 3;
        assert(search_result(&sector, &bytes) == slot && bytes == RECSIZ);
        assert(entry.uu == 0 && entry.al[0] == BDOS_DIR_BLOCKS);
        fcb_t expected = make_fcb(names[i]);
        assert(fcb_match(expected.fn, entry.fn));
        const uint8_t* stamps = (const uint8_t*)&sector[3];
        const uint8_t expected_mtime[] = { (uint8_t)(0x21 + i), 0x58, 0xe0, 0x73 };
        assert(stamps[0] == 0x21);
        assert(memcmp(stamps + 5 + 10 * slot, expected_mtime, sizeof expected_mtime) == 0);
    }
    assert(sector[2].uu == 0xe5);
    const uint8_t zero_stamp[10] = {0};
    assert(memcmp((const uint8_t*)&sector[3] + 21, zero_stamp, sizeof zero_stamp) == 0);
    assert(search_next(15) == FR_NO_FILE);
}

static void test_close_all_failure(void)
{
    reset_fs();
    add_vfile("/WORK", "ONE.TXT", 30, 0, RECSIZ, 0);
    add_vfile("/WORK", "TWO.TXT", 31, 0, RECSIZ, 0);
    add_vfile("/WORK", "THREE.TXT", 32, 0, RECSIZ, 0);
    fcb_t file = make_fcb("ONE.TXT");
    assert(metadata_open("/WORK", 0, &file, false, NULL) == FR_OK);
    fcb_t pattern = { .dr = '?' };
    assert(search_begin("/WORK", 0, true, &pattern) == FR_OK);

    fail_close = true;
    // A failed mutation or drive reset leaves the search available for retry.
    assert(bdos_close_all(false) == FR_DISK_ERR);
    assert(search_next(0) == FR_OK);
    // Guest exit still discards the search even when a file close fails.
    assert(bdos_close_all(true) == FR_DISK_ERR);
    assert(search_next(0) == FR_NO_FILE);

    fail_close = false;
    assert(bdos_close_all(true) == FR_OK);
}

static void test_directory_presentation_limit(void)
{
    reset_fs();
    unsigned visible_extents = BDOS_DIR_ENTRIES / 4 * 3;
    for (unsigned i = 0; i <= visible_extents; i++) {
        char name[13];
        snprintf(name, sizeof name, "F%03u.DAT", i);
        add_vfile("/FULL", name, 2000 + i, 0, 0, 0);
    }

    FRESULT fr;
    fcb_t new_file = make_fcb("NEW.DAT");
    assert(metadata_apply(F_MAKE, "/FULL", 0, &new_file, &fr) == BDOS_OK && fr == FR_OK);

    uint8_t buffer[RECSIZ];
    memset(buffer, 0xa5, sizeof buffer);
    uint32_t second_extent = BDOS_EXTENTS_PER_ENTRY * EXTSIZ;
    fcb_setrand(&new_file, second_extent / RECSIZ);
    assert(record_transfer("/FULL", 0, &new_file, BDOS_RANDOM_WRITE, buffer, &fr) == BDOS_OK);
    const mock_file_t* created = find_vfile("/FULL/NEW.DAT");
    assert(created && created->size == second_extent + RECSIZ);
    assert(memcmp(created->data + second_extent, buffer, RECSIZ) == 0);

    fcb_t pattern = { .dr = '?' };
    assert(search_begin("/FULL", 0, true, &pattern) == FR_OK);
    unsigned count = 1;
    while ((fr = search_next(15)) == FR_OK)
        count++;
    assert(fr == FR_NO_FILE && count == visible_extents);

    assert(bdos_close_cache() == FR_OK);
    unsigned before_reads = dir_reads;
    assert(metadata_open("/FULL", 0, &new_file, false, NULL) == FR_OK);
    assert(dir_reads == before_reads);
    char first_hidden[BDOS_PATH_MAX];
    snprintf(first_hidden, sizeof first_hidden, "/FULL/F%03u.DAT", visible_extents);
    assert(find_vfile(first_hidden) && find_vfile("/FULL/NEW.DAT") == created);
}

static void test_write_capacity_and_retry(void)
{
    reset_fs();
    uint32_t old_limit = (uint32_t)(BDOS_TOTAL_BLOCKS - BDOS_DIR_BLOCKS) * BDOS_BLOCK_SIZE;
    add_vfile("/WORK", "PACKED.BIN", 30, 0x65, old_limit, 0);
    fcb_t file = make_fcb("GROW.BIN");
    FRESULT fr;
    assert(metadata_apply(F_MAKE, "/WORK", 0, &file, &fr) == BDOS_OK);

    uint8_t buffer[RECSIZ];
    memset(buffer, 0xa5, sizeof buffer);
    assert(record_transfer("/WORK", 0, &file, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK && fr == FR_OK);
    mock_file_t* grown = find_vfile("/WORK/GROW.BIN");
    assert(grown && grown->size == RECSIZ);

    memset(buffer, 0x5a, sizeof buffer);
    write_limit = 37;
    fcb_t before = file;
    assert(record_transfer("/WORK", 0, &file, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_DISK_FULL);
    assert(fr == FR_DENIED && memcmp(&file, &before, sizeof file) == 0);
    assert(grown->size == RECSIZ + write_limit);
    assert(memcmp(grown->data + RECSIZ, buffer, write_limit) == 0);

    write_limit = UINT_MAX;
    assert(record_transfer("/WORK", 0, &file, BDOS_SEQ_WRITE, buffer, &fr) == BDOS_OK && fr == FR_OK);
    assert(file.cr == 2 && grown->size == 2 * RECSIZ);
    assert(memcmp(grown->data + RECSIZ, buffer, sizeof buffer) == 0);
}

static void test_warm_record_lookup(void)
{
    reset_fs();
    add_vfile("/WORK", "SOURCE.BIN", 30, 0x65, 2 * RECSIZ, 0);
    add_vfile("/WORK", "ROFILE.BIN", 31, 0x44, RECSIZ, AM_RDO);
    add_vfile(".", "SAME.TXT", 32, 0x10, RECSIZ, 0);
    add_vfile("/", "SAME.TXT", 33, 0x20, RECSIZ, 0);
    add_vfile("A", "SAME.TXT", 34, 0x30, RECSIZ, 0);
    add_vfile("/D1", "SAME.TXT", 35, 0x40, RECSIZ, 0);
    add_vfile("/D10", "SAME.TXT", 36, 0x50, RECSIZ, 0);
    add_vfile("SUB", "REL.BIN", 37, 0x77, RECSIZ, 0);

    uint8_t buf[RECSIZ];
    FRESULT fr;
    fcb_t src = make_fcb("SOURCE.BIN");
    assert(metadata_open("/WORK", 0, &src, false, NULL) == FR_OK);
    unsigned open_count = opens;

    /* High attribute bits on fn[6], fn[8], fn[9], fn[10] still hit warm slot. */
    src.fn[6] |= 0x80;
    src.fn[8] |= 0x80;
    src.fn[9] |= 0x80;
    src.fn[10] |= 0x80;
    assert(record_transfer("/WORK", 0, &src, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x65 && opens == open_count);

    /* Fallback on lowercase FCB name, trailing slash, and mixed-case root reuses open slot. */
    fcb_t lower = make_fcb("SOURCE.BIN");
    lower.fn[0] = 's';
    assert(record_transfer("/WORK", 0, &lower, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x65 && opens == open_count);
    lower = make_fcb("SOURCE.BIN");
    assert(record_transfer("/WORK/", 0, &lower, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x65 && opens == open_count);
    lower = make_fcb("SOURCE.BIN");
    assert(record_transfer("/work", 0, &lower, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x65 && opens == open_count);

    /* Invalid FCB names never match a warm slot. */
    fcb_t bad = make_fcb("SOURCE?.BIN");
    assert(record_transfer("/WORK", 0, &bad, BDOS_SEQ_READ, buf, &fr) == BDOS_ERROR);
    assert(fr == FR_INVALID_NAME);
    bad = make_fcb("SOURCE.BIN");
    bad.fn[2] = ' ';
    assert(record_transfer("/WORK", 0, &bad, BDOS_SEQ_READ, buf, &fr) == BDOS_ERROR);
    assert(fr == FR_INVALID_NAME);
    memset(&bad, 0, sizeof bad);
    memset(bad.fn, ' ', sizeof bad.fn);
    assert(record_transfer("/WORK", 0, &bad, BDOS_SEQ_READ, buf, &fr) == BDOS_ERROR);
    assert(fr == FR_INVALID_NAME);

    /* Root boundary isolation across ".", "/", "A", "/D1", "/D10". */
    const char* roots[] = { ".", "/", "A", "/D1", "/D10" };
    const uint8_t expected[] = { 0x10, 0x20, 0x30, 0x40, 0x50 };
    for (unsigned i = 0; i < sizeof roots / sizeof roots[0]; i++) {
        fcb_t same = make_fcb("SAME.TXT");
        assert(record_transfer(roots[i], 0, &same, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
        assert(buf[0] == expected[i]);
    }

    /* Access mode upgrade: read-only warm slot fails on AM_RDO, reopens writable file. */
    fcb_t ro = make_fcb("ROFILE.BIN");
    assert(metadata_open("/WORK", 0, &ro, true, NULL) == FR_OK);
    assert(record_transfer("/WORK", 0, &ro, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x44);
    ro = make_fcb("ROFILE.BIN");
    memset(buf, 0x99, sizeof buf);
    assert(record_transfer("/WORK", 0, &ro, BDOS_SEQ_WRITE, buf, &fr) == BDOS_ERROR);
    assert(fr == FR_DENIED);

    src = make_fcb("SOURCE.BIN");
    assert(metadata_open("/WORK", 0, &src, true, NULL) == FR_OK);
    assert(record_transfer("/WORK", 0, &src, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x65);
    open_count = opens;
    src = make_fcb("SOURCE.BIN");
    memset(buf, 0x5A, sizeof buf);
    assert(record_transfer("/WORK", 0, &src, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    assert(opens == open_count + 1);
    assert(find_vfile("/WORK/SOURCE.BIN")->data[0] == 0x5A);

    /* Stale handle invalidation on volume remount (mock_fs.id change). */
    open_count = opens;
    mock_fs.id++;
    src = make_fcb("SOURCE.BIN");
    assert(record_transfer("/WORK", 0, &src, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x5A && opens == open_count + 1);

    /* Stale handle invalidation on cdir change for "." and relative "SUB". */
    fcb_t dot = make_fcb("SAME.TXT");
    assert(record_transfer(".", 0, &dot, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x10);
    open_count = opens;
    mock_fs.cdir++;
    dot = make_fcb("SAME.TXT");
    assert(record_transfer(".", 0, &dot, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x10 && opens == open_count + 1);

    fcb_t rel = make_fcb("REL.BIN");
    assert(record_transfer("SUB", 0, &rel, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x77);
    open_count = opens;
    mock_fs.cdir++;
    rel = make_fcb("REL.BIN");
    assert(record_transfer("SUB", 0, &rel, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0x77 && opens == open_count + 1);
}

static void test_single_walk_open_and_size(void)
{
    reset_fs();
    add_vfile("/WORK", "RWFILE.BIN", 60, 0x11, 2 * RECSIZ, AM_SYS);
    add_vfile("/WORK", "ROFILE.BIN", 61, 0x22, RECSIZ, AM_RDO | AM_SYS | AM_ARC);

    /* Non-wildcard open performs zero f_stat and zero f_sync calls. */
    fcb_t rw = make_fcb("RWFILE.BIN");
    unsigned before_stats = stats, before_syncs = syncs;
    assert(metadata_open("/WORK", 0, &rw, false, NULL) == FR_OK);
    assert(stats == before_stats && syncs == before_syncs);
    assert(!(rw.fn[8] & 0x80) && (rw.fn[9] & 0x80) && (rw.fn[10] & 0x80));

    /* Writing updates cached AM_ARC so reopen reflects cleared high bit on fn[10]. */
    uint8_t buf[RECSIZ] = { 0x77 };
    FRESULT fr;
    assert(record_transfer("/WORK", 0, &rw, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    rw = make_fcb("RWFILE.BIN");
    assert(metadata_open("/WORK", 0, &rw, false, NULL) == FR_OK);
    assert(stats == before_stats && syncs == before_syncs);
    assert(!(rw.fn[8] & 0x80) && (rw.fn[9] & 0x80) && !(rw.fn[10] & 0x80));

    /* F_SIZE on cached slot performs zero f_sync calls. */
    assert(metadata_apply(F_SIZE, "/WORK", 0, &rw, &fr) == BDOS_OK);
    assert(fcb_randoffset(&rw) == 2 * RECSIZ && syncs == before_syncs);

    /* AM_RDO open falls back to FA_READ while preserving RDO/SYS/ARC bits. */
    fcb_t ro = make_fcb("ROFILE.BIN");
    before_stats = stats;
    before_syncs = syncs;
    assert(metadata_open("/WORK", 0, &ro, false, NULL) == FR_OK);
    assert(stats == before_stats && syncs == before_syncs);
    assert((ro.fn[8] & 0x80) && (ro.fn[9] & 0x80) && !(ro.fn[10] & 0x80));

    /* Reopening a cached AM_RDO file reuses the slot with zero f_open calls. */
    unsigned before_opens = opens;
    ro = make_fcb("ROFILE.BIN");
    assert(metadata_open("/WORK", 0, &ro, false, NULL) == FR_OK);
    assert(opens == before_opens && stats == before_stats && syncs == before_syncs);
    assert((ro.fn[8] & 0x80) && (ro.fn[9] & 0x80) && !(ro.fn[10] & 0x80));

    assert(record_transfer("/WORK", 0, &ro, BDOS_SEQ_WRITE, buf, &fr) == BDOS_ERROR);
    assert(fr == FR_DENIED);
}

int main(void)
{
    test_multiroot_isolation();
    test_cluster_guard_with_image();
    test_cpm3_helpers();
    test_shared_user_directory();
    test_ordinary_files_and_subdirectories();
    test_wildcard_rename();
    test_warm_pair_and_seek();
    test_warm_record_lookup();
    test_single_walk_open_and_size();
    test_directory_sectors();
    test_close_all_failure();
    test_directory_presentation_limit();
    test_write_capacity_and_retry();
    reset_fs();
    return 0;
}
