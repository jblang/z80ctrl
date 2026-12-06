#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cpnet.h"
#include "disk.h"
#include "diskimg.h"
#include "ff.h"
#include "rtc.h"
#include "z8cdma.h"

enum { MAILBOX = 0xF000, DATA_BUF = 0x8000 };

static uint8_t guest[0x10000];
void (*dma_function)(void);
volatile uint8_t SREG;

static uint8_t mock_clkdiv = 2;
static unsigned clk_runs, uart_flushes, sync_calls;
static unsigned cpnet_dma_sends, cpnet_dma_recvs, bdos_execs;
static uint8_t last_uart = 0xff, reject_baud, last_fat_cmd;
static uint16_t last_fat_addr, cpnet_dma_last_addr, bdos_last_addr;
static uint32_t last_baud;
static FRESULT force_sync_err;

uint8_t get_clkdiv(void) { return mock_clkdiv; }
void set_clkdiv(uint8_t div) { mock_clkdiv = div; }
void clk_run(void) { clk_runs++; }
void uart_flush(void) { uart_flushes++; }
uint8_t uart_init(uint8_t uart, uint32_t baud)
{
    last_uart = uart;
    last_baud = baud;
    return reject_baud ? 0 : 1;
}

#ifdef USE_RTC
static struct tm mock_date = {
    .tm_sec = 45, .tm_min = 32, .tm_hour = 14,
    .tm_mday = 5, .tm_mon = 12, .tm_wday = 6, .tm_year = 26,
};
static uint8_t mock_nvram[31];

void rtc_get_date(struct tm* date) { *date = mock_date; }
void rtc_set_date(struct tm* date) { mock_date = *date; }
uint8_t rtc_nvram_size(void) { return sizeof mock_nvram; }
uint8_t rtc_nvram_read(uint8_t idx) { return idx < sizeof mock_nvram ? mock_nvram[idx] : 0xff; }
void rtc_nvram_write(uint8_t idx, uint8_t value)
{
    if (idx < sizeof mock_nvram)
        mock_nvram[idx] = value;
}
#endif

void z8c_net_mount(z8c_net_mailbox_t* mb) { mb->status = mb->drive < 8 ? FR_OK : FR_INVALID_DRIVE; }
void z8c_net_info(z8c_net_mailbox_t* mb) { mb->flags = Z8C_NET_MOUNTED; mb->status = FR_OK; }
void z8cfat_execute(uint16_t mb_addr, uint8_t cmd) { last_fat_addr = mb_addr; last_fat_cmd = cmd; }
void bdos_execute(uint16_t mb_addr) { bdos_execs++; bdos_last_addr = mb_addr; }
void cpnet_dma_send(uint16_t addr) { cpnet_dma_sends++; cpnet_dma_last_addr = addr; }
void cpnet_dma_recv(uint16_t addr) { cpnet_dma_recvs++; cpnet_dma_last_addr = addr; }

typedef struct {
    const char* name;
    uint8_t* data;
    uint32_t size;
    uint8_t present;
    uint8_t deny_write;
} mock_vfile_t;

#define MAX_VFILES 16
static mock_vfile_t vfiles[MAX_VFILES];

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

static void exec_dma_raw(uint8_t cmd, void* mb, size_t sz)
{
    assert(z8cdma_reset() == Z8C_DMA_MAGIC);
    mem_write(MAILBOX, mb, (uint32_t)sz);
    z8cdma_command((uint8_t)(MAILBOX & 0xFF));
    z8cdma_command((uint8_t)(MAILBOX >> 8));
    z8cdma_command(cmd);
    assert(dma_function != NULL);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, mb, (uint32_t)sz);
}

static void exec_disk(uint8_t cmd, z8c_disk_mailbox_t* mb)
{
    exec_dma_raw(cmd, mb, sizeof *mb);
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
        "hd_large.img"
    );
    add_vfile_bytes("/ROMWBW/hd0.img", NULL, 1024 * 512UL, 0);
    add_vfile_bytes("/ABS/RO.IMG", NULL, 20000UL * 512UL, 0);
    add_vfile_bytes("/ROMWBW/fd720.img", NULL, 737280UL, 0);
    add_vfile_bytes("/CLI/RAW.IMG", NULL, 16 * 512UL, 0);
    add_vfile_bytes("/SKIP_CLI.IMG", NULL, 16 * 512UL, 0);
    add_vfile_bytes("/ROMWBW/hd_large.img", NULL, 16641UL * 512UL, 1);

    assert(drive_mount(3, "/CLI/RAW.IMG"));

    z8c_disk_mailbox_t mb = { 0 };
    exec_disk(Z8C_CMD_DISK_INIT, &mb);
    assert(mb.status == Z8C_ST_OK);
    assert(mb.flags == ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4)));

    mb = (z8c_disk_mailbox_t){ .unit = 0 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 1024 && mb.media_id == DISKIMG_MID_HD);
    assert(mb.dev_attr == 0x00 && mb.spt == 16 && mb.flags == Z8C_DISK_FLAG_FROM_CFG);

    mb = (z8c_disk_mailbox_t){ .unit = 1 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 1440 && mb.media_id == DISKIMG_MID_FD720);
    assert(mb.dev_attr == 0x80 && mb.spt == 9);

    mb = (z8c_disk_mailbox_t){ .unit = 2 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 20000 && mb.dev_attr == 0x20);
    assert(mb.flags == (Z8C_DISK_FLAG_RO | Z8C_DISK_FLAG_FROM_CFG));

    mb = (z8c_disk_mailbox_t){ .unit = 3 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 16 && mb.flags == 0);

    mb = (z8c_disk_mailbox_t){ .unit = 4 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 16641 && mb.dev_attr == 0x20);
    assert(mb.flags == (Z8C_DISK_FLAG_RO | Z8C_DISK_FLAG_FROM_CFG));

    mb = (z8c_disk_mailbox_t){ .unit = 7 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_NOMEDIA && mb.media_id == DISKIMG_MID_NONE);

    uint8_t pattern[512];
    for (unsigned i = 0; i < 512; i++)
        pattern[i] = (uint8_t)(i ^ 0xA5);
    mem_write(DATA_BUF, pattern, 512);
    mb = (z8c_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(Z8C_CMD_DISK_WRITE, &mb);
    assert(mb.status == Z8C_ST_OK && sync_calls == 1);

    memset(guest + DATA_BUF, 0, 512);
    mb = (z8c_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(Z8C_CMD_DISK_READ, &mb);
    assert(mb.status == Z8C_ST_OK && memcmp(guest + DATA_BUF, pattern, 512) == 0);

    mb = (z8c_disk_mailbox_t){ .unit = 2, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(Z8C_CMD_DISK_WRITE, &mb);
    assert(mb.status == Z8C_ST_RO);

    mb = (z8c_disk_mailbox_t){ .unit = 4, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(Z8C_CMD_DISK_WRITE, &mb);
    assert(mb.status == Z8C_ST_RO);

    mb = (z8c_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 1024 };
    exec_disk(Z8C_CMD_DISK_READ, &mb);
    assert(mb.status == Z8C_ST_RANGE);

    mb = (z8c_disk_mailbox_t){ .unit = 0, .bufaddr = 0xFE01, .lba = 0 };
    exec_disk(Z8C_CMD_DISK_READ, &mb);
    assert(mb.status == Z8C_ST_RANGE);

    mb = (z8c_disk_mailbox_t){ .unit = 7, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(Z8C_CMD_DISK_READ, &mb);
    assert(mb.status == Z8C_ST_NOMEDIA);

    /* Cross-interface flush: dirty 88-DISK cache on unit 3 flushes before block read. */
    drive_select(3);
    drive_control(0x04);
    assert(drive_sector() == 0);
    drive_control(0x80);
    drive_write(0xDE);
    drive_write(0xAD);
    mb = (z8c_disk_mailbox_t){ .unit = 3, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(Z8C_CMD_DISK_READ, &mb);
    assert(mb.status == Z8C_ST_OK && guest[DATA_BUF] == 0xDE && guest[DATA_BUF + 1] == 0xAD);
    drive_select(0xFF);

    vfiles[0].present = 0;
    exec_disk(Z8C_CMD_DISK_INIT, &mb);
    assert(mb.status == Z8C_ST_OK && mb.flags == (1u << 3));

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

    z8c_disk_mailbox_t mb = { 0 };
    exec_disk(Z8C_CMD_DISK_INIT, &mb);
    assert(mb.status == Z8C_ST_OK && mb.flags == 0x0F);

    for (unsigned i = 0; i < 4; i++) {
        mb = (z8c_disk_mailbox_t){ .unit = (uint8_t)i };
        exec_disk(Z8C_CMD_DISK_INFO, &mb);
        assert(mb.status == Z8C_ST_OK);
        assert(mb.lba == floppies[i].size / 512UL);
        assert(mb.media_id == floppies[i].mid && mb.dev_attr == 0x80 && mb.spt == floppies[i].spt);
    }

    add_vfile_bytes("/ROMWBW/fd144.img", NULL, 1474560UL, 0);
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", DISKIMG_MNT_QUIET));
    mb = (z8c_disk_mailbox_t){ .unit = 4 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_OK && mb.lba == 2880 && mb.media_id == DISKIMG_MID_FD144 && mb.spt == 18);

    add_vfile_bytes("/ROMWBW/simh.dsk", NULL, 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xE5, 3);
    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", DISKIMG_MNT_QUIET));
    mb = (z8c_disk_mailbox_t){ .unit = 5 };
    exec_disk(Z8C_CMD_DISK_INFO, &mb);
    assert(mb.status == Z8C_ST_NOMEDIA);

    reset_vfiles();
}

static void test_sys_rtc_args_and_routing(void)
{
    reset_vfiles();
    mock_clkdiv = 4;
    z8cdma_on_z80_start();

    z8c_sys_mailbox_t sys = { .status = 0xff };
    exec_dma_raw(Z8C_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == Z8C_ST_OK);
#ifdef USE_RTC
    assert(sys.features == (Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_TIMER | Z8C_SYS_FEAT_WBWRTC | Z8C_SYS_FEAT_FAT));
    assert(sys.nvram_size == 31);
#else
    assert(sys.features == (Z8C_SYS_FEAT_CLKDIV | Z8C_SYS_FEAT_UART | Z8C_SYS_FEAT_TIMER | Z8C_SYS_FEAT_FAT));
    assert(sys.nvram_size == 0);
#endif
    assert(sys.clkdiv == 4 && sys.base_clkdiv == 4 && sys.cpukhz == 5000u);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0x19);

    unsigned prev_runs = clk_runs;
    sys.clkdiv = 1;
    exec_dma_raw(Z8C_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == Z8C_ST_RANGE && sys.clkdiv == 4 && clk_runs == prev_runs);

    sys.clkdiv = 2;
    exec_dma_raw(Z8C_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == Z8C_ST_OK && sys.clkdiv == 2 && sys.base_clkdiv == 4 && sys.cpukhz == 10000u);
    assert(clk_runs == prev_runs + 1);

    z8c_baud_mailbox_t bmb = { .uart = 1, .baud_code = 0x07 };
    exec_dma_raw(Z8C_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == Z8C_ST_OK && bmb.baud_code == 0x07 && last_uart == 1 && last_baud == 9600UL && uart_flushes == 1);

    reject_baud = 1;
    bmb = (z8c_baud_mailbox_t){ .uart = 1, .baud_code = 0x1F };
    exec_dma_raw(Z8C_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == Z8C_ST_RANGE && bmb.baud_code == 0x07 && uart_flushes == 2);
    reject_baud = 0;

    bmb = (z8c_baud_mailbox_t){ .uart = 2, .baud_code = 0x07 };
    exec_dma_raw(Z8C_CMD_SYS_SET_BAUD, &bmb, sizeof bmb);
    assert(bmb.status == Z8C_ST_RANGE);

    /* PRG args */
    memset(guest, 0xaa, sizeof guest);
    z8cdma_clear_prg_args();
    z8c_args_mailbox_t amb = { .bufaddr = 0x2000, .maxlen = 0 };
    exec_dma_raw(Z8C_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == Z8C_ST_OK && amb.argc == 0 && amb.total_len == 0);

    char* argv[] = { "copy.prg", "/src/a.bin", "/dst/b.bin" };
    z8cdma_set_prg_args(3, argv);
    amb = (z8c_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 10 };
    exec_dma_raw(Z8C_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == Z8C_ST_RANGE && amb.argc == 3 && amb.total_len == 31 && guest[0x2000] == 0xaa);

    amb = (z8c_args_mailbox_t){ .bufaddr = 0xFFF0, .maxlen = 64 };
    exec_dma_raw(Z8C_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == Z8C_ST_RANGE);

    amb = (z8c_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 31 };
    exec_dma_raw(Z8C_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == Z8C_ST_OK && memcmp(guest + 0x2000, "copy.prg\0/src/a.bin\0/dst/b.bin\0", 31) == 0);
    assert(guest[0x2000 + 31] == 0xaa);
    z8cdma_clear_prg_args();

    /* RTC & NVRAM */
    z8c_rtc_mailbox_t rmb = { 0 };
    z8c_nvram_mailbox_t nmb = { 0 };
#ifdef USE_RTC
    exec_dma_raw(Z8C_CMD_RTC_GET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == Z8C_ST_OK && rmb.nvram_size == 31);
    assert(rmb.bcd[0] == 0x26 && rmb.bcd[1] == 0x12 && rmb.bcd[2] == 0x05);
    assert(rmb.bcd[3] == 0x14 && rmb.bcd[4] == 0x32 && rmb.bcd[5] == 0x45 && rmb.bcd[6] == 0x06);

    rmb = (z8c_rtc_mailbox_t){ .bcd = { 0x27, 0x01, 0x09, 0x08, 0x15, 0x30, 0x06 } };
    exec_dma_raw(Z8C_CMD_RTC_SET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == Z8C_ST_OK && mock_date.tm_year == 27 && mock_date.tm_mon == 1 && mock_date.tm_wday == 6);

    nmb = (z8c_nvram_mailbox_t){ .index = 3, .value = 0xA5 };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_OK);

    nmb = (z8c_nvram_mailbox_t){ .index = 31, .value = 0x99 };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_RANGE);

    nmb = (z8c_nvram_mailbox_t){ .index = 3 };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_OK && nmb.value == 0xA5);

    nmb = (z8c_nvram_mailbox_t){ .index = 31 };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_RANGE && nmb.value == 0xff);
#else
    exec_dma_raw(Z8C_CMD_RTC_GET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == Z8C_ST_NOMEDIA && rmb.nvram_size == 0);
    exec_dma_raw(Z8C_CMD_RTC_SET_TIME, &rmb, sizeof rmb);
    assert(rmb.status == Z8C_ST_NOMEDIA);
    nmb = (z8c_nvram_mailbox_t){ .index = 0, .value = 0x5A };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_WRITE, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_NOMEDIA && nmb.size == 0);
    nmb = (z8c_nvram_mailbox_t){ .index = 0 };
    exec_dma_raw(Z8C_CMD_RTC_NVRAM_READ, &nmb, sizeof nmb);
    assert(nmb.status == Z8C_ST_NOMEDIA && nmb.value == 0xff);
#endif

    /* NET_MOUNT, NET_INFO, FAT routing, and wraparound guard */
    z8c_net_mailbox_t net = { .status = 0xff, .drive = 1, .pathaddr = 0x2000 };
    exec_dma_raw(Z8C_CMD_NET_MOUNT, &net, sizeof net);
    assert(net.status == FR_OK);

    net = (z8c_net_mailbox_t){ .status = 0xff, .drive = 1, .maxlen = 32, .pathaddr = 0x2000 };
    exec_dma_raw(Z8C_CMD_NET_INFO, &net, sizeof net);
    assert(net.status == FR_OK && net.flags == Z8C_NET_MOUNTED);

    last_fat_cmd = 0;
    last_fat_addr = 0;
    assert(z8cdma_reset() == Z8C_DMA_MAGIC);
    z8cdma_command(MAILBOX & 0xFF);
    z8cdma_command(MAILBOX >> 8);
    z8cdma_command(Z8C_CMD_FAT_OPEN);
    dma_function();
    dma_function = NULL;
    assert(last_fat_cmd == Z8C_CMD_FAT_OPEN && last_fat_addr == MAILBOX);

    z8cdma_command(Z8C_CMD_FAT_GETFREE);
    dma_function();
    dma_function = NULL;
    assert(last_fat_cmd == Z8C_CMD_FAT_GETFREE && last_fat_addr == MAILBOX);

    bdos_execs = cpnet_dma_sends = cpnet_dma_recvs = 0;
    bdos_last_addr = cpnet_dma_last_addr = 0;
    assert(z8cdma_reset() == Z8C_DMA_MAGIC);
    z8cdma_command(0x34);
    z8cdma_command(0x12);
    z8cdma_command(Z8C_CMD_BDOS);
    dma_function();
    dma_function = NULL;
    assert(bdos_execs == 1 && bdos_last_addr == 0x1234);

    z8cdma_command(CPNET_DMA_SEND);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_sends == 1 && cpnet_dma_last_addr == 0x1234);

    z8cdma_command(CPNET_DMA_RECV);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_recvs == 1 && cpnet_dma_last_addr == 0x1234);

    assert(z8cdma_reset() == Z8C_DMA_MAGIC);
    guest[0xFFFC] = 0x77;
    z8cdma_command(0xFC);
    z8cdma_command(0xFF);
    z8cdma_command(Z8C_CMD_DISK_INFO);
    dma_function();
    dma_function = NULL;
    assert(guest[0xFFFC] == 0x77);
}

static void test_timer(void)
{
    /* Establish known zero baseline via SET_TIMER */
    z8c_timer_mailbox_t tmb = {
        .status = 0xff,
        .flags = Z8C_TMR_F_SET_TICKS | Z8C_TMR_F_SET_SECS,
        .ticks = 0,
        .secs = 0,
    };
    SREG = 0x80;
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(SREG == 0x80);
    assert(tmb.status == Z8C_ST_OK && tmb.flags == 0 && tmb.tickfreq == 50);
    assert(tmb.subtick == 0 && tmb.ticks == 0 && tmb.secs == 0);
    assert(!z8c_timer_irq_pending());

    /* GET_TIMER is strictly read-only even if caller leaves bits in flags */
    tmb = (z8c_timer_mailbox_t){
        .status = 0xff,
        .flags = 0xff,
        .ticks = 999,
        .secs = 888,
    };
    SREG = 0;
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(SREG == 0);
    assert(tmb.status == Z8C_ST_OK && tmb.flags == 0 && tmb.tickfreq == 50);
    assert(tmb.subtick == 0 && tmb.ticks == 0 && tmb.secs == 0);

    /* 100 Hz input divides by 2 -> 50 Hz ticks, rolling subtick 50 -> secs++ */
    z8c_timer_tick_100hz();
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 0 && tmb.subtick == 0 && tmb.secs == 0);

    /* Changing the Z80 PWM clock preserves the AVR timer's divider phase. */
    z8c_sys_mailbox_t sys = { .clkdiv = 8 };
    exec_dma_raw(Z8C_CMD_SYS_SET_CLKDIV, &sys, sizeof sys);
    assert(sys.status == Z8C_ST_OK && sys.clkdiv == 8);

    z8c_timer_tick_100hz();
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 1 && tmb.subtick == 1 && tmb.secs == 0);
    assert(!z8c_timer_irq_pending());

    for (unsigned i = 0; i < 98; i++)
        z8c_timer_tick_100hz();
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 50 && tmb.subtick == 0 && tmb.secs == 1);

    /* SET_TICKS leaves secs/subtick untouched; SET_SECS resets subtick = 0 */
    z8c_timer_tick_100hz();
    z8c_timer_tick_100hz();
    tmb = (z8c_timer_mailbox_t){ .flags = Z8C_TMR_F_SET_TICKS, .ticks = 1234, .secs = 999 };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == Z8C_ST_OK && tmb.ticks == 1234 && tmb.secs == 1 && tmb.subtick == 1);

    tmb = (z8c_timer_mailbox_t){ .flags = Z8C_TMR_F_SET_SECS, .ticks = 0, .secs = 42 };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == Z8C_ST_OK && tmb.ticks == 1234 && tmb.secs == 42 && tmb.subtick == 0);

    /* Optional 50 Hz IRQ enable, latch, ack, disable, and session reset */
    tmb = (z8c_timer_mailbox_t){ .flags = Z8C_TMR_F_IRQ_EN };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == Z8C_ST_OK && tmb.flags == Z8C_TMR_F_IRQ_EN && !z8c_timer_irq_pending());

    z8c_timer_tick_100hz();
    z8c_timer_tick_100hz();
    assert(z8c_timer_irq_pending());
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == (Z8C_TMR_F_IRQ_EN | Z8C_TMR_F_IRQ_PEND));
    tmb.flags = Z8C_TMR_F_IRQ_EN;
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == (Z8C_TMR_F_IRQ_EN | Z8C_TMR_F_IRQ_PEND));

    /* Acknowledge pending while keeping IRQ enabled */
    tmb = (z8c_timer_mailbox_t){ .flags = Z8C_TMR_F_IRQ_EN | Z8C_TMR_F_IRQ_ACK };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(!z8c_timer_irq_pending() && tmb.flags == Z8C_TMR_F_IRQ_EN);

    z8c_timer_tick_100hz();
    z8c_timer_tick_100hz();
    assert(z8c_timer_irq_pending());

    /* Session reset disables IRQ and clears pending, keeping ticks/secs */
    z8cdma_on_z80_start();
    assert(!z8c_timer_irq_pending());
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.flags == 0 && tmb.ticks == 1236 && tmb.secs == 42 && tmb.subtick == 2);

    /* A SET with IRQ_EN clear disables and clears a pending IRQ. */
    tmb = (z8c_timer_mailbox_t){ .flags = Z8C_TMR_F_IRQ_EN };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    z8c_timer_tick_100hz();
    z8c_timer_tick_100hz();
    assert(z8c_timer_irq_pending());
    tmb = (z8c_timer_mailbox_t){ .flags = 0 };
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(!z8c_timer_irq_pending() && tmb.flags == 0);

    /* Both 32-bit counters wrap, with seconds advancing on tick 50. */
    tmb.flags = Z8C_TMR_F_SET_TICKS | Z8C_TMR_F_SET_SECS;
    tmb.ticks = UINT32_MAX;
    tmb.secs = UINT32_MAX;
    exec_dma_raw(Z8C_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    for (unsigned i = 0; i < 98; i++)
        z8c_timer_tick_100hz();
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 48 && tmb.secs == UINT32_MAX && tmb.subtick == 49);
    z8c_timer_tick_100hz();
    z8c_timer_tick_100hz();
    exec_dma_raw(Z8C_CMD_SYS_GET_TIMER, &tmb, sizeof tmb);
    assert(tmb.ticks == 49 && tmb.secs == 0 && tmb.subtick == 0 && tmb.flags == 0);
}

int main(void)
{
    test_disks_cfg_and_rw();
    test_floppy_sizes_and_fallback();
    test_sys_rtc_args_and_routing();
    test_timer();
    return 0;
}
