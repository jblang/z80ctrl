#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cpmfs.h"
#include "cpnet.h"
#include "fcb.h"
#include "ff.h"
#include "memory.h"
#include "rtc.h"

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
static const char* valid_dirs[] = { "/", "/D1", "/D2", "/D1/SUB" };
static char mock_cwd[48];
static FATFS mock_fs;
static DWORD next_sclust = 10;
static unsigned syncs;
static unsigned stats;
static const char* last_message_format;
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

#ifdef USE_RTC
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
    cpnet_dma_reset();
    cpnet_msg_t init = { .fmt = CPNET_FMT_REQ, .did = 0xff, .sid = 0xff, .fnc = 0xff };
    assert(cpnet_dispatch(&init));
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

static bool send_req(cpnet_msg_t* pkt, uint8_t sid, uint8_t fnc, uint8_t siz)
{
    pkt->fmt = CPNET_FMT_REQ;
    pkt->did = CPNET_SERVER_ID;
    pkt->sid = sid;
    pkt->fnc = fnc;
    pkt->siz = siz;
    return cpnet_dispatch(pkt);
}

static void expect_extended(const cpnet_msg_t* pkt, uint8_t error)
{
    assert(pkt->siz == 1 && pkt->msg[0] == 0xff && pkt->msg[1] == error);
}

static void fcb_req(cpnet_msg_t* pkt, uint8_t user, uint8_t fnc, const fcb_t* fcb, uint8_t extra)
{
    pkt->msg[0] = user;
    memcpy(&pkt->msg[1], fcb, sizeof *fcb);
    assert(send_req(pkt, 0xfe, fnc, sizeof *fcb + extra));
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
    assert(strcmp(cpnet_get_drive(0)->root, "/D1") == 0);
    assert(cpnet_mount(1, "SUB", false));
    assert(strcmp(cpnet_get_drive(1)->root, "/D1/SUB") == 0);
    assert(cpnet_mount(1, "/D2", false));
    add_vfile("/D1", "NOTADIR.TXT", 0x11, 10, 0);
    assert(!cpnet_mount(2, "/D1/NOTADIR.TXT", false));
    assert(strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(2, "/MISSING", false));
    assert(!strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(CPNET_MAX_DRIVES, "/D1", false));

    cpnet_msg_t pkt = { 0 };
    last_message_format = NULL;
#if DEBUG_CPNET
    cpnet_debug = 1;
#endif
    assert(send_req(&pkt, 0xFF, 0xFF, 0));
#if DEBUG_CPNET
    assert(last_message_format && strstr(last_message_format, "cpnet rsp:"));
    cpnet_debug = 0;
#else
    assert(last_message_format == NULL);
#endif
    assert(pkt.fmt == CPNET_FMT_RSP && pkt.did == 0xFE && pkt.sid == 0x00);
    assert(pkt.fnc == 0xFF && pkt.siz == 0 && pkt.msg[0] == 0x00);

    /* N_GETSRVSTAT before login */
    assert(send_req(&pkt, 0xFE, 71, 0));
    assert(pkt.siz == 22 && pkt.msg[4] == 0 && pkt.msg[5] == 0);

    /* N_LOGIN with custom client ID, verify SRVSTAT, N_LOGOFF, NTWKDN */
    memset(pkt.msg, ' ', 8);
    assert(send_req(&pkt, 0x12, 64, 7));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);

    assert(send_req(&pkt, 0x12, 71, 0));
    assert(pkt.siz == 22 && pkt.msg[4] == 1 && pkt.msg[5] == 1 && pkt.msg[7] == 0x12);

    assert(send_req(&pkt, 0x12, 70, 0));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0x12, 106, 7));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0x12, 106, 6));
    expect_extended(&pkt, 9);
    assert(send_req(&pkt, 0x12, 112, 0));
    expect_extended(&pkt, 12);

    assert(send_req(&pkt, 0x12, 65, 0));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);
    assert(!send_req(&pkt, 0x12, 0xFE, 0));

    /* Drive & meta calls */
    assert(send_req(&pkt, 0xFE, 24, 0)); /* DRV_LOGINVEC */
    assert(pkt.siz == 1 && pkt.msg[0] == 0x03 && pkt.msg[1] == 0x00);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 14, 0)); /* DRV_SET mounted A: */
    assert(pkt.msg[0] == 0x00);
    pkt.msg[0] = 5;
    assert(send_req(&pkt, 0xFE, 14, 0)); /* DRV_SET unmounted */
    expect_extended(&pkt, 4);

    pkt.msg[0] = 1;
    assert(send_req(&pkt, 0xFE, 28, 0)); /* DRV_SETRO B: */
    assert(pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0xFE, 29, 0)); /* DRV_ROVEC */
    assert(pkt.siz == 1 && pkt.msg[0] == 0x02 && pkt.msg[1] == 0x00);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfe, 28, 0));
    pkt.msg[0] = 2; pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xfe, 37, 1));
    assert(send_req(&pkt, 0xfe, 71, 0));
    assert(pkt.siz == 22 && pkt.msg[0] == 1 && pkt.msg[2] == 0);

    pkt.msg[0] = 4; pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xFE, 37, 1)); /* DRV_RESET C: leaves B: RO */
    assert(send_req(&pkt, 0xFE, 29, 0));
    assert(pkt.msg[0] == 0x01);

    assert(send_req(&pkt, 0xFE, 13, 0)); /* DRV_ALLRESET clears B: RO */
    assert(send_req(&pkt, 0xFE, 29, 0));
    assert(pkt.msg[0] == 0x00);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 31, 0)); /* DRV_DPB */
    assert(pkt.siz == 15 && pkt.msg[0] == 0x40 && pkt.msg[2] == 0x06 && pkt.msg[5] == 0xFF);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 27, 0)); /* DRV_ALLOCVEC (128B for 8K geom) */
    assert(pkt.siz == 127 && pkt.msg[0] == 0xf0);
    for (unsigned i = 1; i < 128; ++i)
        assert(pkt.msg[i] == 0);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 46, 0)); /* DRV_SPACE */
    assert(pkt.siz == 2 && pkt.msg[0] == 0x00 && pkt.msg[1] == 0xff && pkt.msg[2] == 0x00);

    pkt.msg[0] = 2;
    assert(send_req(&pkt, 0xfe, 27, 0));
    expect_extended(&pkt, 4);
    pkt.msg[0] = 2;
    assert(send_req(&pkt, 0xfe, 46, 0));
    expect_extended(&pkt, 4);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 101, 0)); /* F_DIRLBL */
    assert(pkt.siz == 0 && pkt.msg[0] == 0x01);

    assert(send_req(&pkt, 0xFE, 48, 0)); /* F_FLUSH */
    assert(pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0xFE, 98, 0)); /* F_FREEBLK */
    assert(pkt.msg[0] == 0x00);

    assert(send_req(&pkt, 0xFE, 105, 0)); /* S_GETTIME */
    assert(pkt.siz == 4);
#ifdef USE_RTC
    uint16_t days = (uint16_t)(pkt.msg[0] | ((uint16_t)pkt.msg[1] << 8));
    assert(days == 17871); /* 2026-12-05, with day 1 on 1978-01-01. */
    assert(pkt.msg[2] == 0x21 && pkt.msg[3] == 0x34 && pkt.msg[4] == 0x56);
#else
    assert(pkt.msg[0] == 0 && pkt.msg[1] == 0 && pkt.msg[2] == 0 &&
           pkt.msg[3] == 0 && pkt.msg[4] == 0);
#endif
}

static void test_file_lifecycle_and_cpm3(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false));
    assert(cpnet_mount(1, "/D2", false));

    add_vfile("/D2", "BETA.BIN", 0xB2, 128, 0);

    cpnet_msg_t pkt = { 0 };
    fcb_t f = make_fcb(1, "NEW.TXT");

    /* F_MAKE on A: */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 22, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);

    /* F_WRITE record 0 */
    memcpy(&f, &pkt.msg[1], sizeof f);
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    memset(&pkt.msg[1 + sizeof f], 'A', RECSIZ);
    assert(send_req(&pkt, 0xFE, 21, sizeof f + RECSIZ));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);

    /* F_WRITEZF record 2 (random) */
    memcpy(&f, &pkt.msg[1], sizeof f);
    f.r0 = 2; f.r1 = 0; f.r2 = 0;
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    memset(&pkt.msg[1 + sizeof f], 'Z', RECSIZ);
    assert(send_req(&pkt, 0xFE, 40, sizeof f + RECSIZ));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);

    /* F_SIZE & F_CLOSE */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 35, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);
    memcpy(&f, &pkt.msg[1], sizeof f);
    assert(f.r0 == 3);

    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 16, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);

    /* F_OPEN, F_READ (seq record 0), F_READRAND (record 2), F_RANDREC */
    f = make_fcb(1, "NEW.TXT");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 15, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);
    memcpy(&f, &pkt.msg[1], sizeof f);

    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 20, sizeof f));
    assert(pkt.siz == sizeof f + RECSIZ && pkt.msg[0] == 0x00);
    assert(pkt.msg[1 + sizeof f] == 'A');

    memcpy(&f, &pkt.msg[1], sizeof f);
    f.r0 = 2;
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 33, sizeof f));
    assert(pkt.siz == sizeof f + RECSIZ && pkt.msg[0] == 0x00);
    assert(pkt.msg[1 + sizeof f] == 'Z');

    /* F_WRITERAND record 1 */
    memcpy(&f, &pkt.msg[1], sizeof f);
    f.r0 = 1;
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    memset(&pkt.msg[1 + sizeof f], 'M', RECSIZ);
    assert(send_req(&pkt, 0xFE, 34, sizeof f + RECSIZ));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);

    /* F_TRUNC (99) to 2 records */
    memcpy(&f, &pkt.msg[1], sizeof f);
    f.r0 = 2;
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 99, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);
    assert(find_vfile("/D1/NEW.TXT")->size == 2 * RECSIZ);

    /* F_RANDREC (36) */
    memcpy(&f, &pkt.msg[1], sizeof f);
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 36, sizeof f));
    memcpy(&f, &pkt.msg[1], sizeof f);
    assert(pkt.msg[0] == 0x00 && f.r0 == 2);

    /* Search first on an explicit 1-based drive. */
    f = make_fcb(1, "NEW.TXT");
    pkt.msg[0] = 0;
    pkt.msg[1] = 0;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00 && pkt.msg[1] == 0);

    /* CP/NET 1.2 wildcard dr=0x3F on drive B: (msg[0]=1) */
    f = make_fcb('?', "???????????");
    pkt.msg[0] = 1;
    pkt.msg[1] = 3;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00 && pkt.msg[1] == 0);
    pkt.msg[0] = 1; pkt.msg[1] = 3;
    assert(send_req(&pkt, 0xFE, 18, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 0xff);

    /* CP/NET 3.0 wildcard dr=0xBF on drive B: */
    f = make_fcb(0xbf, "???????????");
    pkt.msg[0] = 1;
    pkt.msg[1] = 5;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == RECSIZ && pkt.msg[0] == 0 && pkt.msg[1] == 0x20 && pkt.msg[13] == 0x01);
    assert(pkt.msg[33] == 0 && pkt.msg[65] == 0xe5 && pkt.msg[97] == 0xe5);
    pkt.msg[1] = 5;
    assert(send_req(&pkt, 0xfe, 18, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 1);
    pkt.msg[1] = 5;
    assert(send_req(&pkt, 0xfe, 18, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 0xff);

    /* CP/M 3 DIR [FULL] scan: dr=0xBF with blank filename and ex=0xFF */
    memset(&f, 0, sizeof f);
    f.dr = 0xbf;
    memset(f.fn, ' ', sizeof f.fn);
    f.ex = 0xff;
    pkt.msg[0] = 0; /* drive A: (/D1 has NEW.TXT) */
    pkt.msg[1] = 0;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == RECSIZ && pkt.msg[0] == 0 && pkt.msg[1] == 0x20);

    /* Valid CP/M 3 file-date request is unsupported. */
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 102, sizeof f));
    expect_extended(&pkt, 12);

    /* F_ATTRIB, F_RENAME, F_DELETE */
    f = make_fcb(1, "NEW.TXT");
    f.fn[8] |= 0x80; /* R/O */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 30, sizeof f));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00 && (find_vfile("/D1/NEW.TXT")->attr & AM_RDO));

    /* Clear R/O, rename, then delete */
    f.fn[8] &= 0x7f;
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 30, sizeof f));
    assert(pkt.msg[0] == 0x00);

    f = make_fcb(1, "NEW.TXT");
    fcb_setname(f.al + 1, "REN.TXT");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 23, sizeof f));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);
    assert(find_vfile("/D1/REN.TXT") != NULL && find_vfile("/D1/NEW.TXT") == NULL);

    f = make_fcb(1, "REN.TXT");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 19, sizeof f));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);
    assert(find_vfile("/D1/REN.TXT") == NULL);

    /* Error policy checks: unsupported user, read-only drive write, unmounted drive */
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 16;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 15, sizeof f));
    expect_extended(&pkt, 9);

    pkt.msg[0] = 1; /* DRV_SETRO B: */
    assert(send_req(&pkt, 0xFE, 28, 0));
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 21, sizeof f + RECSIZ));
    expect_extended(&pkt, 2);

    f = make_fcb(4, "BETA.BIN"); /* D: unmounted */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 15, sizeof f));
    expect_extended(&pkt, 4);
}

static void dma_put_req(uint16_t addr, const cpnet_msg_t* req)
{
    size_t len = (size_t)5u + (size_t)req->siz + 1u;
    assert((uint32_t)addr + len <= sizeof dma_guest);
    memcpy(dma_guest + addr, req, len);
}

static void dma_exchange(uint16_t addr, const cpnet_msg_t* req, cpnet_msg_t* rsp)
{
    dma_put_req(addr, req);
    cpnet_dma_send(addr);

    uint16_t max_reply = (uint16_t)(sizeof(dma_guest) - addr);
    if (max_reply > sizeof(cpnet_msg_t))
        max_reply = sizeof(cpnet_msg_t);
    memset(dma_guest + addr, 0xCC, max_reply);
    dma_guest[addr] = 0xFF; /* sentinel written by rcvmsg before 0xC1 */
    cpnet_dma_recv(addr);

    assert(dma_guest[addr] != 0xFF);
    memcpy(rsp, dma_guest + addr, 5);
    size_t rsp_len = (size_t)5u + (size_t)rsp->siz + 1u;
    assert((uint32_t)addr + rsp_len <= sizeof dma_guest);
    memcpy(rsp->msg, dma_guest + addr + 5, (size_t)rsp->siz + 1u);
    if ((uint32_t)addr + rsp_len < sizeof dma_guest)
        assert(dma_guest[addr + rsp_len] == 0xCC);
}

static void test_dma_transport(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false));
    cpnet_dma_reset();
    memset(dma_guest, 0xCC, sizeof dma_guest);

    const uint16_t buf = 0x4000;
    cpnet_msg_t req = { 0 };
    cpnet_msg_t rsp = { 0 };

    /* 0xFF NTWKIN */
    req.fmt = CPNET_FMT_REQ; req.did = 0x00; req.sid = 0xFF; req.fnc = 0xFF; req.siz = 0;
    dma_exchange(buf, &req, &rsp);
    assert(rsp.fmt == CPNET_FMT_RSP && rsp.did == 0xFE && rsp.sid == 0x00 &&
           rsp.fnc == 0xFF && rsp.siz == 0 && rsp.msg[0] == 0x00);

    /* 31 DRV_DPB */
    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 31; req.siz = 0; req.msg[0] = 0;
    dma_exchange(buf, &req, &rsp);
    assert(rsp.fnc == 31 && rsp.siz == 15 && rsp.msg[0] == 0x40 && rsp.msg[2] == 0x06 && rsp.msg[5] == 0xFF);

    /* 165-byte F_MAKE / F_WRITE / F_CLOSE / F_OPEN / F_READ round-trip */
    fcb_t f = make_fcb(1, "DMAIO.BIN");
    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 22; req.siz = sizeof f;
    req.msg[0] = 0;
    memcpy(&req.msg[1], &f, sizeof f);
    dma_exchange(buf, &req, &rsp);
    assert(rsp.siz == sizeof f && rsp.msg[0] == 0x00);
    memcpy(&f, &rsp.msg[1], sizeof f);

    uint8_t pattern[RECSIZ];
    for (size_t i = 0; i < RECSIZ; i++)
        pattern[i] = (uint8_t)(i ^ 0xA5);

    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 21; req.siz = sizeof f + RECSIZ;
    req.msg[0] = 0;
    memcpy(&req.msg[1], &f, sizeof f);
    memcpy(&req.msg[1 + sizeof f], pattern, RECSIZ);
    dma_exchange(buf, &req, &rsp);
    assert(rsp.siz == sizeof f && rsp.msg[0] == 0x00);
    memcpy(&f, &rsp.msg[1], sizeof f);

    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 16; req.siz = sizeof f;
    req.msg[0] = 0;
    memcpy(&req.msg[1], &f, sizeof f);
    dma_exchange(buf, &req, &rsp);
    assert(rsp.siz == sizeof f && rsp.msg[0] == 0x00);

    f = make_fcb(1, "DMAIO.BIN");
    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 15; req.siz = sizeof f;
    req.msg[0] = 0;
    memcpy(&req.msg[1], &f, sizeof f);
    dma_exchange(buf, &req, &rsp);
    assert(rsp.siz == sizeof f && rsp.msg[0] == 0x00);
    memcpy(&f, &rsp.msg[1], sizeof f);

    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 20; req.siz = sizeof f;
    req.msg[0] = 0;
    memcpy(&req.msg[1], &f, sizeof f);
    dma_exchange(buf, &req, &rsp);
    assert(rsp.siz == sizeof f + RECSIZ && rsp.msg[0] == 0x00);
    assert(memcmp(&rsp.msg[1 + sizeof f], pattern, RECSIZ) == 0);

    /* 0xFE NTWKDN sends no reply -> recv leaves 0xFF sentinel untouched */
    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 0xFE; req.siz = 0;
    dma_put_req(buf, &req);
    cpnet_dma_send(buf);
    dma_guest[buf] = 0xFF;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xFF);

    /* Back-to-back recv without preceding send leaves sentinel untouched */
    dma_guest[buf] = 0xFF;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xFF);

    /* Wrap guards on send (0xFFFC header overflows 64 KiB) and recv (0xFFF0 16B reply overflows) */
    dma_guest[0xFFFC] = 0x00;
    dma_guest[0xFFFD] = 0x00;
    dma_guest[0xFFFE] = 0xFE;
    dma_guest[0xFFFF] = 31;
    cpnet_dma_send(0xFFFC);
    dma_guest[buf] = 0xFF;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xFF);

    memset(&req, 0, sizeof req);
    req.did = 0x00; req.sid = 0xFE; req.fnc = 31; req.siz = 0; req.msg[0] = 0;
    dma_put_req(buf, &req);
    cpnet_dma_send(buf);
    dma_guest[0xFFF0] = 0xFF;
    cpnet_dma_recv(0xFFF0); /* 5 + 16 = 21 bytes would reach 0x10005 */
    assert(dma_guest[0xFFF0] == 0xFF);

    /* Allow the final byte of a request or response at 0xFFFF. */
    dma_put_req(0xFFFA, &req);
    cpnet_dma_send(0xFFFA);
    dma_guest[0xFFFF] = 0xff;
    cpnet_dma_recv(0xFFEB);
    assert(dma_guest[0xFFEB] == CPNET_FMT_RSP && dma_guest[0xFFEF] == 15);
    assert(dma_guest[0xFFFF] == 0);

    /* A header that fits can still describe a payload that wraps. */
    dma_guest[0xFFFA] = CPNET_FMT_REQ;
    dma_guest[0xFFFB] = 0;
    dma_guest[0xFFFC] = 0xfe;
    dma_guest[0xFFFD] = 31;
    dma_guest[0xFFFE] = 1;
    cpnet_dma_send(0xFFFA);
    dma_guest[buf] = 0xff;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xff);

    dma_put_req(buf, &req);
    cpnet_dma_send(buf);
    cpnet_dma_reset();
    dma_guest[buf] = 0xff;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xff);

    req.fmt = CPNET_FMT_RSP;
    dma_put_req(buf, &req);
    cpnet_dma_send(buf);
    dma_guest[buf] = 0xff;
    cpnet_dma_recv(buf);
    assert(dma_guest[buf] == 0xff);
}

static void test_unmount_exports(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false) && cpnet_mount(1, "/D2", true));
    assert(cpnet_get_drive(0) && cpnet_get_drive(1));

    cpnet_unmount(CPNET_MAX_DRIVES);
    assert(cpnet_get_drive(0) && cpnet_get_drive(1));

    cpnet_msg_t pkt = { 0 };
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    fcb_t file = make_fcb(1, "FLUSH.BIN");
    fcb_req(&pkt, 0, F_MAKE, &file, 0);
    assert(pkt.msg[0] == 0);
    memset(&pkt.msg[1 + sizeof file], 0x5a, RECSIZ);
    fcb_req(&pkt, 0, F_WRITE, &file, RECSIZ);
    assert(pkt.msg[0] == 0);
    mock_file_t* cached = find_vfile("/D1/FLUSH.BIN");
    assert(cached);
    unsigned closes = cached->closes;
    cached->fail_sync = true;
    cpnet_unmount(0);
    assert(cpnet_get_drive(0) && cpnet_get_drive(1) && cached->closes == closes);

    cached->fail_sync = false;
    cpnet_unmount(0);
    assert(cpnet_get_drive(0) == NULL && cpnet_get_drive(1));
    assert(cached->closes == closes + 1);

    assert(cpnet_mount(0, "/D1", false));
    cpnet_unmount_all();
    assert(cpnet_get_drive(0) == NULL && cpnet_get_drive(1) == NULL);
}

static void test_close_and_mount_policy(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false) && cpnet_mount(1, "/D2", false));
    cpnet_msg_t pkt = { 0 };
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    fcb_t a = make_fcb(1, "A.BIN");
    fcb_t b = make_fcb(2, "B.BIN");
    fcb_req(&pkt, 0, 22, &a, 0);
    assert(pkt.msg[0] == 0);
    fcb_req(&pkt, 0, 22, &b, 0);
    assert(pkt.msg[0] == 0);
    memset(&pkt.msg[1 + sizeof b], 0xa5, RECSIZ);
    fcb_req(&pkt, 0, 21, &b, RECSIZ);
    assert(pkt.msg[0] == 0);
    memset(&pkt.msg[1 + sizeof a], 0x5a, RECSIZ);
    fcb_req(&pkt, 0, 21, &a, RECSIZ);
    assert(pkt.msg[0] == 0);
    mock_file_t* a_file = find_vfile("/D1/A.BIN");
    mock_file_t* b_file = find_vfile("/D2/B.BIN");
    add_vfile("/D2", "SECOND.BIN", 0, 0, 0);
    fcb_t match = make_fcb(2, "????????.???");
    pkt.msg[0] = 1;
    pkt.msg[1] = 0;
    memcpy(&pkt.msg[2], &match, sizeof match);
    assert(send_req(&pkt, 0xfe, 17, sizeof match + 1) && pkt.msg[0] == 0);
    unsigned b_closes = b_file->closes;
    a_file->fail_sync = true;

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfe, 27, 0) && pkt.siz == 127 && pkt.msg[0] == 0xf0);
    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfe, 46, 0) && pkt.siz == 2 && pkt.msg[1] == 0xff);

    fcb_req(&pkt, 0, 16, &a, 0);
    expect_extended(&pkt, 1);
    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfe, 28, 0) && pkt.msg[0] == 0);
    pkt.msg[0] = 1;
    pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xfe, 37, 1));
    expect_extended(&pkt, 1);
    assert(b_file->closes == b_closes);
    assert(send_req(&pkt, 0xfe, 29, 0) && pkt.msg[0] == 1);
    assert(!cpnet_mount(0, "/D1/SUB", false));
    assert(strcmp(cpnet_get_drive(0)->root, "/D1") == 0);
    cpnet_unmount(0);
    assert(strstr(last_message_format, "error unmounting"));
    assert(strcmp(cpnet_get_drive(0)->root, "/D1") == 0);
    assert(send_req(&pkt, 0xfe, 48, 0));
    expect_extended(&pkt, 1);
    assert(b_file->closes == b_closes);

    a_file->fail_sync = false;
    pkt.msg[0] = 1;
    pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xfe, 37, 1) && pkt.msg[0] == 0);
    assert(b_file->closes == b_closes);
    pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xfe, 18, 1) && pkt.msg[0] == 0 && pkt.siz == 32);
    b_file->fail_sync = true;
    assert(send_req(&pkt, 0xfe, 98, 0));
    expect_extended(&pkt, 1);
    assert(send_req(&pkt, 0xfe, 65, 0));
    expect_extended(&pkt, 1);
    assert(send_req(&pkt, 0xfe, 71, 0) && pkt.msg[4] == 1);
    assert(!send_req(&pkt, 0xfe, 0xfe, 0));
    assert(strstr(last_message_format, "error closing CP/NET files"));
    b_file->fail_sync = false;
    assert(send_req(&pkt, 0xfe, 98, 0) && pkt.siz == 0 && pkt.msg[0] == 0);
    assert(send_req(&pkt, 0xfe, 65, 0) && pkt.siz == 0 && pkt.msg[0] == 0);

    cpnet_unmount(0);
    assert(cpnet_get_drive(0) == NULL && cpnet_get_drive(1));
    assert(cpnet_mount(0, "/D1", true));
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    assert(send_req(&pkt, 0xfe, 13, 0) && pkt.msg[0] == 0);
    pkt.msg[0] = 3;
    pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xfe, 37, 1) && pkt.msg[0] == 0);
    assert(send_req(&pkt, 0xfe, 65, 0) && pkt.msg[0] == 0);
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    assert(send_req(&pkt, 0xfe, 29, 0) && pkt.msg[0] == 1);
    fcb_req(&pkt, 0, 19, &a, 0);
    expect_extended(&pkt, 2);
    fcb_req(&pkt, 0, 19, &b, 0);
    assert(pkt.siz == 0 && pkt.msg[0] == 0);
}

static void test_users_and_exact_lengths(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false));
    cpnet_msg_t pkt = { 0 };
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    add_vfile("/D1", "SYS.BIN", 0x42, 129, AM_SYS);
    mock_file_t* system = find_vfile("/D1/SYS.BIN");
    system->data[128] = 0x1a;
    add_vfile("/D1", "FULL.BIN", 0x34, 128, 0);
    add_vfile("/D1", "EMPTY.BIN", 0, 0, 0);

    fcb_t fcb = make_fcb(1, "SYS.BIN");
    fcb.cr = 0xff;
    unsigned previous_stats = stats;
    fcb_req(&pkt, 15, 15, &fcb, 0);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0);
    assert(stats == previous_stats + 1);
    fcb_req(&pkt, 15, 15, &fcb, 0);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0 && stats == previous_stats + 2);
    memcpy(&fcb, &pkt.msg[1], sizeof fcb);
    assert(!(fcb.fn[7] & 0x80) && fcb.cr == 1);
    fcb.cr = 1;
    fcb_req(&pkt, 15, 20, &fcb, 0);
    assert(pkt.siz == sizeof fcb + RECSIZ && pkt.msg[1 + sizeof fcb] == 0x1a);
    memcpy(&fcb, &pkt.msg[1], sizeof fcb);
    fcb_req(&pkt, 15, 20, &fcb, 0);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 1);
    fcb = make_fcb(1, "SYS.BIN");
    fcb_req(&pkt, 15, 22, &fcb, 0);
    expect_extended(&pkt, 8);

    fcb = make_fcb(1, "SHARED.BIN");
    fcb_req(&pkt, 15, 22, &fcb, 0);
    assert(pkt.msg[0] == 0);
    memset(&pkt.msg[1 + sizeof fcb], 0x62, RECSIZ);
    fcb_req(&pkt, 1, 21, &fcb, RECSIZ);
    assert(pkt.msg[0] == 0);
    fcb_req(&pkt, 0, 15, &fcb, 0);
    memcpy(&fcb, &pkt.msg[1], sizeof fcb);
    assert(pkt.msg[0] == 0);
    fcb_req(&pkt, 0, 20, &fcb, 0);
    assert(pkt.msg[1 + sizeof fcb] == 0x62);

    fcb_t standalone = make_fcb(1, "USER31.DAT");
    assert(cpmfs_user_fcb_op(F_MAKE, "/D1", 31, &standalone, false, NULL, NULL) == CPMFS_OK);
    fcb_req(&pkt, 31, 15, &standalone, 0);
    expect_extended(&pkt, 9);
    fcb_req(&pkt, 15, 15, &standalone, 0);
    assert(pkt.msg[0] == 0);

    pkt.msg[0] = 0;
    pkt.msg[1] = 15;
    memcpy(&pkt.msg[2], &standalone, sizeof standalone);
    assert(send_req(&pkt, 0xfe, 17, sizeof standalone + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0 && pkt.msg[1] == 15);

    /* NDOS has already translated the temporary filename before sending it. */
    fcb = make_fcb(1, "$FE.$FE");
    fcb_req(&pkt, 0, 22, &fcb, 0);
    assert(pkt.msg[0] == 0);
    assert(find_vfile("/D1/$FE.$FE"));

    add_vfile("/D1", "ROLL1.BIN", 0, 10, 0);
    add_vfile("/D1", "ROLL2.BIN", 0, 11, 0);
    add_vfile("/D1", "ROLL3.BIN", 0, 12, 0);
    const struct {
        const char* name;
        uint8_t byte_count;
    } expected[] = {
        { "SYS.BIN", 1 }, { "FULL.BIN", 0 }, { "EMPTY.BIN", 0 },
        { "SHARED.BIN", 0 }, { "USER31.DAT", 0 }, { "$FE.$FE", 0 },
        { "ROLL1.BIN", 10 }, { "ROLL2.BIN", 11 }, { "ROLL3.BIN", 12 },
    };

    fcb = make_fcb(0xbf, "");
    pkt.msg[0] = 0;
    pkt.msg[1] = 15;
    memcpy(&pkt.msg[2], &fcb, sizeof fcb);
    assert(send_req(&pkt, 0xfe, 17, sizeof fcb + 1));
    assert(pkt.siz == RECSIZ && pkt.msg[0] == 0);
    dir_t sector[4];
    unsigned files = 0, labels = 0, sectors = 0;
    while (pkt.msg[0] != 0xff) {
        uint8_t slot = pkt.msg[0];
        assert(slot < 4);
        if (pkt.siz == RECSIZ) {
            assert(slot == 0);
            memcpy(sector, &pkt.msg[1], sizeof sector);
            ++sectors;
        } else {
            assert(pkt.siz == 0 && slot != 0);
        }
        if (sector[slot].uu == 0x20) {
            assert(sectors == 1 && slot == 0 && labels == 0 && sector[slot].ex == 0x01);
            ++labels;
        } else {
            assert(sector[slot].uu == 0 && files < sizeof expected / sizeof expected[0]);
            fcb_t wanted = make_fcb(1, expected[files].name);
            assert(fcb_match(wanted.fn, sector[slot].fn));
            assert(sector[slot].s1 == expected[files].byte_count);
            ++files;
        }
        pkt.msg[1] = 15;
        assert(send_req(&pkt, 0xfe, 18, 1));
    }
    assert(pkt.siz == 0 && sectors == 3 && labels == 1 && files == sizeof expected / sizeof expected[0]);
    assert(sector[2].uu == 0xe5 && sector[3].uu == 0xe5);

    assert(cpnet_mount(1, "/D2", false));
    pkt.msg[0] = 1;
    pkt.msg[1] = 15;
    memcpy(&pkt.msg[2], &fcb, sizeof fcb);
    assert(send_req(&pkt, 0xfe, 17, sizeof fcb + 1));
    assert(pkt.siz == RECSIZ && pkt.msg[0] == 0 && pkt.msg[1] == 0x20);
    assert(pkt.msg[33] == 0xe5 && pkt.msg[65] == 0xe5 && pkt.msg[97] == 0xe5);
    pkt.msg[1] = 15;
    assert(send_req(&pkt, 0xfe, 18, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 0xff);

    const char* names[] = { "FULL.BIN", "EMPTY.BIN" };
    for (unsigned i = 0; i < 2; ++i) {
        fcb = make_fcb(1, names[i]);
        fcb.cr = 0xff;
        fcb_req(&pkt, 0, 15, &fcb, 0);
        assert(pkt.msg[0] == 0 && pkt.msg[33] == 0);
    }
    fcb = make_fcb(1, "FULL.BIN");
    fcb.fn[5] |= 0x80;
    fcb.cr = 3;
    fcb_req(&pkt, 0, 30, &fcb, 0);
    assert(pkt.siz == 0 && pkt.msg[0] == 0 && find_vfile("/D1/FULL.BIN")->size == 3);
    assert(system->size == 129 && system->data[128] == 0x1a);

    assert(cpnet_mount(0, "/D1", false));
    fcb = make_fcb(1, "SYS.BIN");
    fcb.cr = 0xff;
    fcb_req(&pkt, 15, 15, &fcb, 8);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0 && pkt.msg[33] == 1);
}

static void test_lock_and_partial_close(void)
{
    reset_env();
    assert(cpnet_mount(0, "/D1", false));
    cpnet_msg_t pkt = { 0 };
    assert(send_req(&pkt, 0xfe, 64, 7) && pkt.msg[0] == 0);
    add_vfile("/D1", "LOCK.BIN", 0x34, RECSIZ, 0);
    fcb_t fcb = make_fcb(1, "LOCK.BIN");
    fcb.fn[4] |= 0x80; /* Unlocked open. */
    fcb.r0 = fcb.r1 = 0xff;
    fcb_req(&pkt, 0, 15, &fcb, 8);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0);
    memcpy(&fcb, &pkt.msg[1], sizeof fcb);
    uint8_t* id = &pkt.msg[1 + sizeof fcb];
    id[0] = fcb.r0;
    id[1] = fcb.r1;
    assert(id[0] == 0 && id[1] == 0);
    fcb_req(&pkt, 0, 42, &fcb, 2);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0);
    fcb_req(&pkt, 15, 43, &fcb, 2);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 0);
    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfd, 42, sizeof fcb + 2));
    expect_extended(&pkt, 12);
    fcb_req(&pkt, 16, 43, &fcb, 2);
    expect_extended(&pkt, 9);
    fcb_req(&pkt, 0, 42, &fcb, 1);
    expect_extended(&pkt, 9);
    id[1] ^= 1;
    fcb_req(&pkt, 0, 43, &fcb, 2);
    assert(pkt.siz == sizeof fcb && pkt.msg[0] == 13);

    mock_file_t* file = find_vfile("/D1/LOCK.BIN");
    unsigned closes = file->closes;
    fcb_req(&pkt, 0, 16, &fcb, 8);
    assert(pkt.msg[0] == 0 && file->closes == closes + 1);
    fcb.fn[4] &= 0x7f;
    fcb_req(&pkt, 0, 15, &fcb, 0);
    assert(pkt.msg[0] == 0);
    pkt.msg[0] = 0x40;
    assert(send_req(&pkt, 0xfe, 70, 0) && pkt.msg[0] == 0);
    fcb_req(&pkt, 0, 16, &fcb, 8);
    assert(pkt.msg[0] == 0 && file->closes == closes + 2);
    fcb_req(&pkt, 0, 20, &fcb, 0);
    assert(pkt.msg[0] == 0 && pkt.msg[1 + sizeof fcb] == 0x34);
    /* The read reopened the file after partial close. */
    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xfe, 70, 0) && pkt.msg[0] == 0);
    fcb_req(&pkt, 0, 16, &fcb, 8);
    assert(pkt.msg[0] == 0 && file->closes == closes + 3);
}

int main(void)
{
    test_session_and_meta();
    test_file_lifecycle_and_cpm3();
    test_dma_transport();
    test_unmount_exports();
    test_close_and_mount_policy();
    test_users_and_exact_lengths();
    test_lock_and_partial_close();
    return 0;
}
