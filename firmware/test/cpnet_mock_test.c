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
static const char* valid_dirs[] = { "/", "/D1", "/D2", "/D1/SUB" };
static char mock_cwd[48];
static FATFS mock_fs;
static DWORD next_sclust = 10;
static unsigned syncs;
static const char* last_message_format;
static uint8_t dma_guest[0x10000];

bool diskimg_is_cluster_mounted(DWORD sclust) { (void)sclust; return false; }
FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust)
{
    (void)path;
    if (out_sclust)
        *out_sclust = 0;
    return FR_OK;
}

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

static void add_vfile(const char* dir, const char* name, uint8_t fill, uint32_t size,
                      BYTE attr, WORD fdate, WORD ftime)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (!vfiles[i].present) {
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
            vfiles[i].fdate = fdate;
            vfiles[i].ftime = ftime;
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
    cpnet_msg_t dn = { .fmt = CPNET_FMT_REQ, .did = 0x00, .sid = 0xFE, .fnc = 0xFE, .siz = 0 };
    cpnet_dispatch(&dn);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_file_t){ 0 };
    }
    strcpy(mock_cwd, "/D1");
    mock_fs = (FATFS){ .id = 1, .cdir = 0, .csize = 64 };
    next_sclust = 10;
    syncs = 0;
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
        add_vfile(d, n, 0, 0, 0, 0, 0);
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
    *nclst = 100000UL;
    *fatfs = &mock_fs;
    return FR_OK;
}

FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    memset(dp, 0, sizeof *dp);
    dp->dptr = 0;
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

static bool send_req(cpnet_msg_t* pkt, uint8_t sid, uint8_t fnc, uint8_t siz)
{
    pkt->fmt = CPNET_FMT_REQ;
    pkt->did = CPNET_SERVER_ID;
    pkt->sid = sid;
    pkt->fnc = fnc;
    pkt->siz = siz;
    bool replied = cpnet_dispatch(pkt);
    if (replied && fnc != 24 && fnc != 29)
        assert(pkt->siz != 1);
    return replied;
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
    add_vfile("/D1", "NOTADIR.TXT", 0x11, 10, 0, 0, 0);
    assert(!cpnet_mount(2, "/D1/NOTADIR.TXT", false));
    assert(strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(2, "/MISSING", false));
    assert(!strstr(last_message_format, "Specify a directory."));
    assert(!cpnet_mount(CPNET_MAX_DRIVES, "/D1", false));

    cpnet_msg_t pkt = { 0 };
    assert(send_req(&pkt, 0xFF, 0xFF, 0));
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

    assert(send_req(&pkt, 0x12, 70, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 0x00);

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
    assert(pkt.msg[0] == 0xff);

    pkt.msg[0] = 1;
    assert(send_req(&pkt, 0xFE, 28, 0)); /* DRV_SETRO B: */
    assert(pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0xFE, 29, 0)); /* DRV_ROVEC */
    assert(pkt.siz == 1 && pkt.msg[0] == 0x02 && pkt.msg[1] == 0x00);

    pkt.msg[0] = 4; pkt.msg[1] = 0;
    assert(send_req(&pkt, 0xFE, 37, 1)); /* DRV_RESET C: leaves B: RO */
    assert(send_req(&pkt, 0xFE, 29, 0));
    assert(pkt.msg[0] == 0x02);

    assert(send_req(&pkt, 0xFE, 13, 0)); /* DRV_ALLRESET clears B: RO */
    assert(send_req(&pkt, 0xFE, 29, 0));
    assert(pkt.msg[0] == 0x00);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 31, 0)); /* DRV_DPB */
    assert(pkt.siz == 15 && pkt.msg[0] == 0x40 && pkt.msg[2] == 0x06 && pkt.msg[5] == 0xFF);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 27, 0)); /* DRV_ALLOCVEC (128B for 8K geom) */
    assert(pkt.siz == 127 && pkt.msg[0] == 0xf8); /* 4 dir blocks + 1 file block = 5 bits */

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 46, 0)); /* DRV_SPACE */
    assert(pkt.siz == 2);
    uint32_t free_recs = pkt.msg[0] | ((uint32_t)pkt.msg[1] << 8) | ((uint32_t)pkt.msg[2] << 16);
    assert(free_recs == (uint32_t)(1024 - 5) * 64u);

    pkt.msg[0] = 0;
    assert(send_req(&pkt, 0xFE, 101, 0)); /* F_DIRLBL */
    assert(pkt.siz == 0 && pkt.msg[0] == 0x21);

    assert(send_req(&pkt, 0xFE, 48, 0)); /* F_FLUSH */
    assert(pkt.msg[0] == 0x00);
    assert(send_req(&pkt, 0xFE, 98, 0)); /* F_FREEBLK */
    assert(pkt.msg[0] == 0x00);

    assert(send_req(&pkt, 0xFE, 105, 0)); /* S_GETTIME */
    assert(pkt.siz == 4);
#ifdef USE_RTC
    uint16_t days = (uint16_t)(pkt.msg[0] | ((uint16_t)pkt.msg[1] << 8));
    assert(days == fcb_cpm_days(2026, 12, 5));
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

    WORD fdate = (WORD)(((2026 - 1980) << 9) | (12 << 5) | 5);
    WORD ftime = (WORD)((14 << 11) | (25 << 5));
    add_vfile("/D2", "BETA.BIN", 0xB2, 128, 0, fdate, ftime);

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

    /* F_SFIRST / F_SNEXT normal 1-based drive, plus CP/NET 1.2 (0x3F) and 3.0 (0xBF) wildcard */
    f = make_fcb(1, "NEW.TXT");
    pkt.msg[0] = 0;
    pkt.msg[1] = 0;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00);

    /* CP/NET 1.2 wildcard dr=0x3F on drive B: (msg[0]=1) */
    f = make_fcb('?', "???????????");
    pkt.msg[0] = 1;
    pkt.msg[1] = 3;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00);
    pkt.msg[0] = 1; pkt.msg[1] = 3;
    assert(send_req(&pkt, 0xFE, 18, 1));
    assert(pkt.siz == 0 && pkt.msg[0] == 0xff);

    /* CP/NET 3.0 wildcard dr=0xBF on drive B: */
    f = make_fcb(0xbf, "???????????");
    pkt.msg[0] = 1;
    pkt.msg[1] = 5;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00);

    /* CP/M 3 DIR [FULL] scan: dr=0xBF with blank filename and ex=0xFF */
    memset(&f, 0, sizeof f);
    f.dr = 0xbf;
    memset(f.fn, ' ', sizeof f.fn);
    f.ex = 0xff;
    pkt.msg[0] = 0; /* drive A: (/D1 has NEW.TXT) */
    pkt.msg[1] = 0;
    memcpy(&pkt.msg[2], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 17, sizeof f + 1));
    assert(pkt.siz == sizeof(dir_t) && pkt.msg[0] == 0x00);
    bool saw_dir_entry = true;
    while (saw_dir_entry) {
        pkt.msg[0] = 0;
        pkt.msg[1] = 0;
        if (!send_req(&pkt, 0xFE, 18, 1) || pkt.msg[0] != 0x00)
            saw_dir_entry = false;
        else
            assert(pkt.siz == sizeof(dir_t));
    }

    /* F_TIMEDATE (102) on B:BETA.BIN -> al[8..15] == msg[25..32] */
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 102, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00);
    memcpy(&f, &pkt.msg[1], sizeof f);
    cpm_stamp_t upd;
    memcpy(&upd, &f.al[12], sizeof upd);
    assert(upd.days == fcb_cpm_days(2026, 12, 5) && upd.hour == 0x14 && upd.min == 0x25);

    /* F_ATTRIB, F_RENAME, F_DELETE */
    f = make_fcb(1, "NEW.TXT");
    f.fn[8] |= 0x80; /* R/O */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 30, sizeof f));
    assert(pkt.siz == sizeof f && pkt.msg[0] == 0x00 && (find_vfile("/D1/NEW.TXT")->attr & AM_RDO));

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

    /* Error policy checks: User != 0, R/O drive write, unmounted drive */
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 1; /* User 1 rejected */
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 15, sizeof f));
    assert(pkt.msg[0] == 0xff);

    pkt.msg[0] = 1; /* DRV_SETRO B: */
    assert(send_req(&pkt, 0xFE, 28, 0));
    f = make_fcb(2, "BETA.BIN");
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 21, sizeof f + RECSIZ));
    assert(pkt.msg[0] == 0xff);

    f = make_fcb(4, "BETA.BIN"); /* D: unmounted */
    pkt.msg[0] = 0;
    memcpy(&pkt.msg[1], &f, sizeof f);
    assert(send_req(&pkt, 0xFE, 15, sizeof f));
    assert(pkt.msg[0] == 0xff);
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
}

static void test_z8c_net_dma_control(void)
{
    reset_env();
    memset(dma_guest, 0, sizeof dma_guest);

    /* Mount drive 0 to "/D1" via DMA_CMD_NET_MOUNT */
    strcpy((char*)(dma_guest + 0x2000), "/D1");
    cpnet_mount_mailbox_t mb = { .drive = 0, .flags = 0, .pathaddr = 0x2000 };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK);

    /* Query drive 0 via DMA_CMD_NET_INFO */
    mb = (cpnet_mount_mailbox_t){ .drive = 0, .maxlen = 40, .pathaddr = 0x2100 };
    cpnet_dma_info(&mb);
    assert(mb.status == FR_OK && mb.flags == CPNET_MOUNTED);
    assert(strcmp((char*)(dma_guest + 0x2100), "/D1") == 0);

    /* Relative chdir-style mount on already-mounted drive 0 ("SUB" -> "/D1/SUB") */
    strcpy((char*)(dma_guest + 0x2000), "SUB");
    mb = (cpnet_mount_mailbox_t){ .drive = 0, .flags = CPNET_RO, .pathaddr = 0x2000 };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK);

    mb = (cpnet_mount_mailbox_t){ .drive = 0, .maxlen = 40, .pathaddr = 0x2100 };
    cpnet_dma_info(&mb);
    assert(mb.status == FR_OK && mb.flags == (CPNET_MOUNTED | CPNET_RO));
    assert(strcmp((char*)(dma_guest + 0x2100), "/D1/SUB") == 0);

    /* ".." relative navigation on drive 0 ("/D1/SUB" -> "/D1", then ".." -> "/") */
    strcpy((char*)(dma_guest + 0x2000), "..");
    mb = (cpnet_mount_mailbox_t){ .drive = 0, .pathaddr = 0x2000 };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK && strcmp(cpnet_get_drive(0)->root, "/D1") == 0);

    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK && strcmp(cpnet_get_drive(0)->root, "/") == 0);

    /* Query unmounted drive 3 */
    dma_guest[0x2100] = 'X';
    mb = (cpnet_mount_mailbox_t){ .drive = 3, .maxlen = 40, .pathaddr = 0x2100 };
    cpnet_dma_info(&mb);
    assert(mb.status == FR_OK && mb.flags == 0 && dma_guest[0x2100] == '\0');

    /* Unmount drive 0, then mount 0 & 1 and unmount all (0xFF) */
    mb = (cpnet_mount_mailbox_t){ .drive = 0, .flags = CPNET_UNMOUNT };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK && cpnet_get_drive(0) == NULL);

    assert(cpnet_mount(0, "/D1", false) && cpnet_mount(1, "/D2", false));
    mb = (cpnet_mount_mailbox_t){ .drive = 0xFF, .flags = CPNET_UNMOUNT };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_OK && cpnet_get_drive(0) == NULL && cpnet_get_drive(1) == NULL);

    /* Error cases: invalid drive, too-small buffer, 64K wrap */
    mb = (cpnet_mount_mailbox_t){ .drive = 8 };
    cpnet_dma_mount(&mb);
    assert(mb.status == FR_INVALID_DRIVE);
    cpnet_dma_info(&mb);
    assert(mb.status == FR_INVALID_DRIVE);

    assert(cpnet_mount(0, "/D1/SUB", false));
    mb = (cpnet_mount_mailbox_t){ .drive = 0, .maxlen = 4, .pathaddr = 0x2100 };
    cpnet_dma_info(&mb);
    assert(mb.status == FR_INVALID_PARAMETER);

    mb = (cpnet_mount_mailbox_t){ .drive = 0, .maxlen = 32, .pathaddr = 0xFFF0 };
    cpnet_dma_info(&mb);
    assert(mb.status == FR_INVALID_PARAMETER);
}

int main(void)
{
    test_session_and_meta();
    test_file_lifecycle_and_cpm3();
    test_dma_transport();
    test_z8c_net_dma_control();
    return 0;
}
