#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "bdos/bdos.h"
#include "simh/image.h"
#include "ff.h"
#include "memory.h"
#include "fat/internal.h"

enum {
    PATH1_BUF = 0x1000,
    PATH2_BUF = 0x1100,
    STAT_BUF  = 0x1200,
    IO_BUF    = 0x2000,
};

static uint8_t guest[0x10000];
static char mock_cwd[128] = "/";
static unsigned bdos_cache_closes;
static unsigned bdos_invalidations;
static FRESULT bdos_close_result;
static FRESULT file_close_result;
static FRESULT dir_close_result;
static unsigned close_calls;
static unsigned dir_close_calls;
static UINT write_limit;
static uint32_t write_budget;
static FRESULT write_result;
static DWORD mounted_cluster;
static FATFS mock_fs = { .csize = 8 }; /* 4 KiB clusters */
static DWORD mock_free_clusters = 1024;

typedef struct {
    char path[128];
    uint8_t* data;
    uint32_t size;
    uint16_t fdate;
    uint16_t ftime;
    uint8_t attr;
    bool present;
} vnode_t;

#define MAX_VNODES 24
static vnode_t vnodes[MAX_VNODES];

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(buf, guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(guest + addr, buf, len);
}

#if FEAT_DISK_IMAGES
bool simh_image_has_file(const FIL* file)
{
    return mounted_cluster && file->obj.sclust == mounted_cluster;
}
#endif

FRESULT bdos_close_file(const FIL* file, bool writers_only)
{
    (void)file;
    (void)writers_only;
    return FR_OK;
}

FRESULT bdos_close_all(bool force_search_close)
{
    bdos_cache_closes++;
    if (bdos_close_result == FR_OK || force_search_close)
        bdos_invalidations++;
    return bdos_close_result;
}

void bdos_invalidate_search(void)
{
    bdos_invalidations++;
}

int printf_P(const char* fmt, ...) { (void)fmt; return 0; }
void fdev_setup_stream(FILE* s, int (*p)(char, FILE*), int (*g)(FILE*), int m)
{
    (void)s; (void)p; (void)g; (void)m;
}
void fdev_set_udata(FILE* s, void* d) { (void)s; (void)d; }
void* fdev_get_udata(FILE* s) { (void)s; return NULL; }

static void resolve_vpath(const char* in, char out[128])
{
    if (in == NULL || in[0] == '\0' || strcmp(in, ".") == 0) {
        strcpy(out, mock_cwd);
        return;
    }
    if (in[0] == '/') {
        strcpy(out, in);
    } else if (strcmp(mock_cwd, "/") == 0) {
        snprintf(out, 128, "/%s", in);
    } else {
        snprintf(out, 128, "%s/%s", mock_cwd, in);
    }
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/')
        out[--len] = '\0';
}

static vnode_t* find_vnode(const char* raw_path)
{
    char full[128];
    resolve_vpath(raw_path, full);
    for (unsigned i = 0; i < MAX_VNODES; i++) {
        if (vnodes[i].present && strcasecmp(vnodes[i].path, full) == 0)
            return &vnodes[i];
    }
    return NULL;
}

static vnode_t* alloc_vnode(const char* raw_path, uint8_t attr)
{
    char full[128];
    resolve_vpath(raw_path, full);
    for (unsigned i = 0; i < MAX_VNODES; i++) {
        if (!vnodes[i].present) {
            memset(&vnodes[i], 0, sizeof vnodes[i]);
            strcpy(vnodes[i].path, full);
            vnodes[i].attr = attr;
            vnodes[i].fdate = ((2026 - 1980) << 9) | (12 << 5) | 6;
            vnodes[i].ftime = (9 << 11) | (30 << 5) | 10;
            vnodes[i].present = true;
            return &vnodes[i];
        }
    }
    assert(0);
    return NULL;
}

static void reset_fs(void)
{
    fat_close_all();
    for (unsigned i = 0; i < MAX_VNODES; i++) {
        free(vnodes[i].data);
        vnodes[i] = (vnode_t){ 0 };
    }
    memset(guest, 0, sizeof guest);
    strcpy(mock_cwd, "/");
    bdos_cache_closes = 0;
    bdos_invalidations = 0;
    bdos_close_result = FR_OK;
    file_close_result = dir_close_result = FR_OK;
    close_calls = dir_close_calls = 0;
    write_limit = (UINT)-1;
    write_budget = UINT32_MAX;
    write_result = FR_OK;
    mounted_cluster = 0;
    mock_free_clusters = 1024;
}

static vnode_t* vnode_from_fil(FIL* fp)
{
    assert(fp->obj.sclust >= 1 && fp->obj.sclust <= MAX_VNODES);
    vnode_t* vn = &vnodes[fp->obj.sclust - 1];
    assert(vn->present && !(vn->attr & AM_DIR));
    return vn;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    vnode_t* vn = find_vnode(path);
    if (vn && (vn->attr & AM_DIR))
        return (mode & (FA_CREATE_ALWAYS | FA_OPEN_ALWAYS | FA_CREATE_NEW)) ? FR_DENIED : FR_NO_FILE;

    if (mode & (FA_CREATE_ALWAYS | FA_OPEN_ALWAYS | FA_CREATE_NEW)) {
        if (!vn) {
            vn = alloc_vnode(path, AM_ARC);
        } else if (vn->attr & AM_RDO) {
            return FR_DENIED;
        } else if (mode & FA_CREATE_NEW) {
            return FR_EXIST;
        } else if (mode & FA_CREATE_ALWAYS) {
            free(vn->data);
            vn->data = NULL;
            vn->size = 0;
        }
    } else {
        if (!vn)
            return FR_NO_FILE;
        if ((mode & FA_WRITE) && (vn->attr & AM_RDO))
            return FR_DENIED;
    }

    memset(fp, 0, sizeof *fp);
    static FATFS mock_fs;
    fp->obj.fs = &mock_fs;
    fp->obj.sclust = (DWORD)((vn - vnodes) + 1);
    fp->obj.objsize = vn->size;
    fp->flag = mode;
    fp->fptr = (mode & FA_OPEN_APPEND) == FA_OPEN_APPEND ? vn->size : 0;
    return FR_OK;
}

FRESULT f_close(FIL* fp)
{
    vnode_from_fil(fp);
    fp->obj.sclust = 0;
    close_calls++;
    return file_close_result;
}

FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    vnode_t* vn = vnode_from_fil(fp);
    if (!(fp->flag & FA_READ))
        return FR_DENIED;
    uint32_t rem = fp->fptr < vn->size ? vn->size - (uint32_t)fp->fptr : 0;
    *br = btr < rem ? btr : (UINT)rem;
    if (*br > 0) {
        memcpy(buff, vn->data + fp->fptr, *br);
        fp->fptr += *br;
    }
    return FR_OK;
}

FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw)
{
    vnode_t* vn = vnode_from_fil(fp);
    if (!(fp->flag & FA_WRITE))
        return FR_DENIED;
    if (btw > write_limit)
        btw = write_limit;
    if (btw > write_budget)
        btw = (UINT)write_budget;
    write_budget -= btw;
    uint32_t end = (uint32_t)fp->fptr + btw;
    if (end > vn->size) {
        uint8_t* grown = realloc(vn->data, end ? end : 1);
        assert(grown != NULL);
        if (fp->fptr > vn->size)
            memset(grown + vn->size, 0, (size_t)(fp->fptr - vn->size));
        vn->data = grown;
        vn->size = end;
        fp->obj.objsize = end;
    }
    if (btw > 0)
        memcpy(vn->data + fp->fptr, buff, btw);
    fp->fptr = end;
    *bw = btw;
    return write_result;
}

FRESULT f_lseek(FIL* fp, FSIZE_t ofs)
{
    vnode_t* vn = vnode_from_fil(fp);
    if (ofs > vn->size && !(fp->flag & FA_WRITE))
        ofs = vn->size;
    if (ofs > vn->size) {
        uint8_t* grown = realloc(vn->data, (size_t)ofs);
        assert(grown != NULL);
        memset(grown + vn->size, 0, (size_t)(ofs - vn->size));
        vn->data = grown;
        vn->size = (uint32_t)ofs;
        fp->obj.objsize = ofs;
    }
    fp->fptr = ofs;
    return FR_OK;
}

FRESULT f_truncate(FIL* fp)
{
    vnode_t* vn = vnode_from_fil(fp);
    if (!(fp->flag & FA_WRITE))
        return FR_DENIED;
    vn->size = (uint32_t)fp->fptr;
    fp->obj.objsize = vn->size;
    return FR_OK;
}

FRESULT f_sync(FIL* fp)
{
    vnode_from_fil(fp);
    return FR_OK;
}

static void fill_fno(const vnode_t* vn, FILINFO* fno)
{
    memset(fno, 0, sizeof *fno);
    fno->fsize = vn->size;
    fno->fdate = vn->fdate;
    fno->ftime = vn->ftime;
    fno->fattrib = vn->attr;
    const char* slash = strrchr(vn->path, '/');
    const char* base = slash ? slash + 1 : vn->path;
    strncpy(fno->fname, base, sizeof fno->fname - 1);
}

FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    vnode_t* vn = find_vnode(path);
    if (!vn)
        return FR_NO_FILE;
    if (fno)
        fill_fno(vn, fno);
    return FR_OK;
}

FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    char full[128];
    resolve_vpath(path, full);
    if (strcmp(full, "/") != 0) {
        vnode_t* vn = find_vnode(full);
        if (!vn || !(vn->attr & AM_DIR))
            return FR_NO_PATH;
        dp->obj.sclust = (DWORD)((vn - vnodes) + 1);
    } else {
        dp->obj.sclust = 0;
    }
    dp->dptr = 0;
    return FR_OK;
}

FRESULT f_closedir(DIR* dp)
{
    dp->dptr = 0xFFFFFFFFUL;
    dir_close_calls++;
    return dir_close_result;
}

FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    const char* parent = dp->obj.sclust == 0 ? "/" : vnodes[dp->obj.sclust - 1].path;
    size_t plen = strlen(parent);
    while (dp->dptr < MAX_VNODES) {
        unsigned idx = (unsigned)dp->dptr++;
        if (!vnodes[idx].present)
            continue;
        const char* vp = vnodes[idx].path;
        if (strcmp(parent, "/") == 0) {
            if (vp[0] == '/' && vp[1] != '\0' && strchr(vp + 1, '/') == NULL) {
                fill_fno(&vnodes[idx], fno);
                return FR_OK;
            }
        } else if (strncasecmp(vp, parent, plen) == 0 && vp[plen] == '/' &&
                   strchr(vp + plen + 1, '/') == NULL) {
            fill_fno(&vnodes[idx], fno);
            return FR_OK;
        }
    }
    fno->fname[0] = '\0'; /* FatFs leaves the metadata untouched at EOF. */
    return FR_OK;
}

FRESULT f_mkdir(const TCHAR* path)
{
    if (find_vnode(path))
        return FR_EXIST;
    alloc_vnode(path, AM_DIR);
    return FR_OK;
}

FRESULT f_unlink(const TCHAR* path)
{
    vnode_t* vn = find_vnode(path);
    if (!vn)
        return FR_NO_FILE;
    if (vn->attr & AM_RDO)
        return FR_DENIED;
    free(vn->data);
    *vn = (vnode_t){ 0 };
    return FR_OK;
}

FRESULT f_rename(const TCHAR* path_old, const TCHAR* path_new)
{
    vnode_t* src = find_vnode(path_old);
    if (!src)
        return FR_NO_FILE;
    if (find_vnode(path_new))
        return FR_EXIST;
    resolve_vpath(path_new, src->path);
    return FR_OK;
}

FRESULT f_chdir(const TCHAR* path)
{
    char full[128];
    resolve_vpath(path, full);
    if (strcmp(full, "/") != 0) {
        vnode_t* vn = find_vnode(full);
        if (!vn || !(vn->attr & AM_DIR))
            return FR_NO_PATH;
    }
    strcpy(mock_cwd, full);
    return FR_OK;
}

FRESULT f_getcwd(TCHAR* buff, UINT len)
{
    size_t need = strlen(mock_cwd) + 1;
    if (need > len)
        return FR_NOT_ENOUGH_CORE;
    memcpy(buff, mock_cwd, need);
    return FR_OK;
}

FRESULT f_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    vnode_t* vn = find_vnode(path);
    if (!vn)
        return FR_NO_FILE;
    vn->attr = (uint8_t)((vn->attr & ~mask) | (attr & mask));
    return FR_OK;
}

FRESULT f_getfree(const TCHAR* path, DWORD* nclst, FATFS** fatfs)
{
    (void)path;
    *nclst = mock_free_clusters;
    *fatfs = &mock_fs;
    return FR_OK;
}

static void put_str(uint16_t addr, const char* s)
{
    memcpy(guest + addr, s, strlen(s) + 1);
}

static uint8_t exec_fat(uint8_t cmd, fat_mailbox_t* mb)
{
    mb->reserved = 0;
    if (!FEAT_NATIVE_FAT) {
        mb->status = FR_NOT_ENABLED;
        if (cmd == FAT_CMD_READ || cmd == FAT_CMD_WRITE)
            mb->buf2 = 0;
    } else if (cmd == FAT_CMD_CLOSE && mb->handle == 0xff) {
        fat_close_all();
        mb->status = FR_OK;
    } else if (cmd == FAT_CMD_CLOSE || cmd == FAT_CMD_READ || cmd == FAT_CMD_WRITE ||
               cmd == FAT_CMD_SEEK || cmd == FAT_CMD_TRUNC || cmd == FAT_CMD_SYNC) {
        mb->status = file_request(mb, cmd);
    } else if (cmd == FAT_CMD_READDIR || cmd == FAT_CMD_CLOSEDIR) {
        mb->status = directory_request(mb, cmd);
    } else {
        mb->status = path_request(mb, cmd);
    }
    return mb->status;
}

static void test_file_and_dir_ops(void)
{
    reset_fs();

    /* MKDIR, CHDIR, GETCWD */
    put_str(PATH1_BUF, "/WORK");
    fat_mailbox_t mb = { .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_MKDIR, &mb) == FR_OK);
    assert(exec_fat(FAT_CMD_CHDIR, &mb) == FR_OK);

    mb = (fat_mailbox_t){ .buf1 = IO_BUF, .buf2 = 32 };
    assert(exec_fat(FAT_CMD_GETCWD, &mb) == FR_OK);
    assert(mb.buf2 == 5 && strcmp((char*)(guest + IO_BUF), "/WORK") == 0);

    /* Create file, write 600 bytes (multi-chunk), seek, read, truncate, sync */
    put_str(PATH1_BUF, "TEST.BIN");
    mb = (fat_mailbox_t){ .flags = FA_CREATE_ALWAYS | FA_WRITE | FA_READ, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_OK);
    uint8_t h = mb.handle;
    assert(h == 0 && mb.ofs == 0);

    uint8_t pattern[600];
    for (unsigned i = 0; i < sizeof pattern; i++)
        pattern[i] = (uint8_t)((i * 7u) ^ 0x5Au);
    mem_write(IO_BUF, pattern, sizeof pattern);

    mb = (fat_mailbox_t){ .handle = h, .buf1 = IO_BUF, .buf2 = sizeof pattern };
    assert(exec_fat(FAT_CMD_WRITE, &mb) == FR_OK);
    assert(mb.buf2 == sizeof pattern && mb.ofs == sizeof pattern);

    mb = (fat_mailbox_t){ .handle = h, .ofs = 100 };
    assert(exec_fat(FAT_CMD_SEEK, &mb) == FR_OK && mb.ofs == 100);

    memset(guest + IO_BUF, 0, sizeof pattern);
    mb = (fat_mailbox_t){ .handle = h, .buf1 = IO_BUF, .buf2 = 500 };
    assert(exec_fat(FAT_CMD_READ, &mb) == FR_OK);
    assert(mb.buf2 == 500 && mb.ofs == 600);
    assert(memcmp(guest + IO_BUF, pattern + 100, 500) == 0);

    /* Truncate to 250 bytes, sync, and close */
    mb = (fat_mailbox_t){ .handle = h, .ofs = 250 };
    assert(exec_fat(FAT_CMD_SEEK, &mb) == FR_OK);
    mb = (fat_mailbox_t){ .handle = h };
    assert(exec_fat(FAT_CMD_TRUNC, &mb) == FR_OK && mb.ofs == 250);
    assert(exec_fat(FAT_CMD_SYNC, &mb) == FR_OK && mb.ofs == 250);
    assert(exec_fat(FAT_CMD_CLOSE, &mb) == FR_OK);
    assert(exec_fat(FAT_CMD_CLOSE, &mb) == FR_INVALID_OBJECT);

    /* STAT, CHMOD, RENAME, OPENDIR/READDIR/CLOSEDIR, UNLINK, GETFREE */
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF, .buf2 = STAT_BUF };
    assert(exec_fat(FAT_CMD_STAT, &mb) == FR_OK);
    assert(mb.ofs == 250 && mb.flags == AM_ARC);
    fat_stat_t st;
    mem_read(STAT_BUF, &st, sizeof st);
    assert(st.fsize == 250 && strcmp(st.fname, "TEST.BIN") == 0);

    /* CHMOD R/O blocks unlink until cleared */
    mb = (fat_mailbox_t){ .handle = AM_RDO, .flags = AM_RDO, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_CHMOD, &mb) == FR_OK);
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_UNLINK, &mb) == FR_DENIED);
    mb = (fat_mailbox_t){ .handle = 0, .flags = AM_RDO, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_CHMOD, &mb) == FR_OK);

    /* RENAME TEST.BIN -> RENAMED.BIN */
    put_str(PATH2_BUF, "RENAMED.BIN");
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF, .buf2 = PATH2_BUF };
    assert(exec_fat(FAT_CMD_RENAME, &mb) == FR_OK);

    /* Enumerate /WORK via OPENDIR/READDIR/CLOSEDIR */
    put_str(PATH1_BUF, "");
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPENDIR, &mb) == FR_OK);
    uint8_t dh = mb.handle;

    mb = (fat_mailbox_t){ .handle = dh, .buf1 = STAT_BUF };
    assert(exec_fat(FAT_CMD_READDIR, &mb) == FR_OK);
    mem_read(STAT_BUF, &st, sizeof st);
    assert(strcmp(st.fname, "RENAMED.BIN") == 0 && st.fsize == 250);

    assert(exec_fat(FAT_CMD_READDIR, &mb) == FR_OK);
    mem_read(STAT_BUF, &st, sizeof st);
    assert(st.fname[0] == '\0');
    assert(!st.fsize && !st.fdate && !st.ftime && !st.fattrib);
    assert(!mb.ofs && !mb.flags);

    mb = (fat_mailbox_t){ .handle = dh };
    assert(exec_fat(FAT_CMD_CLOSEDIR, &mb) == FR_OK);

    /* GETFREE: 1024 clusters * 8 sectors / 2 = 4096 KiB */
    mb = (fat_mailbox_t){ .buf1 = 0 };
    assert(exec_fat(FAT_CMD_GETFREE, &mb) == FR_OK);
    assert(mb.buf2 == 8 && mb.ofs == 4096UL);

    mb = (fat_mailbox_t){ .buf1 = PATH2_BUF };
    assert(exec_fat(FAT_CMD_UNLINK, &mb) == FR_OK);
    assert(exec_fat(FAT_CMD_STAT, &mb) == FR_NO_FILE);
}

static void test_guards_limits_and_wraps(void)
{
    reset_fs();

    vnode_t* img = alloc_vnode("/HD0.IMG", AM_ARC);
    img->size = 512;
    img->data = calloc(512, 1);
    mounted_cluster = (DWORD)((img - vnodes) + 1);

    /* Mounted image is rejected on OPEN (read, write, create_always), UNLINK, RENAME, CHMOD */
    put_str(PATH1_BUF, "/HD0.IMG");
    put_str(PATH2_BUF, "/OTHER.IMG");
    fat_mailbox_t mb = { .flags = FA_READ, .buf1 = PATH1_BUF };
#if FEAT_DISK_IMAGES
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_DENIED);
    mb = (fat_mailbox_t){ .flags = FA_CREATE_ALWAYS | FA_WRITE, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_DENIED);
    assert(img->size == 512); /* Not truncated! */
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_UNLINK, &mb) == FR_DENIED);
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF, .buf2 = PATH2_BUF };
    assert(exec_fat(FAT_CMD_RENAME, &mb) == FR_DENIED);
    mb = (fat_mailbox_t){ .handle = AM_RDO, .flags = AM_RDO, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_CHMOD, &mb) == FR_DENIED);

#else
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_OK && mb.ofs == 512);
    assert(exec_fat(FAT_CMD_CLOSE, &mb) == FR_OK);
#endif

    /* Open-handle locking + handle table limits (4 files, 2 dirs) + CLOSE 0xFF */
    alloc_vnode("/A.TXT", AM_ARC);
    put_str(PATH1_BUF, "/A.TXT");

    /* Multiple FA_READ opens succeed up to 4 handles */
    for (uint8_t i = 0; i < FAT_MAX_FILES; i++) {
        mb = (fat_mailbox_t){ .flags = FA_READ, .buf1 = PATH1_BUF };
        assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_OK && mb.handle == i);
    }
    mb = (fat_mailbox_t){ .flags = FA_READ, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_TOO_MANY_OPEN_FILES);

    /* Mutating open/unlink while open for read returns FR_LOCKED */
    mb = (fat_mailbox_t){ .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_UNLINK, &mb) == FR_LOCKED);

    /* CLOSE 0xFF closes all handles */
    mb = (fat_mailbox_t){ .handle = 0xFF };
    assert(exec_fat(FAT_CMD_CLOSE, &mb) == FR_OK);

    /* Open for write blocks concurrent FA_READ open too, and flushes BDOS cache */
    unsigned prev_closes = bdos_cache_closes;
    bdos_close_result = FR_DISK_ERR;
    mb = (fat_mailbox_t){ .flags = FA_READ | FA_WRITE | FA_CREATE_ALWAYS, .buf1 = PATH1_BUF };
    if (FEAT_CPM_FAT) {
        assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_DISK_ERR);
    } else {
        assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_OK);
        assert(exec_fat(FAT_CMD_CLOSE, &mb) == FR_OK);
    }
    assert(bdos_cache_closes == prev_closes + FEAT_CPM_FAT);
    assert(bdos_invalidations == 0);
    bdos_close_result = FR_OK;
    prev_closes = bdos_cache_closes;
    mb = (fat_mailbox_t){ .flags = FA_READ | FA_WRITE, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_OK && mb.handle == 0);
    assert(bdos_cache_closes == prev_closes + FEAT_CPM_FAT);

    mb = (fat_mailbox_t){ .flags = FA_READ, .buf1 = PATH1_BUF };
    assert(exec_fat(FAT_CMD_OPEN, &mb) == FR_LOCKED);

    /* 2 dir slots max */
    put_str(PATH2_BUF, "/");
    for (uint8_t i = 0; i < FAT_MAX_DIRS; i++) {
        mb = (fat_mailbox_t){ .buf1 = PATH2_BUF };
        assert(exec_fat(FAT_CMD_OPENDIR, &mb) == FR_OK && mb.handle == i);
    }
    mb = (fat_mailbox_t){ .buf1 = PATH2_BUF };
    assert(exec_fat(FAT_CMD_OPENDIR, &mb) == FR_TOO_MANY_OPEN_FILES);

    /* 64K wraparound checks */
    mb = (fat_mailbox_t){ .handle = 0, .buf1 = 0xFFF0, .buf2 = 32 };
    assert(exec_fat(FAT_CMD_READ, &mb) == FR_INVALID_PARAMETER);
    mb = (fat_mailbox_t){ .handle = 0, .buf1 = 0xFFF0, .buf2 = 32 };
    assert(exec_fat(FAT_CMD_WRITE, &mb) == FR_INVALID_PARAMETER);
    mb = (fat_mailbox_t){ .handle = 0, .buf1 = 0xFFF0 };
    assert(exec_fat(FAT_CMD_READDIR, &mb) == FR_INVALID_PARAMETER);
    mb = (fat_mailbox_t){ .buf1 = 0xFFF0, .buf2 = 32 };
    assert(exec_fat(FAT_CMD_GETCWD, &mb) == FR_INVALID_PARAMETER);

    fat_close_all();
}

/** A disabled service reports failure without following guest pointers. */
static void test_disabled(void)
{
    reset_fs();
    static const uint8_t cmds[] = {
        FAT_CMD_OPEN, FAT_CMD_SEEK, FAT_CMD_TRUNC, FAT_CMD_SYNC, FAT_CMD_STAT,
        FAT_CMD_OPENDIR, FAT_CMD_CHMOD, FAT_CMD_GETFREE, FAT_CMD_MKDIR,
        FAT_CMD_UNLINK, FAT_CMD_RENAME, FAT_CMD_CHDIR, FAT_CMD_GETCWD,
        FAT_CMD_READ, FAT_CMD_WRITE, FAT_CMD_CLOSE, FAT_CMD_READDIR,
        FAT_CMD_CLOSEDIR,
    };
    for (size_t i = 0; i < sizeof cmds; i++) {
        uint8_t cmd = cmds[i];
        fat_mailbox_t mb;
        memset(&mb, 0xa5, sizeof mb);
        fat_mailbox_t expected = mb;
        expected.status = FR_NOT_ENABLED;
        expected.reserved = 0;
        if (cmd == FAT_CMD_READ || cmd == FAT_CMD_WRITE)
            expected.buf2 = 0;
        assert(exec_fat(cmd, &mb) == FR_NOT_ENABLED);
        assert(memcmp(&mb, &expected, sizeof mb) == 0);
    }
    uint8_t reply[7] = { 0xff, 0xff, 0xff };
    fat_control_execute(0x30, reply);
    assert(reply[0] == (0x80 | FR_NOT_ENABLED) && reply[1] == 0);
    fat_control_execute(0x40, reply);
    assert(reply[0] == FR_NOT_ENABLED && reply[1] == 0 && reply[2] == 0);
    fat_close_all();
}

static void test_control_transfers(void)
{
    reset_fs();
    fat_control_reset();
    put_str(PATH1_BUF, "/DIRECT.BIN");
    uint8_t data[7] = { PATH1_BUF & 255, PATH1_BUF >> 8, FA_READ | FA_WRITE | FA_CREATE_ALWAYS };
    fat_control_execute(0x30, data);
    assert(data[0] == 0);
    fat_control_execute(0x40, data);
    assert(data[0] == FR_INVALID_PARAMETER && data[1] == 0 && data[2] == 0);
    data[0] = IO_BUF & 255;
    data[1] = IO_BUF >> 8;
    fat_control_start(0x32);
    fat_control_set(0x32, data[0] | (uint16_t)data[1] << 8);
    data[0] = 3;
    data[1] = 0;
    fat_control_start(0x33);
    fat_control_set(0x33, data[0] | (uint16_t)data[1] << 8);
    memcpy(guest + IO_BUF, "ABC", 3);
    fat_control_execute(0x44, data);
    assert(data[0] == FR_OK && data[1] == 3);
    fat_control_start(0x33);
    fat_control_execute(0x44, data);
    assert(data[0] == FR_INVALID_PARAMETER && data[1] == 0);
    memset(data, 0, sizeof data);
    fat_control_execute(0x34, data);
    assert(data[0] == FR_OK && data[1] == 0);
    data[0] = 5;
    data[1] = 0;
    fat_control_set(0x33, data[0] | (uint16_t)data[1] << 8);
    memset(guest + IO_BUF, 0, 5);
    fat_control_execute(0x40, data);
    assert(data[0] == 0xfe && data[1] == 3);
    assert(memcmp(guest + IO_BUF, "ABC", 3) == 0);
    fat_control_execute(0x40, data);
    assert(data[0] == 0xfd && data[1] == 0);
    fat_control_execute(0x31, data);
    assert(data[0] == FR_OK);
    fat_control_execute(0x40, data);
    assert(data[0] == FR_INVALID_OBJECT && data[1] == 0);

    put_str(PATH2_BUF, "/");
    data[0] = PATH2_BUF & 255;
    data[1] = PATH2_BUF >> 8;
    data[2] = 0;
    data[3] = 0;
    fat_control_execute(0x38, data);
    assert(data[0] == (0x80 | FR_INVALID_PARAMETER));
    data[0] = PATH2_BUF & 255;
    data[1] = PATH2_BUF >> 8;
    data[2] = STAT_BUF & 255;
    data[3] = STAT_BUF >> 8;
    fat_control_execute(0x38, data);
    assert(data[0] == 0);
    fat_control_execute(0x4c, data);
    assert(data[0] == 0 && strcmp((char *)guest + STAT_BUF + 9, "DIRECT.BIN") == 0);
    fat_control_execute(0x4c, data);
    assert(data[0] == 0xfd && guest[STAT_BUF + 9] == 0);
    fat_control_execute(0x4e, data);
    assert(data[0] == 0);
    fat_control_execute(0x4c, data);
    assert(data[0] == FR_INVALID_OBJECT);
}

static void test_multisector_short_write(void)
{
    enum { LENGTH = 1024, WRITTEN = 562, BUFFER = IO_BUF + 1 };
    uint8_t expected[LENGTH];
    reset_fs();
    fat_control_reset();
    put_str(PATH1_BUF, "/MULTI.BIN");
    uint8_t data[7] = {PATH1_BUF & 255, PATH1_BUF >> 8, FA_READ | FA_WRITE | FA_CREATE_ALWAYS};
    fat_control_execute(0x30, data);
    assert(data[0] == 0);
    for (unsigned i = 0; i < sizeof expected; i++)
        expected[i] = (uint8_t)(i * 37 + i / 128);
    memcpy(guest + BUFFER, expected, sizeof expected);

    fat_control_set(0x32, BUFFER);
    fat_control_set(0x33, LENGTH);
    write_budget = WRITTEN;
    fat_control_execute(0x44, data);
    assert(data[0] == FR_DENIED && (data[1] | data[2] << 8) == WRITTEN);
    fat_control_execute(0x48, data);
    assert(data[0] == FR_OK);

    uint8_t open[7] = {PATH1_BUF & 255, PATH1_BUF >> 8, FA_READ};
    fat_control_execute(0x30, open);
    assert(open[0] == 0 && (open[1] | open[2] << 8) == WRITTEN);
    memset(guest + BUFFER, 0xa5, LENGTH);
    fat_control_execute(0x40, data);
    assert(data[0] == 0xfe && (data[1] | data[2] << 8) == WRITTEN);
    assert(!memcmp(guest + BUFFER, expected, WRITTEN));
    for (unsigned i = WRITTEN; i < LENGTH; i++)
        assert(guest[BUFFER + i] == 0xa5);
    fat_control_execute(0x40, data);
    assert(data[0] == 0xfd && data[1] == 0 && data[2] == 0);
    assert(fat_close_all() == FR_OK);
}

static void test_control_errors(void)
{
    reset_fs();
    fat_control_reset();
    put_str(PATH1_BUF, "/WRITE.BIN");
    uint8_t data[7] = { PATH1_BUF & 255, PATH1_BUF >> 8, FA_WRITE | FA_CREATE_ALWAYS };
    fat_control_execute(0x30, data);
    assert(data[0] == 0);
    data[0] = IO_BUF & 255;
    data[1] = IO_BUF >> 8;
    fat_control_set(0x32, data[0] | (uint16_t)data[1] << 8);
    data[0] = 8;
    data[1] = 0;
    fat_control_set(0x33, data[0] | (uint16_t)data[1] << 8);
    write_limit = 3;
    fat_control_execute(0x44, data);
    assert(data[0] == FR_DENIED && data[1] == 3 && data[2] == 0);
    write_result = FR_DISK_ERR;
    fat_control_execute(0x44, data);
    assert(data[0] == FR_DISK_ERR && data[1] == 3 && data[2] == 0);

    put_str(PATH2_BUF, "/");
    data[0] = PATH2_BUF & 255;
    data[1] = PATH2_BUF >> 8;
    data[2] = STAT_BUF & 255;
    data[3] = STAT_BUF >> 8;
    fat_control_execute(0x38, data);
    assert(data[0] == 0);
    file_close_result = FR_DISK_ERR;
    dir_close_result = FR_INT_ERR;
    unsigned files = close_calls;
    unsigned dirs = dir_close_calls;
    fat_control_execute(0x31, data);
    assert(data[0] == FR_DISK_ERR && close_calls == files + 1 && dir_close_calls == dirs + 1);
    fat_control_execute(0x31, data);
    assert(data[0] == FR_OK && close_calls == files + 1 && dir_close_calls == dirs + 1);
}

int main(void)
{
    if (!FEAT_NATIVE_FAT) {
        test_disabled();
        return 0;
    }
    test_file_and_dir_ops();
    test_guards_limits_and_wraps();
    test_control_transfers();
    test_control_errors();
    test_multisector_short_write();
    return 0;
}
