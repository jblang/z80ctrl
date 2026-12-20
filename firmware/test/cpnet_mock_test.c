#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cpmfs.h"
#include "emulation_config.h"
#include "cpnet.h"
#include "fcb.h"
#include "ff.h"
#include "memory.h"
#include "rtc.h"

#include "export_bdos.h"

#define MAX_VFILES 24

typedef struct {
    char dir[48];
    char name[16];
    uint32_t size;
    uint32_t cap;
    uint8_t* data;
    BYTE attr;
    DWORD sclust;
    unsigned closes;
    bool fail_sync;
    bool present;
} mock_file_t;

static mock_file_t vfiles[MAX_VFILES];
static const char longest_dir[] = "/12345678/12345678/12345678/12345678/AB";
static const char* valid_dirs[] = { "/", "/D1", "/D2", "/D1/SUB", longest_dir };
static char mock_cwd[48];
static FATFS mock_fs;
static DWORD next_sclust = 10;
static unsigned syncs;
static unsigned stats;
static const char* last_message_format;
static char last_puts[128];
static uint8_t dma_guest[0x10000];

bool diskimg_has_file(const FIL* file) { (void)file; return false; }

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof dma_guest);
    memcpy(buf, dma_guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof dma_guest);
    memcpy(dma_guest + addr, buf, len);
}

int printf_P(const char* format, ...)
{
    if (strcmp(format, "%s\n") == 0) {
        va_list args;
        va_start(args, format);
        snprintf(last_puts, sizeof last_puts, "%s\n", va_arg(args, const char*));
        va_end(args);
        last_message_format = last_puts;
        return 0;
    }
    last_message_format = format;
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

#if FEAT_RTC
static unsigned clock_sets;
void rtc_set(const rtc_time_t* time) { (void)time; clock_sets++; }
void rtc_get(rtc_time_t* date)
{
    *date = (rtc_time_t){
        .year = 0x26, .month = 0x12, .day = 0x05,
        .hour = 0x21, .minute = 0x34, .second = 0x56, .weekday = 0x07,
    };
}
#endif

static void split_vpath(const char* path, char out_dir[48], char out_name[16])
{
    const char* slash = strrchr(path, '/');
    assert(strlen(slash ? slash + 1 : path) < 16);
    if (slash == NULL) {
        strcpy(out_dir, ".");
        strcpy(out_name, path);
    } else if (slash == path) {
        strcpy(out_dir, "/");
        strcpy(out_name, slash + 1);
    } else {
        size_t dlen = (size_t)(slash - path);
        assert(dlen < 48);
        memcpy(out_dir, path, dlen);
        out_dir[dlen] = '\0';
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

static void add_vfile(const char* dir, const char* name, uint8_t fill, uint32_t size, BYTE attr)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (!vfiles[i].present) {
            free(vfiles[i].data);
            vfiles[i] = (mock_file_t){ 0 };
            strcpy(vfiles[i].dir, dir);
            strcpy(vfiles[i].name, name);
            vfiles[i].sclust = next_sclust++;
            vfiles[i].size = size;
            vfiles[i].cap = size ? size : 256u;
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

static void reset_env(void)
{
    cpnet_unmount_all();
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_file_t){ 0 };
    }
    strcpy(mock_cwd, "/D1");
    mock_fs = (FATFS){ .fs_type = FS_FAT32, .id = mock_fs.id + 1, .cdir = 0, .csize = 64 };
    next_sclust = 10;
    syncs = 0;
    stats = 0;
}

FRESULT f_getcwd(TCHAR* buff, UINT len)
{
    size_t n = strlen(mock_cwd) + 1;
    if (n > len)
        return FR_INVALID_PARAMETER;
    memcpy(buff, mock_cwd, n);
    return FR_OK;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    mock_file_t* mf = find_vfile(path);
    if (mode & FA_CREATE_NEW) {
        if (mf)
            return FR_EXIST;
        char d[48], n[16];
        split_vpath(path, d, n);
        add_vfile(d, n, 0, 0, 0);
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
    mock_file_t* mf = file_from_fil(fp);
    if (mf->fail_sync)
        return FR_DISK_ERR;
    mf->closes++;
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
    if (file_from_fil(fp)->fail_sync)
        return FR_DISK_ERR;
    syncs++;
    return FR_OK;
}

FRESULT f_truncate(FIL* fp)
{
    mock_file_t* mf = file_from_fil(fp);
    mf->size = fp->obj.objsize = (uint32_t)fp->fptr;
    return FR_OK;
}

FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    if (strcmp(path, ".") == 0)
        path = mock_cwd;
    memset(dp, 0, sizeof *dp);
    dp->obj.fs = &mock_fs;
    dp->obj.id = mock_fs.id;
    for (unsigned i = 0; i < sizeof valid_dirs / sizeof valid_dirs[0]; i++) {
        if (strcasecmp(path, valid_dirs[i]) == 0) {
            dp->obj.sclust = i + 1;
            return FR_OK;
        }
    }
    mock_file_t* mf = find_vfile(path);
    if (mf && (mf->attr & AM_DIR)) {
        dp->obj.sclust = mf->sclust;
        return FR_OK;
    }
    return FR_NO_PATH;
}

FRESULT f_closedir(DIR* dp)
{
    (void)dp;
    return FR_OK;
}

FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    char path[CPMFS_PATH_MAX];
    const char* target = NULL;
    if (dp->obj.sclust <= sizeof valid_dirs / sizeof valid_dirs[0]) {
        target = valid_dirs[dp->obj.sclust - 1];
    } else {
        for (unsigned i = 0; i < MAX_VFILES; i++) {
            const mock_file_t* parent = &vfiles[i];
            if (parent->present && parent->sclust == dp->obj.sclust) {
                strcpy(path, parent->dir);
                if (strcmp(path, "/"))
                    strcat(path, "/");
                strcat(path, parent->name);
                target = path;
                break;
            }
        }
    }
    assert(target);
    while (dp->dptr < MAX_VFILES) {
        const mock_file_t* mf = &vfiles[dp->dptr++];
        if (mf->present && strcasecmp(mf->dir, target) == 0) {
            memset(fno, 0, sizeof *fno);
            strcpy(fno->fname, mf->name);
            fno->fsize = mf->size;
            fno->fattrib = mf->attr;
            return FR_OK;
        }
    }
    fno->fname[0] = '\0';
    return FR_OK;
}

FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    stats++;
    for (unsigned i = 0; i < sizeof valid_dirs / sizeof valid_dirs[0]; i++) {
        if (strcasecmp(path, valid_dirs[i]) == 0) {
            if (fno) {
                memset(fno, 0, sizeof *fno);
                fno->fattrib = AM_DIR;
            }
            return FR_OK;
        }
    }
    mock_file_t* mf = find_vfile(path);
    if (!mf)
        return FR_NO_FILE;
    if (fno) {
        memset(fno, 0, sizeof *fno);
        strcpy(fno->fname, mf->name);
        fno->fsize = mf->size;
        fno->fattrib = mf->attr;
    }
    return FR_OK;
}

FRESULT f_mkdir(const TCHAR* path)
{
    if (f_stat(path, NULL) == FR_OK)
        return FR_EXIST;
    char dir[48], name[16];
    split_vpath(path, dir, name);
    add_vfile(dir, name, 0, 0, AM_DIR);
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

static fcb_t make_fcb(uint8_t dr, const char* name)
{
    fcb_t fcb;
    memset(&fcb, 0, sizeof fcb);
    fcb.dr = dr;
    fcb_setname(fcb.fn, name);
    return fcb;
}

static void test_session_and_meta(void)
{
    reset_env();

    /* Relative/cwd/validation checks for cpnet_mount */
    assert(cpnet_mount(0, ".", false));
    assert(strcmp(cpnet_drive_root(0), "/D1") == 0);
    assert(cpnet_mount(1, "SUB", false));
    assert(strcmp(cpnet_drive_root(1), "/D1/SUB") == 0);
    assert(cpnet_mount(1, "/D2", false));
    add_vfile("/D1", "NOTADIR.TXT", 0x11, 10, 0);
    assert(!cpnet_mount(2, "/D1/NOTADIR.TXT", false));
    assert(strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(2, "/MISSING", false));
    assert(!strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(CPNET_MAX_DRIVES, "/D1", false));

    assert(export_call(BDOS_PROBE, 0, 0, 0).ret == BDOS_REVISION);
    assert(export_call(DRV_SET, 0, 1, 0).ret == 0);
    assert(export_call(DRV_SET, 0, 2, 0).ret == 0x04ff);
    assert(export_call(DRV_LOGINVEC, 0, 0, 0).ret == 3);
    assert(cpnet_mount(1, "/D2", true));
    assert(export_call(DRV_ROVEC, 0, 0, 1).ret == 3);
    assert(cpnet_mount(1, "/D2", false));
    assert(export_call(DRV_ROVEC, 0, 0, 1).ret == 1);
    assert(cpnet_mount(7, "/D2", true));
    assert(export_call(DRV_ROVEC, 0, 0, 0).ret == 0x80);
    cpnet_unmount(7);
    assert(export_call(DRV_ROVEC, 0, 0, 0).ret == 0);
    assert(export_call(S_GETTIME, 0, 0, 0).ret == 0);
#if FEAT_RTC
    uint8_t clock[] = { 0xcf, 0x45, 0x21, 0x34, 0x56 };
#else
    uint8_t clock[5] = { 0 };
#endif
    assert(!memcmp(dma_guest + EXPORT_DMA, clock, sizeof clock));
#if FEAT_RTC
    assert(export_call(BDOS_CLOCK_READ, 0, EXPORT_DMA, 0).ret == 1);
    assert(export_call(BDOS_CLOCK_WRITE, 0, EXPORT_DMA, 0).ret == (FEAT_BDOS_FAT_CLOCK_SET ? 1 : CPMFS_ERROR));
    assert(clock_sets == FEAT_BDOS_FAT_CLOCK_SET);
#endif
}

static void test_export_paths(void)
{
    reset_env();
    assert(cpnet_mount(0, ".//SUB/.././SUB//", true));
    assert(strcmp(cpnet_drive_root(0), "/D1/SUB") == 0);
    assert(cpnet_mount(1, "../../../D2", false));
    assert(strcmp(cpnet_drive_root(1), "/D2") == 0);

    /* Exactly 39 path bytes fit, including separators. The next byte must fail
     * before stat or replacement of the existing read-only export. */
    _Static_assert(sizeof longest_dir == CPNET_ROOT_MAX, "exercise the full path buffer");
    assert(cpnet_mount(0, longest_dir, true));
    unsigned before = stats;
    assert(!cpnet_mount(0, "/12345678/12345678/12345678/12345678/ABC", false));
    assert(stats == before);
    assert(strcmp(cpnet_drive_root(0), longest_dir) == 0 && cpnet_readonly_drives() == 1);
}

static void test_files(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false) && cpnet_mount(1, "/D2", true));
    fcb_t fcb = make_fcb(1, "SHARED.BIN");
    assert(export_file(F_MAKE, 15, &fcb) == 0);
    memset(dma_guest + EXPORT_DMA, 0xa5, RECSIZ);
    for (int record = 0; record < 130; record++)
        assert(export_file(F_WRITE, 0, &fcb) == 0);
    mock_file_t* file = find_vfile("/D1/SHARED.BIN");
    assert(file && file->size == 130 * RECSIZ);
    file->fail_sync = true;
    assert(export_call(F_FLUSH, 0, 0, 0).ret == 0x01ff);
    assert(export_call(DRV_RESET, 0, 1, 0).ret == 0x01ff);
    assert(!cpnet_mount(0, "/D2", false));
    cpnet_unmount(0);
    assert(cpnet_drive_root(0) && !strcmp(cpnet_drive_root(0), "/D1"));
    file->fail_sync = false;
    assert(export_call(F_FLUSH, 0, 0, 0).ret == 0);
    assert(export_file(F_CLOSE, 1, &fcb) == 0);
    fcb = make_fcb(1, "SHARED.BIN");
    assert(export_file(F_OPEN, 0, &fcb) == 0);
    assert(export_file(F_SIZE, 0, &fcb) == 0 && fcb.r0 == 130);
    fcb_setrand(&fcb, 129);
    memset(dma_guest + EXPORT_DMA, 0, RECSIZ);
    assert(export_file(F_READRAND, 0, &fcb) == 0 && dma_guest[EXPORT_DMA + 127] == 0xa5);
    fcb_setrand(&fcb, 1);
    assert(export_file(F_TRUNC, 0, &fcb) == (FEAT_CPNET_FAT_CPM3 ? 0 : CPMFS_ERROR));
    assert(file->size == (FEAT_CPNET_FAT_CPM3 ? RECSIZ : 130 * RECSIZ));
    fcb.dr = 2;
    assert(export_file(F_MAKE, 15, &fcb) == 0x02ff && !find_vfile("/D2/SHARED.BIN"));
    assert(export_file(F_DELETE, 0, &fcb) == 0x02ff);
    fcb.dr = 1;
    assert(export_file(F_DELETE, 0, &fcb) == 0);
    assert(export_file(F_OPEN, 0, &fcb) == 0xff);
    cpnet_unmount_all();
}

static void test_cpm3_exports(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false));
    assert(export_call(F_DIRLBL, 0, 0, 0).ret == FEAT_CPNET_FAT_CPM3);
    assert(export_call(F_DIRLBL, 0, 1, 0).ret == 0x04ff);
    add_vfile("/D1", "ODD.BIN", 0x42, RECSIZ + 1, 0);
    add_vfile("/D1", "OTHER.BIN", 0x41, RECSIZ, 0);

    fcb_t file = make_fcb(1, "ODD.BIN");
    file.cr = 0xff;
    assert(export_file(F_OPEN, 0, &file) == 0 && file.cr == (FEAT_CPNET_FAT_CPM3 ? 1 : 0));
    assert(export_file(F_CLOSE, 0, &file) == 0);
    file.fn[5] |= 0x80; /* Request an exact length and a FAT system attribute together. */
    file.fn[9] |= 0x80;
    file.cr = 2;
    assert(export_file(F_ATTRIB, 0, &file) == (FEAT_CPNET_FAT_CPM3 ? 0 : CPMFS_ERROR));
    mock_file_t* saved = find_vfile("/D1/ODD.BIN");
    assert(saved->size == RECSIZ + (FEAT_CPNET_FAT_CPM3 ? 2 : 1));
    assert(!!(saved->attr & AM_SYS) == FEAT_CPNET_FAT_CPM3);

    fcb_t scan = { .dr = '?' };
    mem_write(EXPORT_FCB, &scan, sizeof scan);
    bdos_mailbox_t mb = export_call(F_SFIRST, 0, EXPORT_FCB, 0);
    assert(mb.ret == 0 && mb.count == sizeof(dir_t));
    assert(dma_guest[EXPORT_DMA + offsetof(dir_t, s1)] == (FEAT_CPNET_FAT_CPM3 ? 2 : 0));
    scan.dr = 0xbf;
    mem_write(EXPORT_FCB, &scan, sizeof scan);
    mb = export_call(F_SFIRST, 0, EXPORT_FCB, 0);
    assert(mb.ret == (FEAT_CPNET_FAT_CPM3 ? 0 : 0x09ff) && mb.count == (FEAT_CPNET_FAT_CPM3 ? RECSIZ : 0));
    if (FEAT_CPNET_FAT_CPM3)
        assert(dma_guest[EXPORT_DMA] == 0x20);
    mb = export_call(F_SNEXT, 0, EXPORT_FCB, 0);
    assert(mb.ret == (FEAT_CPNET_FAT_CPM3 ? 1 : CPMFS_ERROR) && mb.count == 0);
}

int main(void)
{
    test_session_and_meta();
    test_export_paths();
    test_files();
    test_cpm3_exports();
    return 0;
}

FRESULT f_utime(const TCHAR* path, const FILINFO* info) { return FR_DENIED; }
