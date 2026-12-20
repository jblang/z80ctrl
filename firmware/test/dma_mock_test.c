#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "control.h"
#include "cpnet.h"
#include "floppy.h"
#include "fat.h"
#include "diskimg.h"
#include "diskio.h"
#include "ff.h"
#include "rtc.h"
#include "acia.h"
#include "emulation_config.h"
#include "dma.h"
#include "io.h"

enum { DATA_BUF = 0x8000 };

static uint8_t guest[0x10000];
void (*dma_function)(void);
uint8_t dma_pending;
volatile uint8_t SREG;

static uint8_t mock_clkdiv = 2;
static unsigned clk_runs, uart_flushes, sync_calls, seek_calls, disk_sync_calls;
static uint8_t last_uart = 0xff, reject_baud, last_fat_cmd;
static unsigned bdos_calls;
static uint32_t last_baud;
static uint32_t configured_baud[2] = {115200, 115200};
static FRESULT force_sync_err;
static DRESULT force_disk_sync_err;
static FATFS mock_fs = { .pdrv = 0 };
#if FF_USE_FASTSEEK
static FRESULT map_result;
#endif
static bool fail_image_probe;

uint8_t get_clkdiv(void) { return mock_clkdiv; }
void set_clkdiv(uint8_t div) { mock_clkdiv = div; }
void clk_run(void) { clk_runs++; }
void uart_flush(void) { uart_flushes++; }
uint8_t uart_init(uint8_t uart, uint32_t baud)
{
    last_uart = uart;
    last_baud = baud;
    if (reject_baud)
        return 0;
    configured_baud[uart] = baud;
    return 1;
}

uint32_t uart_get_baud(uint8_t uart) { return configured_baud[uart]; }

#if FEAT_RTC
static rtc_time_t mock_date = {
    .year = 0x26, .month = 0x12, .day = 0x05, .hour = 0x14,
    .minute = 0x32, .second = 0x45, .weekday = 0x06,
};
static uint8_t mock_nvram[31];

void rtc_get(rtc_time_t* date) { *date = mock_date; }
void rtc_set(const rtc_time_t* date) { mock_date = *date; }
uint8_t rtc_nvram_size(void) { return sizeof mock_nvram; }
uint8_t rtc_nvram_read(uint8_t idx) { return idx < sizeof mock_nvram ? mock_nvram[idx] : 0xff; }
void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx < sizeof mock_nvram)
        mock_nvram[idx] = value;
}
#endif

static uint8_t mock_iowait_mask = IOWAIT_ALL;
bool iorq_port_enabled(uint8_t port)
{
    return (mock_iowait_mask & (uint8_t)(1u << (port >> 6))) != 0;
}
uint8_t acia_routes(void) { return 9; }
void fat_execute(uint16_t addr, uint8_t cmd) { assert(addr == dma_mailbox_address()); last_fat_cmd = cmd; }
void bdos_execute(uint16_t addr) { assert(addr == dma_mailbox_address()); ++bdos_calls; }


typedef struct {
    const char* name;
    uint8_t* data;
    uint32_t size;
    uint8_t present;
    uint8_t deny_write;
} mock_vfile_t;

#define MAX_VFILES 16
static mock_vfile_t vfiles[MAX_VFILES];
static unsigned mailbox_bytes_read, mailbox_bytes_written;

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    if (addr - dma_mailbox_address() < DMA_MAILBOX_SIZE)
        mailbox_bytes_read += len;
    memcpy(buf, guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    if (addr - dma_mailbox_address() < DMA_MAILBOX_SIZE)
        mailbox_bytes_written += len;
    memcpy(guest + addr, buf, len);
}

void mem_write_P(uint32_t addr, const void* buf, uint32_t len) { mem_write(addr, buf, len); }
void mem_write_banked(uint32_t addr, const void* buf, uint32_t len) { mem_write(addr & 0xFFFFu, buf, len); }
void mem_write_banked_P(uint32_t addr, const void* buf, uint32_t len) { mem_write_banked(addr, buf, len); }
int printf_P(const char* format, ...) { (void)format; return 0; }
void fdev_setup_stream(FILE* s, int (*p)(char, FILE*), int (*g)(FILE*), int m)
{
    (void)s; (void)p; (void)g; (void)m;
}
void fdev_set_udata(FILE* s, void* d) { (void)s; (void)d; }
void* fdev_get_udata(FILE* s) { (void)s; return NULL; }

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

static void reset_vfiles(void)
{
#if FEAT_DISK_IMAGES
    for (uint8_t u = 0; u < DISKIMG_NUM_DRIVES; u++)
        diskimg_unmount(u);
#endif
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_vfile_t){ 0 };
    }
    memset(guest, 0, sizeof guest);
    sync_calls = 0;
    disk_sync_calls = 0;
    seek_calls = 0;
    force_sync_err = FR_OK;
    force_disk_sync_err = RES_OK;
    dma_function = NULL;
    DMA_PENDING_CLEAR();
}

FRESULT fat_guard_mutation(const char* path, bool close_cpmfs)
{
    assert(close_cpmfs);
    return FR_OK;
}

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    mock_vfile_t* vf = find_vfile(path);
    if (!vf)
        return FR_NO_FILE;
    if ((mode & FA_WRITE) && vf->deny_write)
        return FR_DENIED;
    memset(fp, 0, sizeof *fp);
    fp->obj.fs = &mock_fs;
    fp->obj.sclust = (DWORD)((vf - vfiles) + 1);
    fp->obj.objsize = vf->size;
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
#if FF_USE_FASTSEEK
    if (ofs == CREATE_LINKMAP) {
        assert(fp->cltbl && fp->cltbl[0] == 6);
        fp->cltbl[0] = map_result == FR_NOT_ENOUGH_CORE ? 8 : 4;
        return map_result;
    }
#endif
    seek_calls++;
    mock_vfile_t* vf = file_from_fil(fp);
    if (ofs > vf->size)
        return FR_INVALID_PARAMETER;
    fp->fptr = ofs;
    return FR_OK;
}

FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    if (fail_image_probe && btr == 3) {
        *br = 0;
        return FR_DISK_ERR;
    }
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

DRESULT disk_sync(BYTE pdrv)
{
    if (pdrv != 0)
        return RES_PARERR;
    disk_sync_calls++;
    return force_disk_sync_err;
}

static void exec_dma_raw(uint8_t cmd, void* mb, size_t sz)
{
    mem_write(dma_mailbox_address(), mb, (uint32_t)sz);
    dma_command(cmd);
    assert(dma_function != NULL && DMA_PENDING_GET());
    mailbox_bytes_read = mailbox_bytes_written = 0;
    dma_function();
    dma_function = NULL;
    DMA_PENDING_CLEAR();
    if (cmd == DMA_CMD_DISK_READ || cmd == DMA_CMD_DISK_WRITE) {
        assert(mailbox_bytes_read == (FEAT_ROMWBW ? 8 : 0));
        assert(mailbox_bytes_written == 1);
    } else if (cmd == DMA_CMD_SPI_XFER) {
        assert(mailbox_bytes_read == 7 && mailbox_bytes_written == 1);
    } else if (cmd == DMA_CMD_SYS_INFO || cmd == DMA_CMD_SYS_GET_TIMER || cmd == DMA_CMD_RTC_GET_TIME) {
        assert(mailbox_bytes_read == 0 && mailbox_bytes_written == sz);
    }
    mem_read(dma_mailbox_address(), mb, (uint32_t)sz);
}

static void exec_disk(uint8_t cmd, dma_disk_mailbox_t* mb)
{
    exec_dma_raw(cmd, mb, sizeof *mb);
}

#if FEAT_ROMWBW
static void test_numbered_images_and_rw(void)
{
    reset_vfiles();

    /* An old card may still have a config file pointing at another image. */
    static const uint8_t old_config[] = "0 /CLI/RAW.IMG\n";
    add_vfile_bytes("/ROMWBW/DISKS.CFG", old_config, sizeof old_config - 1, 1);
    add_vfile_bytes("/ROMWBW/HD0.IMG", NULL, 1024 * 512UL, 0);
    add_vfile_bytes("/ROMWBW/HD1.IMG", NULL, 737280UL, 0);
    add_vfile_bytes("/ROMWBW/HD2.IMG", NULL, 20000UL * 512UL, 1);
    add_vfile_bytes("/ROMWBW/HD3.IMG", NULL, 8 * 512UL, 0);
    add_vfile_bytes("/CLI/RAW.IMG", NULL, 16 * 512UL, 0);
    add_vfile_bytes("/ROMWBW/HD7.IMG", NULL, 16641UL * 512UL, 1);
    add_vfile_bytes("/ROMWBW/HD6.IMG", NULL, DISKIMG_RAW137_77_BYTES, 0);

    assert(diskimg_mount(3, "/CLI/RAW.IMG", 0));

    dma_disk_mailbox_t mb = { 0 };
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK);
    assert(mb.flags == ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 7)));

    mb = (dma_disk_mailbox_t){ .unit = 0 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 1024 && mb.media_id == DISKIMG_MID_HD);
    assert(mb.dev_attr == 0x00 && mb.spt == 16 && mb.flags == DMA_DISK_FLAG_AUTO);

    mb = (dma_disk_mailbox_t){ .unit = 1 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 1440 && mb.media_id == DISKIMG_MID_FD720);
    assert(mb.dev_attr == 0x80 && mb.spt == 9);

    mb = (dma_disk_mailbox_t){ .unit = 2 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 20000 && mb.dev_attr == 0x20);
    assert(mb.flags == (DMA_DISK_FLAG_RO | DMA_DISK_FLAG_AUTO));

    mb = (dma_disk_mailbox_t){ .unit = 3 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 16 && mb.flags == 0);

    mb = (dma_disk_mailbox_t){ .unit = 7 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 16641 && mb.dev_attr == 0x20);
    assert(mb.flags == (DMA_DISK_FLAG_RO | DMA_DISK_FLAG_AUTO));

    mb = (dma_disk_mailbox_t){ .unit = 5 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA && mb.media_id == DISKIMG_MID_NONE);

    uint8_t pattern[512];
    for (unsigned i = 0; i < 512; i++)
        pattern[i] = (uint8_t)(i ^ 0xA5);
    mem_write(DATA_BUF, pattern, 512);
    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_OK && disk_sync_calls == 1 && sync_calls == 0);
    force_disk_sync_err = RES_ERROR;
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_IO && disk_sync_calls == 2 && sync_calls == 0);
    force_disk_sync_err = RES_OK;

    memset(guest + DATA_BUF, 0, 512);
    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_OK && memcmp(guest + DATA_BUF, pattern, 512) == 0);

    mb = (dma_disk_mailbox_t){ .unit = 2, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_RO);

    mb = (dma_disk_mailbox_t){ .unit = 7, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_RO);

    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 1024 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_RANGE);

    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DMA_MAILBOX_ADDR - 511, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_RANGE);
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_RANGE && disk_sync_calls == 2);
    mb.bufaddr = DMA_MAILBOX_ADDR - DISKIMG_BLOCK_SIZE;
    mb.lba = 5;
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_OK && !memcmp(guest + mb.bufaddr, pattern, sizeof pattern));

    mb = (dma_disk_mailbox_t){ .unit = 5, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

#if FEAT_SIMH_FLOPPY
    /* A read-only block image must never acquire dirty 88-DISK data. */
    floppy_select(2);
    floppy_control(0x04);
    assert(floppy_sector() == 0);
    floppy_control(0x80);
    assert(floppy_status() & 1);
    floppy_write(0x42);
    assert(diskimg_read_block(2, 0, guest + DATA_BUF) == DISKIMG_OK);
    assert(guest[DATA_BUF] == 0);
    /* A rescan closes and replaces automatic mounts without a port select. */
    assert(diskimg_init() & (1u << 2));
    assert(floppy_status() == 0xa5 && floppy_read() == 0xff);
    floppy_select(0xff);
    assert(floppy_status() == 0xff);

    /* Cross-interface flush: dirty 88-DISK cache on unit 3 flushes before block read. */
    floppy_select(3);
    floppy_control(0x04);
    assert(floppy_sector() == 0);
    floppy_control(0x80);
    floppy_write(0xDE);
    floppy_write(0xAD);
    assert(diskimg_read_block(0, 0, guest + DATA_BUF) == DISKIMG_OK);
    assert(!(floppy_status() & 1) && find_vfile("/CLI/RAW.IMG")->data[0] == 0);
    mb = (dma_disk_mailbox_t){ .unit = 3, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_OK && guest[DATA_BUF] == 0xDE && guest[DATA_BUF + 1] == 0xAD);
    assert(floppy_read() == 0xDE);
    assert(diskimg_write_block(3, 0, pattern) == DISKIMG_OK);
    assert(floppy_read() == pattern[0] && floppy_read() == pattern[1]);
    floppy_select(0xFF);
#endif

    /* Remove HD0's directory name, move HD7 to the gap, and release the manual override. */
    find_vfile("/ROMWBW/HD0.IMG")->name = "/OLD.IMG";
    find_vfile("/ROMWBW/HD7.IMG")->name = "/ROMWBW/HD5.IMG";
    assert(!diskimg_is_mounted(6));
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK && mb.flags == ((1u << 1) | (1u << 2) | (1u << 3) | (1u << 5)));
    mb.unit = 3;
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 16 && mb.flags == 0);

    assert(diskimg_unmount(3) == FR_OK);
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK && (mb.flags & (1u << 3)));
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 8 && mb.flags == DMA_DISK_FLAG_AUTO);

    reset_vfiles();
}

#if FF_USE_FASTSEEK
static void test_image_maps(void)
{
    reset_vfiles();
    add_vfile_bytes("/ONE.IMG", NULL, 4 * DISKIMG_BLOCK_SIZE, 0);
    add_vfile_bytes("/TWO.IMG", NULL, 4 * DISKIMG_BLOCK_SIZE, 1);
    assert(diskimg_mount(0, "/ONE.IMG", 0));
    assert(diskimg_mount(1, "/TWO.IMG", 0));
    const FIL* one = &diskimg_get(0)->fp;
    const FIL* two = &diskimg_get(1)->fp;
    assert(one->cltbl && two->cltbl && one->cltbl != two->cltbl);
    uint8_t block[DISKIMG_BLOCK_SIZE] = { 0x42 };
    assert(diskimg_write_block(0, 3, block) == DISKIMG_OK && disk_sync_calls == 1 && sync_calls == 0);
    assert(diskimg_write_block(1, 3, block) == DISKIMG_ERR_RO);

    map_result = FR_NOT_ENOUGH_CORE;
    assert(diskimg_mount(0, "/ONE.IMG", 0));
    assert(!one->cltbl && two->cltbl);
    block[0] = 0;
    assert(diskimg_read_block(0, 3, block) == DISKIMG_OK && block[0] == 0x42);
    map_result = FR_DISK_ERR;
    assert(!diskimg_mount(0, "/ONE.IMG", DISKIMG_MNT_AUTO));
    assert(!diskimg_is_mounted(0) && !one->cltbl);
    map_result = FR_OK;
    assert(diskimg_mount(0, "/ONE.IMG", 0) && one->cltbl);
    reset_vfiles();
}
#endif

static void test_sequential_block_io(void)
{
    reset_vfiles();
    add_vfile_bytes("/SEQ.IMG", NULL, 4 * DISKIMG_BLOCK_SIZE, 0);
    assert(diskimg_mount(0, "/SEQ.IMG", 0));
    uint8_t block[DISKIMG_BLOCK_SIZE] = { 0x5a };
    assert(diskimg_write_block(0, 0, block) == DISKIMG_OK);
    block[0] = 0xa5;
    assert(diskimg_write_block(0, 1, block) == DISKIMG_OK);
    assert(!seek_calls && disk_sync_calls == 2 && sync_calls == 0);

    assert(diskimg_read_block(0, 0, block) == DISKIMG_OK && block[0] == 0x5a);
    assert(seek_calls == 1);
    assert(diskimg_read_block(0, 0x80000001UL, block) == DISKIMG_OK && block[0] == 0xa5);
    assert(seek_calls == 1);
    assert(diskimg_read_block(0, 3, block) == DISKIMG_OK && block[0] == 0);
    assert(seek_calls == 2);
    reset_vfiles();
}

static void test_floppy_sizes(void)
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

    dma_disk_mailbox_t mb = { 0 };
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK && mb.flags == 0x0F);

    for (unsigned i = 0; i < 4; i++) {
        mb = (dma_disk_mailbox_t){ .unit = (uint8_t)i };
        exec_disk(DMA_CMD_DISK_INFO, &mb);
        assert(mb.status == DMA_ST_OK);
        assert(mb.lba == floppies[i].size / 512UL);
        assert(mb.media_id == floppies[i].mid && mb.dev_attr == 0x80 && mb.spt == floppies[i].spt);
    }

    add_vfile_bytes("/ROMWBW/fd144.img", NULL, 1474560UL, 0);
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", 0));
    mb = (dma_disk_mailbox_t){ .unit = 4 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 2880 && mb.media_id == DISKIMG_MID_FD144 && mb.spt == 18);

    add_vfile_bytes("/ROMWBW/simh.dsk", NULL, 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xE5, 3);
    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", 0) == FEAT_SIMH_FLOPPY);
    assert(diskimg_is_mounted(5) == FEAT_SIMH_FLOPPY);
    mb = (dma_disk_mailbox_t){ .unit = 5 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

    exec_disk(DMA_CMD_FLOPPY_INFO, &mb);
    if (FEAT_SIMH_FLOPPY)
        assert(mb.status == DMA_ST_OK && mb.lba == 254UL * 4384UL && mb.flags == 0);
    else
        assert(mb.status == DMA_ST_NOMEDIA);
    /* A 16-track length is a multiple of 512 bytes and is treated as RAW512_HD. */
    add_vfile_bytes("/OVERLAP.DSK", NULL, 16UL * 4384UL, 0);
    memset(find_vfile("/OVERLAP.DSK")->data, 0xe5, 3);
    assert(diskimg_mount(5, "/OVERLAP.DSK", 0));
    mb.unit = 5;
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.media_id == DISKIMG_MID_HD);
    assert(diskimg_unmount(5) == FR_OK);
    /* Non-standard and 0-byte images are rejected. */
    add_vfile_bytes("/EMPTY.IMG", NULL, 0, 0);
    add_vfile_bytes("/ODD.IMG", NULL, 1000, 0);
    add_vfile_bytes("/SHORT.DSK", NULL, 76UL * 4384UL, 0);
    assert(!diskimg_mount(5, "/EMPTY.IMG", 0) && !diskimg_is_mounted(5));
    assert(!diskimg_mount(5, "/ODD.IMG", 0) && !diskimg_is_mounted(5));
    assert(!diskimg_mount(5, "/SHORT.DSK", 0) && !diskimg_is_mounted(5));
    /* Header read failure rejects a 77-track Altair/SIMH image. */
    add_vfile_bytes("/ALT77.DSK", NULL, DISKIMG_RAW137_77_BYTES, 0);
    fail_image_probe = true;
    assert(!diskimg_mount(5, "/ALT77.DSK", 0));
    assert(!diskimg_is_mounted(5));
    assert(!diskimg_mount(5, "/ALT77.DSK", DISKIMG_MNT_AUTO));
    assert(!diskimg_is_mounted(5));
    /* A known floppy or an unambiguous block count needs no signature. */
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", 0));
    assert(f_tell(&diskimg_get(4)->fp) == 0);
    add_vfile_bytes("/SMALL.IMG", NULL, 4096, 0);
    assert(diskimg_mount(5, "/SMALL.IMG", DISKIMG_MNT_AUTO));
    assert(f_tell(&diskimg_get(5)->fp) == 0);
    fail_image_probe = false;
#if FEAT_SIMH_FLOPPY
    /* Sector 28 fits. Sector 29 would grow this block image to 4110 bytes. */
    floppy_select(5);
    floppy_control(0x04);
    for (unsigned i = 0; i <= 28; i++)
        assert(floppy_sector() == 2 * i);
    floppy_control(0x80);
    assert(!(floppy_status() & 1));
    floppy_write(0xab);
    /* monitor-return sync without flush preserves the staged sector while syncing slots. */
    unsigned before_sync = sync_calls;
    diskimg_sync_all(false);
    assert(sync_calls == before_sync + 6); /* Units 0..5 are mounted writable. */
    assert(find_vfile("/SMALL.IMG")->data[28 * 137] == 0);
    /* Full sync flushes the staged sector first. */
    diskimg_sync_all(true);
    assert(sync_calls == before_sync + 12);
    assert(find_vfile("/SMALL.IMG")->data[28 * 137] == 0xab);
    assert(floppy_sector() == 58);
    floppy_control(0x80);
    assert(floppy_status() & 1);
    floppy_write(0xcd);
    assert(floppy_sector() == 60);
    UINT written;
    assert(diskimg_write_raw137(5, 0, 29, guest, &written) == FR_DENIED);
    assert(diskimg_write_raw137(5, 1, 0, guest, &written) == FR_DENIED);
    assert(f_size(&diskimg_get(5)->fp) == 4096);
    floppy_select(0xff);
#endif
    mb.unit = 4; /* 512-byte floppy */
    exec_disk(DMA_CMD_FLOPPY_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

    reset_vfiles();
}

#else
static void test_disks_without_romwbw(void)
{
    reset_vfiles();
    add_vfile_bytes("/ROMWBW/HD0.IMG", NULL, 1024, 0);
    dma_disk_mailbox_t mb = { .flags = 0xff };
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK && mb.flags == 0);

#if FEAT_SIMH_FLOPPY
    assert(!diskimg_mount(0, "/ROMWBW/HD0.IMG", 0));
    /* Only 77- and 254-track 137-byte images mount without RomWBW. */
    add_vfile_bytes("/LEGACY.DSK", NULL, 16UL * 4384, 0);
    assert(!floppy_mount(0, "/LEGACY.DSK"));
    add_vfile_bytes("/ALT77.DSK", NULL, DISKIMG_RAW137_77_BYTES, 0);
    assert(floppy_mount(0, "/ALT77.DSK"));
    exec_disk(DMA_CMD_FLOPPY_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == DISKIMG_RAW137_77_BYTES);
#endif
    memset(&mb, 0xff, sizeof mb);
    mb.unit = 0;
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA && !mb.lba && !mb.media_id &&
           !mb.spt && !mb.dev_attr && !mb.flags);
    mb.bufaddr = DATA_BUF;
    memset(guest + DATA_BUF, 0xa5, 512);
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);
    for (unsigned i = 0; i < 512; i++)
        assert(guest[DATA_BUF + i] == 0xa5);
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_NOMEDIA && sync_calls == 0);
    reset_vfiles();
}
#endif

static void test_sys_rtc_args_and_routing(void)
{
    reset_vfiles();
    mock_clkdiv = 4;
    dma_on_z80_start();

    dma_sys_mailbox_t sys = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK && sys.acia_routes == 9);
    uint8_t expected_features = DMA_SYS_FEAT_CLKDIV | DMA_SYS_FEAT_UART | DMA_SYS_FEAT_TIMER |
                                DMA_SYS_FEAT_FAT | DMA_SYS_FEAT_SET_MB | DMA_SYS_FEAT_CTRL;
    if (FEAT_SIMH_FLOPPY)
        expected_features |= DMA_SYS_FEAT_SIMH_FLOPPY;
#if FEAT_RTC
    expected_features |= DMA_SYS_FEAT_WBWRTC;
    assert(sys.nvram_size == 31);
#else
    assert(sys.nvram_size == 0);
#endif
    assert(sys.features == expected_features);
    assert(sys.clkdiv == 4 && sys.base_clkdiv == 4 && sys.cpukhz == 5000u);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0x19);
    /* The monitor and startup set rates directly through uart_init. */
    assert(uart_init(1, 19200));
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.uart_baud[1] == 0x08);
    assert(uart_init(1, 31250));
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0xff);

    mock_iowait_mask = IOWAIT_NONE;
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK && sys.acia_routes == 0);
    assert((sys.features & DMA_SYS_FEAT_SIMH_FLOPPY) == 0);
    mock_iowait_mask = IOWAIT_ALL;

    unsigned prev_runs = clk_runs;
    sys.clkdiv = 1;
    exec_dma_raw(DMA_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == DMA_ST_RANGE && sys.clkdiv == 4 && clk_runs == prev_runs);

    sys.clkdiv = 2;
    exec_dma_raw(DMA_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK && sys.clkdiv == 2 && sys.base_clkdiv == 4 && sys.cpukhz == 10000u);
    assert(clk_runs == prev_runs + 1);

    dma_baud_mailbox_t bmb = { .uart = 1, .baud_code = 0x07 };
    exec_dma_raw(DMA_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == DMA_ST_OK && bmb.baud_code == 0x07 && last_uart == 1 && last_baud == 9600UL && uart_flushes == 1);

    reject_baud = 1;
    bmb = (dma_baud_mailbox_t){ .uart = 1, .baud_code = 0x1F };
    exec_dma_raw(DMA_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == DMA_ST_RANGE && bmb.baud_code == 0x07 && uart_flushes == 2);
    reject_baud = 0;

    bmb = (dma_baud_mailbox_t){ .uart = 2, .baud_code = 0x07 };
    exec_dma_raw(DMA_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == DMA_ST_RANGE);

    /* PRG args */
    memset(guest, 0xaa, sizeof guest);
    dma_clear_prg_args();
    dma_args_mailbox_t amb = { .bufaddr = 0x2000, .maxlen = 0 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_OK && amb.argc == 0 && amb.total_len == 0);

    char* argv[] = { "copy.prg", "/src/a.bin", "/dst/b.bin" };
    dma_set_prg_args(3, argv);
    amb = (dma_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 10 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && amb.argc == 3 && amb.total_len == 31 && guest[0x2000] == 0xaa);

    amb = (dma_args_mailbox_t){ .bufaddr = 0xFFF0, .maxlen = 64 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE);

    /* The shared mailbox reserves all 12 bytes even for an 8-byte request. */
    amb = (dma_args_mailbox_t){ .bufaddr = DMA_MAILBOX_ADDR - 30, .maxlen = 31 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && amb.argc == 3 && amb.total_len == 31);
    assert(guest[DMA_MAILBOX_ADDR - 30] == 0xaa && guest[DMA_MAILBOX_ADDR - 1] == 0xaa);
    amb.bufaddr = DMA_MAILBOX_ADDR + 11;
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && guest[DMA_MAILBOX_ADDR + 11] == 0xaa);

    /* Only the bytes actually copied need to fit on either side. */
    const uint16_t destinations[] = { DMA_MAILBOX_ADDR - 31, DMA_MAILBOX_ADDR + 12, 0xffe1 };
    for (unsigned i = 0; i < sizeof destinations / sizeof destinations[0]; i++) {
        amb = (dma_args_mailbox_t){ .bufaddr = destinations[i], .maxlen = 64 };
        exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
        assert(amb.status == DMA_ST_OK && amb.total_len == 31);
        assert(!memcmp(guest + destinations[i], "copy.prg\0/src/a.bin\0/dst/b.bin", 31));
    }

    amb = (dma_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 31 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_OK && memcmp(guest + 0x2000, "copy.prg\0/src/a.bin\0/dst/b.bin\0", 31) == 0);
    assert(guest[0x2000 + 31] == 0xaa);
    dma_clear_prg_args();

    /* RTC & NVRAM */
    dma_rtc_mailbox_t rmb = { 0 };
    dma_nvram_mailbox_t nmb = { 0 };
#if FEAT_RTC
    exec_dma_raw(DMA_CMD_RTC_GET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == DMA_ST_OK && rmb.nvram_size == 31);
    const uint8_t get_bytes[] = { DMA_ST_OK, 0x26, 0x12, 0x05, 0x14, 0x32, 0x45, 0x06, sizeof mock_nvram };
    assert(sizeof rmb == sizeof get_bytes && memcmp(&rmb, get_bytes, sizeof rmb) == 0);

    const uint8_t set_bytes[] = { 0, 0x27, 0x01, 0x09, 0x08, 0x15, 0x30, 0x06, 0 };
    memcpy(&rmb, set_bytes, sizeof rmb);
    exec_dma_raw(DMA_CMD_RTC_SET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == DMA_ST_OK && rmb.nvram_size == sizeof mock_nvram);
    assert(memcmp(set_bytes + 1, &mock_date, sizeof mock_date) == 0);

    /* FatFs stores decoded seconds in two-second units and ignores the weekday. */
    mock_date = (rtc_time_t){
        .year = 0x24, .month = 0x02, .day = 0x29, .hour = 0x23,
        .minute = 0x58, .second = 0x59,
    };
    const DWORD leap_stamp = (44UL << 25) | (2UL << 21) | (29UL << 16)
        | (23UL << 11) | (58UL << 5) | 29UL;
    assert(get_fattime() == leap_stamp);
    const DWORD fallback = (38UL << 25) | (1UL << 21) | (6UL << 16)
        | (19UL << 11) | (38UL << 5);
    mock_date.year = 0x26;
    assert(get_fattime() == fallback);
    mock_date.day = 0x0a;
    assert(get_fattime() == fallback);

    nmb = (dma_nvram_mailbox_t){ .index = 3, .value = 0xA5 };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_OK);

    nmb = (dma_nvram_mailbox_t){ .index = 31, .value = 0x99 };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_RANGE);

    nmb = (dma_nvram_mailbox_t){ .index = 3 };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_OK && nmb.value == 0xA5);

    nmb = (dma_nvram_mailbox_t){ .index = 31 };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_RANGE && nmb.value == 0xff);
#else
    exec_dma_raw(DMA_CMD_RTC_GET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == DMA_ST_NOMEDIA && rmb.nvram_size == 0);
    exec_dma_raw(DMA_CMD_RTC_SET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == DMA_ST_NOMEDIA);
    nmb = (dma_nvram_mailbox_t){ .index = 0, .value = 0x5A };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_NOMEDIA && nmb.size == 0);
    nmb = (dma_nvram_mailbox_t){ .index = 0 };
    exec_dma_raw(DMA_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == DMA_ST_NOMEDIA && nmb.value == 0xff);
#endif

    /* Retired export-management opcodes report the generic DMA error. */
    enum { RETIRED_NET_MOUNT = 0x14, RETIRED_NET_INFO = 0x15, PATH_ADDR = 0x2000 };
    static const char path[] = "/D1";
    static const uint8_t request[sizeof(dma_disk_mailbox_t)] = { 0xff, 1, 0, 32, 0, 0x20 };
    uint8_t reply[sizeof request], expected[sizeof request];
    memcpy(guest + PATH_ADDR, path, sizeof path);
    memcpy(expected, request, sizeof expected);
    expected[offsetof(dma_disk_mailbox_t, status)] = DMA_ST_IO;
    last_fat_cmd = 0;
    for (uint8_t cmd = RETIRED_NET_MOUNT; cmd <= RETIRED_NET_INFO; cmd++) {
        memcpy(reply, request, sizeof reply);
        exec_dma_raw(cmd, reply, sizeof reply);
        assert(memcmp(reply, expected, sizeof reply) == 0);
        assert(memcmp(guest + PATH_ADDR, path, sizeof path) == 0);
        assert(last_fat_cmd == 0 && bdos_calls == 0);
    }

    /* FAT and operating system service routing */
    exec_dma_raw(FAT_CMD_OPEN, reply, sizeof reply);
    assert(last_fat_cmd == FAT_CMD_OPEN);
    exec_dma_raw(FAT_CMD_GETFREE, reply, sizeof reply);
    assert(last_fat_cmd == FAT_CMD_GETFREE);

    assert(dma_probe() == DMA_MAGIC);
    const uint8_t bdos_ops[] = { BDOS_PROBE, F_DELETE };
    for (unsigned i = 0; i < sizeof bdos_ops; ++i) {
        bdos_mailbox_t mb;
        memset(&mb, 0xa5, sizeof mb);
        mb.func = bdos_ops[i];
        bdos_mailbox_t expected_mb = mb;
        if (!FEAT_CPM_FAT) {
            expected_mb.ret = 0xff;
            expected_mb.count = 0;
        }
        exec_dma_raw(DMA_CMD_BDOS, &mb, sizeof mb);
        assert(!memcmp(&mb, &expected_mb, sizeof mb));
    }
    assert(bdos_calls == (FEAT_CPM_FAT ? 2 : 0));

    /* Retired channel and IOX commands return the generic error. */
    const uint8_t retired_cmds[] = { 0x18, 0x19, 0x24, 0x25 };
    for (unsigned i = 0; i < sizeof retired_cmds; i++) {
        uint8_t cmd = retired_cmds[i];
        dma_disk_mailbox_t retired = { .status = 0xff };
        exec_dma_raw(cmd, &retired, sizeof retired);
        assert(retired.status == DMA_ST_IO);
    }
}

static void test_timer(void)
{
    /* Establish known zero baseline via SET_TIMER */
    dma_timer_mailbox_t tmb = {
        .status = 0xff,
        .flags = DMA_TMR_F_SET_TICKS | DMA_TMR_F_SET_SECS,
        .ticks = 0,
        .secs = 0,
    };
    SREG = 0x80;
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(SREG == 0x80);
    assert(tmb.status == DMA_ST_OK && tmb.flags == 0 && tmb.tickfreq == 50);
    assert(tmb.subtick == 0 && tmb.ticks == 0 && tmb.secs == 0);
    assert(!dma_timer_irq_pending());

    /* GET_TIMER is strictly read-only even if caller leaves bits in flags */
    tmb = (dma_timer_mailbox_t){
        .status = 0xff,
        .flags = 0xff,
        .ticks = 999,
        .secs = 888,
    };
    SREG = 0;
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(SREG == 0);
    assert(tmb.status == DMA_ST_OK && tmb.flags == 0 && tmb.tickfreq == 50);
    assert(tmb.subtick == 0 && tmb.ticks == 0 && tmb.secs == 0);

    /* 100 Hz input divides by 2 -> 50 Hz ticks, rolling subtick 50 -> secs++ */
    dma_timer_tick_100hz();
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 0 && tmb.subtick == 0 && tmb.secs == 0);

    /* Changing the Z80 PWM clock preserves the AVR timer's divider phase. */
    dma_sys_mailbox_t sys = { .clkdiv = 8 };
    exec_dma_raw(DMA_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK && sys.clkdiv == 8);

    dma_timer_tick_100hz();
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 1 && tmb.subtick == 1 && tmb.secs == 0);
    assert(!dma_timer_irq_pending());

    for (unsigned i = 0; i < 98; i++)
        dma_timer_tick_100hz();
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 50 && tmb.subtick == 0 && tmb.secs == 1);

    /* SET_TICKS leaves secs/subtick untouched; SET_SECS resets subtick = 0 */
    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_SET_TICKS, .ticks = 1234, .secs = 999 };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == DMA_ST_OK && tmb.ticks == 1234 && tmb.secs == 1 && tmb.subtick == 1);
    SREG = 0x80;
    assert(dma_timer_ticks() == 1234 && SREG == 0x80);
    SREG = 0;
    assert(dma_timer_ticks() == 1234 && SREG == 0);

    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_SET_SECS, .ticks = 0, .secs = 42 };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == DMA_ST_OK && tmb.ticks == 1234 && tmb.secs == 42 && tmb.subtick == 0);

#if FEAT_TIMER_IRQ
    /* Optional 50 Hz IRQ enable, latch, ack, disable, and session reset */
    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_IRQ_EN };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == DMA_ST_OK && tmb.flags == DMA_TMR_F_IRQ_EN && !dma_timer_irq_pending());

    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    assert(dma_timer_irq_pending());
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == (DMA_TMR_F_IRQ_EN | DMA_TMR_F_IRQ_PEND));
    tmb.flags = DMA_TMR_F_IRQ_EN;
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == (DMA_TMR_F_IRQ_EN | DMA_TMR_F_IRQ_PEND));

    /* Acknowledge pending while keeping IRQ enabled */
    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_IRQ_EN | DMA_TMR_F_IRQ_ACK };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(!dma_timer_irq_pending() && tmb.flags == DMA_TMR_F_IRQ_EN);

    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    assert(dma_timer_irq_pending());

    assert(dma_timer_ticks() == 1236 && dma_timer_irq_pending());

    /* Session reset disables IRQ and clears pending, keeping ticks/secs */
    dma_on_z80_start();
    assert(!dma_timer_irq_pending());
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == 0 && tmb.ticks == 1236 && tmb.secs == 42 && tmb.subtick == 2);

    /* A SET with IRQ_EN clear disables and clears a pending IRQ. */
    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_IRQ_EN };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    assert(dma_timer_irq_pending());
    tmb = (dma_timer_mailbox_t){ .flags = 0 };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(!dma_timer_irq_pending() && tmb.flags == 0);
#else
    /* Timer IRQ flags stay disabled while the 50 Hz counters keep advancing. */
    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_IRQ_EN };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == DMA_ST_OK && tmb.flags == 0 && !dma_timer_irq_pending());

    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    assert(dma_timer_ticks() == 1236 && !dma_timer_irq_pending());
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == 0 && tmb.ticks == 1236 && tmb.secs == 42 && tmb.subtick == 2);
#endif

    /* Both 32-bit counters wrap, with seconds advancing on tick 50. */
    tmb.flags = DMA_TMR_F_SET_TICKS | DMA_TMR_F_SET_SECS;
    tmb.ticks = UINT32_MAX;
    tmb.secs = UINT32_MAX;
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    for (unsigned i = 0; i < 98; i++)
        dma_timer_tick_100hz();
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 48 && tmb.secs == UINT32_MAX && tmb.subtick == 49);
    dma_timer_tick_100hz();
    dma_timer_tick_100hz();
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 49 && tmb.secs == 0 && tmb.subtick == 0 && tmb.flags == 0);
}

/* A port scan must never start a request or change the selection in progress. */
static void select_mailbox(uint16_t addr, uint16_t expected)
{
    uint16_t old = dma_mailbox_address();
    dma_command(DMA_CMD_SET_MB);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC);
    dma_command((uint8_t)addr);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC && dma_mailbox_address() == old);
    dma_command(addr >> 8);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC && dma_mailbox_address() == expected);
}

#ifdef IOX_SPI_MASKS
void test_iox_startup(void);
unsigned iox_frames(void);
void check_spi_exchange(const dma_spi_mailbox_t* mb, const uint8_t* sent);
#endif

static void test_spi_dma(void)
{
    select_mailbox(0x2000, 0x2000);
#ifdef IOX_SPI_MASKS
    test_iox_startup();
    ctrl_sel_write(IOX_GPIOSEL);
    ctrl_dat_write(2);
    unsigned before = iox_frames();
#endif
    // Even a reserved GPB5 on chip 2 must never select a header.
    const dma_spi_mailbox_t invalid[] = {
        {0, 0xff, DATA_BUF, 1, 1, 0},
        {2, 0xff, DATA_BUF, 2, 1, 0},
        {9, 0xff, DATA_BUF, 1, 1, 0},
        {1, 0xff, DATA_BUF, 0, 1, 0},
        {1, 0xff, DATA_BUF, 5, 1, 0},
        {1, 0xff, DATA_BUF, 1, 1, 2},
        {1, 0xff, 0x1f01, 1, 0, 0},
        {1, 0xff, 0x200b, 1, 1, 0},
        {1, 0xff, 0xff01, 1, 0, 0},
    };
    guest[DATA_BUF] = 0x42;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        dma_spi_mailbox_t mb = invalid[i];
        exec_dma_raw(DMA_CMD_SPI_XFER, &mb, sizeof mb);
        assert(mb.status == DMA_ST_RANGE && guest[DATA_BUF] == 0x42);
    }

    // Raw wire layout. Chip 3 has no SPI1 even in the SPI build.
    uint8_t raw[] = { 3, 0xff, 0, 0x80, 1, 3, 0 };
    exec_dma_raw(0x26, raw, sizeof raw);
    assert(raw[1] == DMA_ST_NOMEDIA && guest[DATA_BUF] == 0x42);
#ifdef IOX_SPI_MASKS
    assert(iox_frames() == before);
    const dma_spi_mailbox_t valid[] = {
        {1, 0xff, 0x1f00, 1, 0, DMA_SPI_F_FAST},
        {1, 0xff, 0x200c, 2, 1, 0},
        {1, 0xff, 0xff00, 3, 0, 0},
        {1, 0xff, 0x0000, 4, 1, DMA_SPI_F_FAST},
        {3, 0xff, DATA_BUF, 2, 17, 0},
        {5, 0xff, DATA_BUF, 3, 255, DMA_SPI_F_FAST},
        {7, 0xff, DATA_BUF, 4, 3, 0},
    };
    for (unsigned i = 0; i < sizeof valid / sizeof valid[0]; i++) {
        dma_spi_mailbox_t mb = valid[i];
        unsigned len = mb.len ? mb.len : 256;
        uint8_t sent[DMA_SPI_MAX_LEN];
        for (unsigned j = 0; j < len; j++)
            guest[mb.bufaddr + j] = sent[j] = i + j;
        exec_dma_raw(DMA_CMD_SPI_XFER, &mb, sizeof mb);
        assert(mb.status == DMA_ST_OK);
        check_spi_exchange(&mb, sent);
        for (unsigned j = 0; j < len; j++)
            assert(guest[mb.bufaddr + j] == (sent[j] ^ 0x55));
        assert(ctrl_sel_read() == IOX_GPIOSEL && ctrl_dat_read() == 2);
    }
#endif
    dma_mailbox_reset();
}

static void test_mailbox_move(void)
{
    reset_vfiles();
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    select_mailbox(0x1a1a, 0x1a1a); /* Both bytes match SET_MB. */
    select_mailbox(0xfff5, 0x1a1a);
    select_mailbox(0xffff, 0x1a1a);

    guest[DMA_MAILBOX_ADDR] = 0xaa;
    dma_sys_mailbox_t sys = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK && (sys.features & DMA_SYS_FEAT_SET_MB));
    assert(guest[DMA_MAILBOX_ADDR] == 0xaa && guest[0x1a1a] == DMA_ST_OK);

    last_fat_cmd = 0;
    fat_mailbox_t fat = { 0 };
    exec_dma_raw(FAT_CMD_GETFREE, &fat, sizeof fat);
    assert(last_fat_cmd == FAT_CMD_GETFREE);
    bdos_calls = 0;
    bdos_mailbox_t bdos = { .func = BDOS_PROBE };
    exec_dma_raw(DMA_CMD_BDOS, &bdos, sizeof bdos);
    assert(FEAT_CPM_FAT ? bdos_calls == 1 : bdos.ret == 0xff);

    dma_command(DMA_CMD_SET_MB);
    dma_command(0xf4);
    dma_on_z80_start(); /* Resume without a reset between address bytes. */
    assert(dma_mailbox_address() == 0x1a1a && dma_probe() == DMA_MAGIC);
    dma_command(0xff);
    assert(!dma_function && !DMA_PENDING_GET() && dma_mailbox_address() == 0xfff4);
    dma_timer_mailbox_t timer = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_GET_TIMER, &timer, sizeof timer);
    assert(timer.status == DMA_ST_OK);

    select_mailbox(0, 0);
    char* argv[] = { "a" };
    dma_set_prg_args(1, argv);
    dma_args_mailbox_t args = { .maxlen = 2, .bufaddr = 11 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_RANGE);
    args.bufaddr = 12;
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK && !memcmp(guest + 12, "a", 2));
    dma_clear_prg_args();

#if FEAT_ROMWBW
    select_mailbox(0x2000, 0x2000);
    add_vfile_bytes("/MOVE.IMG", NULL, 512, 0);
    assert(diskimg_mount(0, "/MOVE.IMG", 0));
    const uint16_t valid[] = { 0x1e00, 0x200c, 0xfe00 };
    const uint16_t invalid[] = { 0x1e01, 0x200b, 0xfe01 };
    dma_disk_mailbox_t disk = { 0 };
    for (unsigned i = 0; i < sizeof valid / sizeof valid[0]; i++) {
        disk.bufaddr = valid[i];
        exec_disk(DMA_CMD_DISK_READ, &disk);
        assert(disk.status == DMA_ST_OK);
        disk.bufaddr = invalid[i];
        exec_disk(DMA_CMD_DISK_WRITE, &disk);
        assert(disk.status == DMA_ST_RANGE);
    }
    reset_vfiles();
#endif

    dma_command(DMA_CMD_SET_MB);
    dma_command(0x34);
    dma_mailbox_reset();
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK);
}

int main(void)
{
#if FEAT_ROMWBW
    test_numbered_images_and_rw();
#if FF_USE_FASTSEEK
    test_image_maps();
#endif
    test_sequential_block_io();
    test_floppy_sizes();
#else
    test_disks_without_romwbw();
#endif
    test_sys_rtc_args_and_routing();
    test_timer();
    test_spi_dma();
    test_mailbox_move();
    return 0;
}
