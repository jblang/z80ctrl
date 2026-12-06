#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "disk.h"
#include "diskimg.h"
#include "ff.h"
#include "hdisk.h"

enum { MAILBOX = 0xF000, DATA_BUF = 0x8000 };

static uint8_t guest[0x10000];
void (*dma_function)(void);

void z8csys_get_info(z8c_sys_mailbox_t* mb)
{
    mb->status = 0;
    mb->features = Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_SCTIM | Z8C_SYS_FEAT_WBWRTC;
    mb->clkdiv = 2;
    mb->base_clkdiv = 2;
    mb->cpukhz = 10000u;
    mb->uart_baud[0] = 0x19;
    mb->uart_baud[1] = 0x19;
    mb->nvram_size = 31;
    mb->reserved = 0;
}

void z8csys_set_clkdiv(z8c_sys_mailbox_t* mb)
{
    mb->cpukhz = (uint16_t)(20000u / mb->clkdiv);
    mb->status = mb->clkdiv >= 2 ? 0 : 2;
}

void z8csys_set_baud(z8c_baud_mailbox_t* mb)
{
    mb->status = (mb->uart <= 1) ? 0 : 2;
}

void z8cwrtc_get_time(z8c_rtc_mailbox_t* mb)
{
    mb->status = 0;
    mb->bcd[0] = 0x26;
    mb->bcd[1] = 0x12;
    mb->bcd[2] = 0x05;
    mb->bcd[3] = 0x09;
    mb->bcd[4] = 0x55;
    mb->bcd[5] = 0x00;
    mb->bcd[6] = 0x06;
    mb->nvram_size = 31;
}

void z8cwrtc_set_time(z8c_rtc_mailbox_t* mb)
{
    mb->nvram_size = 31;
    mb->status = 0;
}

static uint8_t mock_nvram[31];

void z8cwrtc_nvram_read(z8c_nvram_mailbox_t* mb)
{
    mb->size = 31;
    if (mb->index >= 31) {
        mb->status = 2;
        mb->value = 0xff;
    } else {
        mb->status = 0;
        mb->value = mock_nvram[mb->index];
    }
}

void z8cwrtc_nvram_write(z8c_nvram_mailbox_t* mb)
{
    mb->size = 31;
    if (mb->index >= 31) {
        mb->status = 2;
    } else {
        mb->status = 0;
        mock_nvram[mb->index] = mb->value;
    }
}

typedef struct {
    const char* name;
    uint8_t* data;
    uint32_t size;
    uint8_t present;
    uint8_t deny_write;
} mock_vfile_t;

#define MAX_VFILES 16
static mock_vfile_t vfiles[MAX_VFILES];
static unsigned sync_calls;
static FRESULT force_sync_err;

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

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    mem_write(addr & 0xFFFFu, buf, len);
}

void mem_write_banked_P(uint32_t addr, const void* buf, uint32_t len)
{
    mem_write_banked(addr, buf, len);
}

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    (void)stream;
    (void)put;
    (void)get;
    (void)mode;
}

void fdev_set_udata(FILE* stream, void* data) { (void)stream; (void)data; }
void* fdev_get_udata(FILE* stream) { (void)stream; return NULL; }

static mock_vfile_t* find_vfile(const char* name)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (vfiles[i].present && strcmp(vfiles[i].name, name) == 0)
            return &vfiles[i];
    }
    return NULL;
}

static mock_vfile_t* file_from_fil(FIL* fp)
{
    assert(fp->obj.sclust >= 1 && fp->obj.sclust <= MAX_VFILES);
    mock_vfile_t* vf = &vfiles[fp->obj.sclust - 1];
    assert(vf->present);
    return vf;
}

static void add_vfile_bytes(const char* name, const uint8_t* data, uint32_t size, uint8_t deny_write)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (!vfiles[i].present) {
            vfiles[i].name = name;
            vfiles[i].size = size;
            vfiles[i].present = 1;
            vfiles[i].deny_write = deny_write;
            vfiles[i].data = data ? malloc(size ? size : 1) : calloc(size ? size : 1, 1);
            if (data && size)
                memcpy(vfiles[i].data, data, size);
            return;
        }
    }
    assert(0);
}

static void add_vfile_text(const char* name, const char* text)
{
    add_vfile_bytes(name, (const uint8_t*)text, (uint32_t)strlen(text), 1);
}

static void reset_vfiles(void)
{
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++)
        diskimg_unmount(u);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_vfile_t){ 0 };
    }
    memset(guest, 0, sizeof guest);
    sync_calls = 0;
    force_sync_err = FR_OK;
    dma_function = NULL;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    mock_vfile_t* vf = find_vfile(path);
    if (!vf)
        return FR_NO_FILE;
    if ((mode & FA_WRITE) && vf->deny_write)
        return FR_DENIED;
    memset(fp, 0, sizeof *fp);
    fp->obj.sclust = (DWORD)((vf - vfiles) + 1);
    fp->obj.objsize = vf->size;
    fp->fptr = 0;
    return FR_OK;
}

FRESULT f_close(FIL* fp)
{
    file_from_fil(fp);
    fp->obj.sclust = 0;
    return FR_OK;
}

FRESULT f_lseek(FIL* fp, FSIZE_t ofs)
{
    mock_vfile_t* vf = file_from_fil(fp);
    if (ofs > vf->size)
        return FR_INVALID_PARAMETER;
    fp->fptr = ofs;
    return FR_OK;
}

FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    mock_vfile_t* vf = file_from_fil(fp);
    FSIZE_t rem = fp->fptr < vf->size ? vf->size - fp->fptr : 0;
    *br = btr < rem ? btr : (UINT)rem;
    if (*br > 0) {
        memcpy(buff, vf->data + fp->fptr, *br);
        fp->fptr += *br;
    }
    return FR_OK;
}

FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw)
{
    mock_vfile_t* vf = file_from_fil(fp);
    if (vf->deny_write)
        return FR_DENIED;
    assert(fp->fptr + btw <= vf->size);
    memcpy(vf->data + fp->fptr, buff, btw);
    fp->fptr += btw;
    *bw = btw;
    return FR_OK;
}

FRESULT f_sync(FIL* fp)
{
    file_from_fil(fp);
    sync_calls++;
    return force_sync_err;
}

static void exec_hdisk(uint8_t cmd, hdisk_mailbox_t* mb)
{
    assert(hdisk_dma_reset() == HDISK_MAGIC);
    mem_write(MAILBOX, mb, sizeof *mb);
    hdisk_dma_command((uint8_t)(MAILBOX & 0xFF));
    hdisk_dma_command((uint8_t)(MAILBOX >> 8));
    hdisk_dma_command(cmd);
    assert(dma_function != NULL);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, mb, sizeof *mb);
}

static void test_disks_cfg_and_rw(void)
{
    reset_vfiles();

    add_vfile_text(
        "/ROMWBW/DISKS.CFG",
        "# RomWBW disks configuration\r\n"
        "; comment line\r\n"
        "0 hd0.img\r\n"
        "2 /ABS/RO.IMG RO\r\n"
        "fd720.img\n"
        "3 /SKIP_CLI.IMG\n"
        "hd_large.img" /* EOF without newline */
    );
    add_vfile_bytes("/ROMWBW/hd0.img", NULL, 1024 * 512UL, 0);
    add_vfile_bytes("/ABS/RO.IMG", NULL, 20000UL * 512UL, 0);
    add_vfile_bytes("/ROMWBW/fd720.img", NULL, 737280UL, 0);
    add_vfile_bytes("/CLI/RAW.IMG", NULL, 16 * 512UL, 0);
    add_vfile_bytes("/SKIP_CLI.IMG", NULL, 16 * 512UL, 0);
    add_vfile_bytes("/ROMWBW/hd_large.img", NULL, 16641UL * 512UL, 1);

    /* Mount CLI slot 3 before INIT and verify DISKS.CFG preserves it. */
    assert(drive_mount(3, "/CLI/RAW.IMG"));

    hdisk_mailbox_t mb = { 0 };
    exec_hdisk(HDISK_CMD_INIT, &mb);
    assert(mb.status == HDISK_ST_OK);
    /* Units 0, 1 (fd720), 2 (RO.IMG), 3 (CLI RAW.IMG), 4 (hd_large) */
    assert(mb.flags == ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4)));

    /* Unit 0: single-slice HD */
    mb = (hdisk_mailbox_t){ .unit = 0 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(mb.lba == 1024 && mb.media_id == DISKIMG_MID_HD && mb.dev_attr == 0x00 && mb.spt == 16);
    assert(mb.flags == HDISK_FLAG_FROM_CFG);

    /* Unit 1: 720K floppy (sequentially assigned after unit 0) */
    mb = (hdisk_mailbox_t){ .unit = 1 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(mb.lba == 1440 && mb.media_id == DISKIMG_MID_FD720 && mb.dev_attr == 0x80 && mb.spt == 9);

    /* Unit 2: multi-slice HD with RO option */
    mb = (hdisk_mailbox_t){ .unit = 2 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(mb.lba == 20000 && mb.media_id == DISKIMG_MID_HD && mb.dev_attr == 0x20 && mb.spt == 16);
    assert(mb.flags == (HDISK_FLAG_RO | HDISK_FLAG_FROM_CFG));

    /* Unit 3: CLI mount was NOT overwritten by DISKS.CFG */
    mb = (hdisk_mailbox_t){ .unit = 3 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK && mb.lba == 16 && mb.flags == 0);

    /* Unit 4: FR_DENIED on RW open falls back to RO */
    mb = (hdisk_mailbox_t){ .unit = 4 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK && mb.lba == 16641 && mb.dev_attr == 0x20);
    assert(mb.flags == (HDISK_FLAG_RO | HDISK_FLAG_FROM_CFG));

    /* Unit 7: unmounted */
    mb = (hdisk_mailbox_t){ .unit = 7 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_NOMEDIA && mb.media_id == DISKIMG_MID_NONE);

    /* Read/Write round-trip + LBA bit 31 masking + f_sync check */
    uint8_t pattern[512];
    for (unsigned i = 0; i < 512; i++)
        pattern[i] = (uint8_t)(i ^ 0xA5);
    mem_write(DATA_BUF, pattern, 512);
    mb = (hdisk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_hdisk(HDISK_CMD_WRITE, &mb);
    assert(mb.status == HDISK_ST_OK && sync_calls == 1);

    memset(guest + DATA_BUF, 0, 512);
    mb = (hdisk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_hdisk(HDISK_CMD_READ, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(memcmp(guest + DATA_BUF, pattern, 512) == 0);

    /* Error cases: RO, LBA out of range, bufaddr > 0xFE00, nomedia */
    mb = (hdisk_mailbox_t){ .unit = 2, .bufaddr = DATA_BUF, .lba = 0 };
    exec_hdisk(HDISK_CMD_WRITE, &mb);
    assert(mb.status == HDISK_ST_RO);

    mb = (hdisk_mailbox_t){ .unit = 4, .bufaddr = DATA_BUF, .lba = 0 };
    exec_hdisk(HDISK_CMD_WRITE, &mb);
    assert(mb.status == HDISK_ST_RO);

    mb = (hdisk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 1024 };
    exec_hdisk(HDISK_CMD_READ, &mb);
    assert(mb.status == HDISK_ST_RANGE);

    mb = (hdisk_mailbox_t){ .unit = 0, .bufaddr = 0xFE01, .lba = 0 };
    exec_hdisk(HDISK_CMD_READ, &mb);
    assert(mb.status == HDISK_ST_RANGE);

    mb = (hdisk_mailbox_t){ .unit = 7, .bufaddr = DATA_BUF, .lba = 0 };
    exec_hdisk(HDISK_CMD_READ, &mb);
    assert(mb.status == HDISK_ST_NOMEDIA);

    /* Cross-interface flush: dirty 88-DISK cache on unit 3 flushes before hdisk read. */
    drive_select(3);
    drive_control(0x04); /* C_LOAD_BM */
    assert(drive_sector() == 0);
    drive_control(0x80); /* C_WRITE_BM */
    drive_write(0xDE);
    drive_write(0xAD);
    mb = (hdisk_mailbox_t){ .unit = 3, .bufaddr = DATA_BUF, .lba = 0 };
    exec_hdisk(HDISK_CMD_READ, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(guest[DATA_BUF] == 0xDE && guest[DATA_BUF + 1] == 0xAD);
    drive_select(0xFF);

    /* Re-INIT unmounts from_cfg slots only, preserving CLI unit 3. */
    vfiles[0].present = 0; /* Remove DISKS.CFG (already closed) to test fallback. */
    exec_hdisk(HDISK_CMD_INIT, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(mb.flags == (1u << 3));

    reset_vfiles();
}

static void test_floppy_sizes_and_fallback(void)
{
    reset_vfiles();

    static const struct {
        const char* path;
        uint32_t size;
        uint8_t mid;
        uint8_t spt;
    } floppies[] = {
        { "/ROMWBW/HD0.IMG", 368640UL,  DISKIMG_MID_FD360, 9 },
        { "/ROMWBW/HD1.IMG", 737280UL,  DISKIMG_MID_FD720, 9 },
        { "/ROMWBW/HD2.IMG", 1182720UL, DISKIMG_MID_FD111, 15 },
        { "/ROMWBW/HD3.IMG", 1228800UL, DISKIMG_MID_FD120, 15 },
    };

    for (unsigned i = 0; i < 4; i++)
        add_vfile_bytes(floppies[i].path, NULL, floppies[i].size, 0);

    hdisk_mailbox_t mb = { 0 };
    exec_hdisk(HDISK_CMD_INIT, &mb);
    assert(mb.status == HDISK_ST_OK && mb.flags == 0x0F);

    for (unsigned i = 0; i < 4; i++) {
        mb = (hdisk_mailbox_t){ .unit = (uint8_t)i };
        exec_hdisk(HDISK_CMD_INFO, &mb);
        assert(mb.status == HDISK_ST_OK);
        assert(mb.lba == floppies[i].size / 512UL);
        assert(mb.media_id == floppies[i].mid);
        assert(mb.dev_attr == 0x80);
        assert(mb.spt == floppies[i].spt);
    }

    /* Also test 1.44M floppy detection via direct mount. */
    add_vfile_bytes("/ROMWBW/fd144.img", NULL, 1474560UL, 0);
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", DISKIMG_MNT_QUIET));
    mb = (hdisk_mailbox_t){ .unit = 4 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_OK);
    assert(mb.lba == 2880 && mb.media_id == DISKIMG_MID_FD144 && mb.dev_attr == 0x80 && mb.spt == 18);

    /* SIMH 137-byte image (254 * 32 * 137, header 0xE5 x3) is NOT misdetected as 512B HD in Phase 1. */
    add_vfile_bytes("/ROMWBW/simh.dsk", NULL, 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xE5, 3);
    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", DISKIMG_MNT_QUIET));
    mb = (hdisk_mailbox_t){ .unit = 5 };
    exec_hdisk(HDISK_CMD_INFO, &mb);
    assert(mb.status == HDISK_ST_NOMEDIA);

    reset_vfiles();
}

static void test_sys_and_rtc_routing(void)
{
    z8c_sys_mailbox_t sys = { .status = 0xff };
    assert(hdisk_dma_reset() == HDISK_MAGIC);
    mem_write(MAILBOX, &sys, sizeof sys);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_SYS_INFO);
    assert(dma_function != NULL);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &sys, sizeof sys);
    assert(sys.status == 0 && sys.cpukhz == 10000u && sys.nvram_size == 31);

    sys.clkdiv = 4;
    mem_write(MAILBOX, &sys, sizeof sys);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_SYS_SET_CLKDIV);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &sys, sizeof sys);
    assert(sys.status == 0 && sys.cpukhz == 5000u);

    z8c_baud_mailbox_t bmb = { .status = 0xff, .uart = 1, .baud_code = 0x07 };
    mem_write(MAILBOX, &bmb, sizeof bmb);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_SYS_SET_BAUD);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &bmb, sizeof bmb);
    assert(bmb.status == 0 && bmb.baud_code == 0x07);

    z8c_rtc_mailbox_t rmb = { .status = 0xff };
    mem_write(MAILBOX, &rmb, sizeof rmb);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_RTC_GET_TIME);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &rmb, sizeof rmb);
    assert(rmb.status == 0 && rmb.bcd[0] == 0x26 && rmb.nvram_size == 31);

    rmb.status = 0xff;
    mem_write(MAILBOX, &rmb, sizeof rmb);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_RTC_SET_TIME);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &rmb, sizeof rmb);
    assert(rmb.status == 0);

    z8c_nvram_mailbox_t nmb = { .status = 0xff, .index = 3, .value = 0xA5 };
    mem_write(MAILBOX, &nmb, sizeof nmb);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_RTC_NVRAM_WRITE);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &nmb, sizeof nmb);
    assert(nmb.status == 0);

    nmb = (z8c_nvram_mailbox_t){ .status = 0xff, .index = 3 };
    mem_write(MAILBOX, &nmb, sizeof nmb);
    hdisk_dma_command(MAILBOX & 0xFF);
    hdisk_dma_command(MAILBOX >> 8);
    hdisk_dma_command(Z8C_CMD_RTC_NVRAM_READ);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &nmb, sizeof nmb);
    assert(nmb.status == 0 && nmb.value == 0xA5);
}

int main(void)
{
    test_disks_cfg_and_rw();
    test_floppy_sizes_and_fallback();
    test_sys_and_rtc_routing();
    return 0;
}
