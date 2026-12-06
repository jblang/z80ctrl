#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cpmfs.h"
#include "diskimg.h"
#include "fcb.h"
#include "ff.h"

#define MAX_VFILES 16

typedef struct {
    char dir[48];
    char name[16];
    uint32_t size;
    uint32_t cap;
    uint8_t* data;
    BYTE attr;
    WORD fdate;
    WORD ftime;
    DWORD sclust;
    bool present;
} mock_file_t;

static mock_file_t vfiles[MAX_VFILES];
static FATFS mock_fs;
static DWORD mock_fre_clust;
static unsigned syncs;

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

static void split_vpath(const char* path, char out_dir[48], char out_name[16])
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
        assert(dlen < 48);
        memcpy(out_dir, path, dlen);
        out_dir[dlen] = '\0';
        assert(strlen(slash + 1) < 16);
        strcpy(out_name, slash + 1);
    }
}

static mock_file_t* find_vfile(const char* path)
{
    char d[48], n[16];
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
                      uint8_t fill, uint32_t size, BYTE attr,
                      WORD fdate, WORD ftime)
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
            vfiles[i].data = calloc(vfiles[i].cap, 1);
            assert(vfiles[i].data != NULL);
            if (size)
                memset(vfiles[i].data, fill, size);
            vfiles[i].attr = attr;
            vfiles[i].fdate = fdate;
            vfiles[i].ftime = ftime;
            vfiles[i].present = true;
            return;
        }
    }
    assert(0);
}

static void reset_fs(void)
{
    cpmfs_unmount_all();
    cpmfs_set_cluster_guard(NULL);
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++)
        diskimg_unmount(u);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_file_t){ 0 };
    }
    mock_fs = (FATFS){ .id = 1, .cdir = 0, .csize = 64 };
    mock_fre_clust = 100000UL;
    syncs = 0;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    mock_file_t* mf = find_vfile(path);
    if (mode & FA_CREATE_NEW) {
        if (mf)
            return FR_EXIST;
        char d[48], n[16];
        split_vpath(path, d, n);
        add_vfile(d, n, 100u + MAX_VFILES, 0, 0, 0, 0, 0);
        mf = find_vfile(path);
        assert(mf != NULL);
    } else if (!mf) {
        return FR_NO_FILE;
    }
    if ((mode & FA_WRITE) && (mf->attr & AM_RDO))
        return FR_DENIED;
    memset(fp, 0, sizeof *fp);
    fp->obj.fs = &mock_fs;
    fp->obj.id = mock_fs.id;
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
    fp->obj.sclust = 0;
    return FR_OK;
}

FRESULT f_lseek(FIL* fp, FSIZE_t ofs)
{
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

FRESULT f_truncate(FIL* fp)
{
    mock_file_t* mf = file_from_fil(fp);
    mf->size = fp->obj.objsize = (uint32_t)fp->fptr;
    return FR_OK;
}

FRESULT f_getfree(const TCHAR* path, DWORD* nclst, FATFS** fatfs)
{
    (void)path;
    *nclst = mock_fre_clust;
    *fatfs = &mock_fs;
    return FR_OK;
}

FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    memset(dp, 0, sizeof *dp);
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
    const char* target = (const char*)(uintptr_t)dp->dir;
    while (dp->dptr < MAX_VFILES) {
        const mock_file_t* mf = &vfiles[dp->dptr++];
        if (mf->present && strcasecmp(mf->dir, target) == 0) {
            strcpy(fno->fname, mf->name);
            fno->fsize = mf->size;
            fno->fattrib = mf->attr;
            fno->fdate = mf->fdate;
            fno->ftime = mf->ftime;
            return FR_OK;
        }
    }
    fno->fname[0] = '\0';
    return FR_OK;
}

FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
    if (fno) {
        strcpy(fno->fname, mf->name);
        fno->fsize = mf->size;
        fno->fattrib = mf->attr;
        fno->fdate = mf->fdate;
        fno->ftime = mf->ftime;
    }
    return FR_OK;
}

FRESULT f_unlink(const TCHAR* path)
{
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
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
    char d[48], n[16];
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

static void test_timestamps(void)
{
    assert(fcb_cpm_days(1977, 12, 31) == 0);
    assert(fcb_cpm_days(1978, 1, 0) == 0);
    assert(fcb_cpm_days(1978, 0, 1) == 0);
    assert(fcb_cpm_days(1978, 13, 1) == 0);
    assert(fcb_cpm_days(2026, 2, 29) == 0);
    assert(fcb_cpm_days(2100, 2, 29) == 0);

    assert(fcb_cpm_days(1978, 1, 1) == 1);
    assert(fcb_cpm_days(1980, 1, 1) == 731);
    assert(fcb_cpm_days(1980, 3, 1) == 791);
    assert(fcb_cpm_days(2000, 3, 1) == 8096);

    assert(fcb_to_bcd(0) == 0x00);
    assert(fcb_to_bcd(23) == 0x23);
    assert(fcb_to_bcd(59) == 0x59);

    cpm_stamp_t st;
    WORD fdate = (WORD)(((2026 - 1980) << 9) | (12 << 5) | 5);
    WORD ftime = (WORD)((21 << 11) | (5 << 5));
    fcb_fat_to_cpm_stamp(fdate, ftime, &st);
    assert(st.days == fcb_cpm_days(2026, 12, 5));
    assert(st.hour == 0x21 && st.min == 0x05);

    fcb_fat_to_cpm_stamp(0, ftime, &st);
    assert(st.days == 0 && st.hour == 0 && st.min == 0);
}

static void test_paths_and_mounts(void)
{
    reset_fs();

    char norm[CPMFS_ROOT_MAX];
    assert(cpmfs_normalize_root(norm, NULL) && strcmp(norm, ".") == 0);
    assert(cpmfs_normalize_root(norm, "") && strcmp(norm, ".") == 0);
    assert(cpmfs_normalize_root(norm, ".") && strcmp(norm, ".") == 0);
    assert(cpmfs_normalize_root(norm, "/") && strcmp(norm, "/") == 0);
    assert(cpmfs_normalize_root(norm, "/CPM/") && strcmp(norm, "/CPM") == 0);
    assert(cpmfs_normalize_root(norm, "/CPM///") && strcmp(norm, "/CPM") == 0);

    char too_long[CPMFS_ROOT_MAX + 5];
    memset(too_long, 'A', sizeof too_long - 1);
    too_long[0] = '/';
    too_long[sizeof too_long - 1] = '\0';
    assert(!cpmfs_normalize_root(norm, too_long));

    char full[CPMFS_PATH_MAX];
    assert(cpmfs_build_path(full, ".", "ALPHA.BIN") && strcmp(full, "ALPHA.BIN") == 0);
    assert(cpmfs_build_path(full, "/", "ALPHA.BIN") && strcmp(full, "/ALPHA.BIN") == 0);
    assert(cpmfs_build_path(full, "/CPM", "ALPHA.BIN") && strcmp(full, "/CPM/ALPHA.BIN") == 0);

    assert(cpmfs_mount(0, "/D1/", false));
    assert(cpmfs_mount(1, "/D2", true));
    assert(!cpmfs_mount(CPMFS_MAX_DRIVES, "/D3", false));
    assert(cpmfs_login_vector() == 0x03);
    assert(cpmfs_ro_vector() == 0x02);
    assert(strcmp(cpmfs_get_drive(0)->root, "/D1") == 0);
    assert(cpmfs_set_ro(0, true));
    assert(cpmfs_ro_vector() == 0x03);
    cpmfs_reset_ro_all();
    assert(cpmfs_ro_vector() == 0x00);
    cpmfs_unmount(1);
    assert(cpmfs_login_vector() == 0x01);
    assert(cpmfs_get_drive(1) == NULL);
}

static void test_multiroot_isolation(void)
{
    reset_fs();
    add_vfile("/D1", "SAME.TXT", 10, 0x11, 256, 0, 0, 0);
    add_vfile("/D10", "SAME.TXT", 11, 0x33, 128, 0, 0, 0);
    add_vfile("/D2", "SAME.TXT", 12, 0x22, 128, 0, 0, 0);

    assert(cpmfs_mount(0, "/D1", false));
    assert(cpmfs_mount(1, "/D2", false));
    assert(cpmfs_mount(2, "/D10", false));

    fcb_t f0 = make_fcb("SAME.TXT");
    fcb_t f1 = make_fcb("SAME.TXT");
    fcb_t f2 = make_fcb("SAME.TXT");
    uint8_t buf[RECSIZ];
    FRESULT fr = FR_OK;

    assert(cpmfs_open(cpmfs_get_drive(0)->root, &cpmfs_geom_4k, &f0, false, false, &fr) == CPMFS_OK);
    memset(buf, 0xA5, sizeof buf);
    assert(cpmfs_write(cpmfs_get_drive(0)->root, &cpmfs_geom_4k, &f0, false, buf, &fr) == CPMFS_OK);

    /* Reading same filename in /D2 and /D10 must not hit /D1 cache */
    assert(cpmfs_read(cpmfs_get_drive(1)->root, &cpmfs_geom_4k, &f1, false, buf, &fr) == CPMFS_OK);
    assert(buf[0] == 0x22);

    assert(cpmfs_read(cpmfs_get_drive(2)->root, &cpmfs_geom_4k, &f2, false, buf, &fr) == CPMFS_OK);
    assert(buf[0] == 0x33);

    /* Root prefix check: /D10 is cached now, so cpmfs_sync("/D1") must not sync /D10 */
    unsigned before = syncs;
    assert(cpmfs_sync("/D1") == FR_OK && syncs == before);
    assert(cpmfs_sync("/D10") == FR_OK && syncs == before + 1);

    /* Re-reading record 0 of /D1/SAME.TXT must return the updated 0xA5 byte */
    f0 = make_fcb("SAME.TXT");
    assert(cpmfs_read(cpmfs_get_drive(0)->root, &cpmfs_geom_4k, &f0, true, buf, &fr) == CPMFS_OK);
    assert(buf[0] == 0xA5);
}

static void test_cluster_guard_with_diskimg(void)
{
    reset_fs();
    add_vfile("/ROMWBW", "HD0.IMG", 42, 0xE5, 1024u * DISKIMG_BLOCK_SIZE, 0, 0, 0);
    add_vfile("/ROMWBW", "SAFE.TXT", 43, 0x5A, 128, 0, 0, 0);

    assert(diskimg_mount(0, "/ROMWBW/HD0.IMG", 0));
    cpmfs_set_cluster_guard(diskimg_is_cluster_mounted);

    fcb_t f = make_fcb("HD0.IMG");
    uint8_t buf[RECSIZ] = { 0 };
    FRESULT fr = FR_OK;

    assert(cpmfs_open("/ROMWBW", &cpmfs_geom_4k, &f, false, false, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(cpmfs_read("/ROMWBW", &cpmfs_geom_4k, &f, false, buf, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(cpmfs_write("/ROMWBW", &cpmfs_geom_4k, &f, false, buf, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(cpmfs_delete("/ROMWBW", &f, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(cpmfs_set_attrib("/ROMWBW", &f, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(cpmfs_truncate("/ROMWBW", &cpmfs_geom_4k, &f, &fr) == CPMFS_ERROR && fr == FR_DENIED);

    /* Rename rejected when mounted image is source OR target */
    fcb_t ren_src = make_fcb("HD0.IMG");
    fcb_setname(ren_src.al + 1, "OTHER.IMG");
    assert(cpmfs_rename("/ROMWBW", &ren_src, &fr) == CPMFS_ERROR && fr == FR_DENIED);

    fcb_t ren_dst = make_fcb("SAFE.TXT");
    fcb_setname(ren_dst.al + 1, "HD0.IMG");
    assert(cpmfs_rename("/ROMWBW", &ren_dst, &fr) == CPMFS_ERROR && fr == FR_DENIED);

    /* Unmounted file on same directory succeeds */
    fcb_t safe = make_fcb("SAFE.TXT");
    assert(cpmfs_read("/ROMWBW", &cpmfs_geom_4k, &safe, false, buf, &fr) == CPMFS_OK);
    assert(buf[0] == 0x5A);

    /* Unmounting diskimg slot 0 restores cpmfs access */
    assert(diskimg_unmount(0) == FR_OK);
    f = make_fcb("HD0.IMG");
    assert(cpmfs_open("/ROMWBW", &cpmfs_geom_4k, &f, false, false, &fr) == CPMFS_OK && fr == FR_OK);
    assert(cpmfs_close("/ROMWBW", &f, &fr) == CPMFS_OK);
}

static void test_geom_alv_and_cpm3_helpers(void)
{
    reset_fs();
    WORD fdate = (WORD)(((2026 - 1980) << 9) | (12 << 5) | 5);
    WORD ftime = (WORD)((21 << 11) | (15 << 5));
    add_vfile("/WORK", "DATA.BIN", 50, 0x3C, 4 * RECSIZ, 0, fdate, ftime);
    add_vfile("/WORK", "BIG.BIN", 51, 0x7E, 9000, 0, 0, 0);

    uint8_t alv[512];
    /* 2K: dir=16 + ceil(512/2048)=1 + ceil(9000/2048)=5 -> 22 bits set (0xff, 0xff, 0xfc, 0x00) */
    assert(cpmfs_alloc_vector("/WORK", &cpmfs_geom_2k, alv, 512) == FR_OK);
    assert(alv[0] == 0xff && alv[1] == 0xff && alv[2] == 0xfc && alv[3] == 0x00);

    /* 4K: dir=8 + 1 + 3 -> 12 bits set (0xff, 0xf0, 0x00) */
    assert(cpmfs_alloc_vector("/WORK", &cpmfs_geom_4k, alv, 256) == FR_OK);
    assert(alv[0] == 0xff && alv[1] == 0xf0 && alv[2] == 0x00);

    /* 8K: dir=4 + 1 + 2 -> 7 bits set (0xfe, 0x00) */
    assert(cpmfs_alloc_vector("/WORK", &cpmfs_geom_8k, alv, 128) == FR_OK);
    assert(alv[0] == 0xfe && alv[1] == 0x00);
    assert(cpmfs_alloc_vector("/WORK", &cpmfs_geom_4k, alv, 100) == FR_INVALID_PARAMETER);

    /* Free space: logical cap vs tight physical SD free space */
    uint32_t free_recs = 0;
    assert(cpmfs_free_space("/WORK", &cpmfs_geom_4k, &free_recs) == FR_OK);
    assert(free_recs == (uint32_t)(2048 - 12) * 32u);

    mock_fre_clust = 2; /* 2 clusters * 64 sect/clust * 4 rec/sect = 512 records */
    assert(cpmfs_free_space("/WORK", &cpmfs_geom_4k, &free_recs) == FR_OK);
    assert(free_recs == 512u);

    /* CP/M 3 BDOS 99 truncate */
    fcb_t f = make_fcb("DATA.BIN");
    FRESULT fr = FR_OK;
    f.r0 = 2;
    assert(cpmfs_truncate("/WORK", &cpmfs_geom_4k, &f, &fr) == CPMFS_OK);
    assert(find_vfile("/WORK/DATA.BIN")->size == 2 * RECSIZ);
    assert(f.cr == 2);

    /* Truncate at exact EOF succeeds */
    assert(cpmfs_truncate("/WORK", &cpmfs_geom_4k, &f, &fr) == CPMFS_OK);

    /* Truncate past EOF fails */
    f.r0 = 3;
    assert(cpmfs_truncate("/WORK", &cpmfs_geom_4k, &f, &fr) == CPMFS_ERROR && fr == FR_OK);

    /* Truncate out of 8 MiB range */
    f.r2 = 1;
    f.r0 = 0;
    assert(cpmfs_truncate("/WORK", &cpmfs_geom_4k, &f, &fr) == CPMFS_RECORD_RANGE);

    /* CP/M 3 BDOS 102 file date/time (exact & wildcard) */
    cpm_stamp_t acc, upd;
    fcb_t dt_exact = make_fcb("DATA.BIN");
    assert(cpmfs_file_datetime("/WORK", &dt_exact, &acc, &upd, &fr) == CPMFS_OK);
    assert(acc.days == 0 && acc.hour == 0 && acc.min == 0);
    assert(upd.days == fcb_cpm_days(2026, 12, 5) && upd.hour == 0x21 && upd.min == 0x15);

    fcb_t dt_wild = make_fcb("DA?A.BIN");
    assert(cpmfs_file_datetime("/WORK", &dt_wild, &acc, &upd, &fr) == CPMFS_OK);
    assert(upd.days == fcb_cpm_days(2026, 12, 5));

    fcb_t dt_miss = make_fcb("NONE.BIN");
    assert(cpmfs_file_datetime("/WORK", &dt_miss, &acc, &upd, &fr) == CPMFS_ERROR && fr == FR_NO_FILE);
}

int main(void)
{
    test_timestamps();
    test_paths_and_mounts();
    test_multiroot_isolation();
    test_cluster_guard_with_diskimg();
    test_geom_alv_and_cpm3_helpers();
    return 0;
}
