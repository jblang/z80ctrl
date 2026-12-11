#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cpnet.h"
#include "floppy.h"
#include "diskimg.h"
#include "ff.h"
#include "mcp23s17.h"
#include "rtc.h"
#include "channel.h"
#include "dma.h"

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
static uint32_t configured_baud[2] = {115200, 115200};
static FRESULT force_sync_err;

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

#ifdef USE_RTC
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

void cpnet_dma_mount(cpnet_mount_mailbox_t* mb) { mb->status = mb->drive < 8 ? FR_OK : FR_INVALID_DRIVE; }
void cpnet_dma_info(cpnet_mount_mailbox_t* mb) { mb->flags = CPNET_MOUNTED; mb->status = FR_OK; }
static uint8_t mock_iox_regs[8][0x16];
static unsigned chan_cfg_calls, chan_info_calls;
static channel_mailbox_t last_chan_mb;
uint8_t iox_read(uint8_t chipaddr, uint8_t regaddr) { return mock_iox_regs[chipaddr & 7][regaddr]; }
void iox_write(uint8_t chipaddr, uint8_t regaddr, uint8_t data) { mock_iox_regs[chipaddr & 7][regaddr] = data; }
void channel_cfg(channel_mailbox_t* mb) { chan_cfg_calls++; last_chan_mb = *mb; mb->status = DMA_ST_OK; }
void channel_info(channel_mailbox_t* mb) { chan_info_calls++; last_chan_mb = *mb; mb->status = DMA_ST_OK; }
void fat_execute(uint16_t mb_addr, uint8_t cmd) { last_fat_addr = mb_addr; last_fat_cmd = cmd; }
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
    assert(dma_reset() == DMA_MAGIC);
    mem_write(MAILBOX, mb, (uint32_t)sz);
    dma_command((uint8_t)(MAILBOX & 0xFF));
    dma_command((uint8_t)(MAILBOX >> 8));
    dma_command(cmd);
    assert(dma_function != NULL);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, mb, (uint32_t)sz);
}

static void exec_disk(uint8_t cmd, dma_disk_mailbox_t* mb)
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

    assert(floppy_mount(3, "/CLI/RAW.IMG"));

    dma_disk_mailbox_t mb = { 0 };
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK);
    assert(mb.flags == ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4)));

    mb = (dma_disk_mailbox_t){ .unit = 0 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 1024 && mb.media_id == DISKIMG_MID_HD);
    assert(mb.dev_attr == 0x00 && mb.spt == 16 && mb.flags == DMA_DISK_FLAG_FROM_CFG);

    mb = (dma_disk_mailbox_t){ .unit = 1 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 1440 && mb.media_id == DISKIMG_MID_FD720);
    assert(mb.dev_attr == 0x80 && mb.spt == 9);

    mb = (dma_disk_mailbox_t){ .unit = 2 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 20000 && mb.dev_attr == 0x20);
    assert(mb.flags == (DMA_DISK_FLAG_RO | DMA_DISK_FLAG_FROM_CFG));

    mb = (dma_disk_mailbox_t){ .unit = 3 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 16 && mb.flags == 0);

    mb = (dma_disk_mailbox_t){ .unit = 4 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 16641 && mb.dev_attr == 0x20);
    assert(mb.flags == (DMA_DISK_FLAG_RO | DMA_DISK_FLAG_FROM_CFG));

    mb = (dma_disk_mailbox_t){ .unit = 7 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA && mb.media_id == DISKIMG_MID_NONE);

    uint8_t pattern[512];
    for (unsigned i = 0; i < 512; i++)
        pattern[i] = (uint8_t)(i ^ 0xA5);
    mem_write(DATA_BUF, pattern, 512);
    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_OK && sync_calls == 1);

    memset(guest + DATA_BUF, 0, 512);
    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 0x80000005UL };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_OK && memcmp(guest + DATA_BUF, pattern, 512) == 0);

    mb = (dma_disk_mailbox_t){ .unit = 2, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_RO);

    mb = (dma_disk_mailbox_t){ .unit = 4, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_WRITE, &mb);
    assert(mb.status == DMA_ST_RO);

    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = DATA_BUF, .lba = 1024 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_RANGE);

    mb = (dma_disk_mailbox_t){ .unit = 0, .bufaddr = 0xFE01, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_RANGE);

    mb = (dma_disk_mailbox_t){ .unit = 7, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

    /* Cross-interface flush: dirty 88-DISK cache on unit 3 flushes before block read. */
    floppy_select(3);
    floppy_control(0x04);
    assert(floppy_sector() == 0);
    floppy_control(0x80);
    floppy_write(0xDE);
    floppy_write(0xAD);
    mb = (dma_disk_mailbox_t){ .unit = 3, .bufaddr = DATA_BUF, .lba = 0 };
    exec_disk(DMA_CMD_DISK_READ, &mb);
    assert(mb.status == DMA_ST_OK && guest[DATA_BUF] == 0xDE && guest[DATA_BUF + 1] == 0xAD);
    floppy_select(0xFF);

    vfiles[0].present = 0;
    exec_disk(DMA_CMD_DISK_INIT, &mb);
    assert(mb.status == DMA_ST_OK && mb.flags == (1u << 3));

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
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", DISKIMG_MNT_QUIET));
    mb = (dma_disk_mailbox_t){ .unit = 4 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 2880 && mb.media_id == DISKIMG_MID_FD144 && mb.spt == 18);

    add_vfile_bytes("/ROMWBW/simh.dsk", NULL, 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xE5, 3);
    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", DISKIMG_MNT_QUIET));
    mb = (dma_disk_mailbox_t){ .unit = 5 };
    exec_disk(DMA_CMD_DISK_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

    exec_disk(DMA_CMD_FLOPPY_INFO, &mb);
    assert(mb.status == DMA_ST_OK && mb.lba == 254UL * 4384UL && mb.flags == 0);
    mb.unit = 4; /* 512-byte floppy */
    exec_disk(DMA_CMD_FLOPPY_INFO, &mb);
    assert(mb.status == DMA_ST_NOMEDIA);

    reset_vfiles();
}

static void test_sys_rtc_args_and_routing(void)
{
    reset_vfiles();
    mock_clkdiv = 4;
    dma_on_z80_start();

    dma_sys_mailbox_t sys = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.status == DMA_ST_OK);
#ifdef USE_RTC
    assert(sys.features == (DMA_SYS_FEAT_CLKDIV | DMA_SYS_FEAT_UART | DMA_SYS_FEAT_TIMER | DMA_SYS_FEAT_WBWRTC | DMA_SYS_FEAT_FAT));
    assert(sys.nvram_size == 31);
#else
    assert(sys.features == (DMA_SYS_FEAT_CLKDIV | DMA_SYS_FEAT_UART | DMA_SYS_FEAT_TIMER | DMA_SYS_FEAT_FAT));
    assert(sys.nvram_size == 0);
#endif
    assert(sys.clkdiv == 4 && sys.base_clkdiv == 4 && sys.cpukhz == 5000u);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0x19);
    /* The monitor and startup set rates directly through uart_init. */
    assert(uart_init(1, 19200));
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.uart_baud[1] == 0x08);
    assert(uart_init(1, 31250));
    exec_dma_raw(DMA_CMD_SYS_INFO, &sys, sizeof sys);
    assert(sys.uart_baud[0] == 0x19 && sys.uart_baud[1] == 0xff);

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

    amb = (dma_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 31 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_OK && memcmp(guest + 0x2000, "copy.prg\0/src/a.bin\0/dst/b.bin\0", 31) == 0);
    assert(guest[0x2000 + 31] == 0xaa);
    dma_clear_prg_args();

    /* RTC & NVRAM */
    dma_rtc_mailbox_t rmb = { 0 };
    dma_nvram_mailbox_t nmb = { 0 };
#ifdef USE_RTC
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

    /* NET_MOUNT, NET_INFO, FAT routing, and wraparound guard */
    cpnet_mount_mailbox_t net = { .status = 0xff, .drive = 1, .pathaddr = 0x2000 };
    exec_dma_raw(DMA_CMD_NET_MOUNT, &net, sizeof net);
    assert(net.status == FR_OK);

    net = (cpnet_mount_mailbox_t){ .status = 0xff, .drive = 1, .maxlen = 32, .pathaddr = 0x2000 };
    exec_dma_raw(DMA_CMD_NET_INFO, &net, sizeof net);
    assert(net.status == FR_OK && net.flags == CPNET_MOUNTED);

    last_fat_cmd = 0;
    last_fat_addr = 0;
    assert(dma_reset() == DMA_MAGIC);
    dma_command(MAILBOX & 0xFF);
    dma_command(MAILBOX >> 8);
    dma_command(FAT_CMD_OPEN);
    dma_function();
    dma_function = NULL;
    assert(last_fat_cmd == FAT_CMD_OPEN && last_fat_addr == MAILBOX);

    dma_command(FAT_CMD_GETFREE);
    dma_function();
    dma_function = NULL;
    assert(last_fat_cmd == FAT_CMD_GETFREE && last_fat_addr == MAILBOX);

    bdos_execs = cpnet_dma_sends = cpnet_dma_recvs = 0;
    bdos_last_addr = cpnet_dma_last_addr = 0;
    assert(dma_reset() == DMA_MAGIC);
    dma_command(0x34);
    dma_command(0x12);
    dma_command(BDOS_CMD);
    dma_function();
    dma_function = NULL;
    assert(bdos_execs == 1 && bdos_last_addr == 0x1234);

    dma_command(CPNET_DMA_SEND);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_sends == 1 && cpnet_dma_last_addr == 0x1234);

    dma_command(CPNET_DMA_RECV);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_recvs == 1 && cpnet_dma_last_addr == 0x1234);

    assert(dma_reset() == DMA_MAGIC);
    guest[0xFFFC] = 0x77;
    dma_command(0xFC);
    dma_command(0xFF);
    dma_command(DMA_CMD_DISK_INFO);
    dma_function();
    dma_function = NULL;
    assert(guest[0xFFFC] == 0x77);

    /* CHAN_CFG, CHAN_INFO routing and IOX_READ/IOX_WRITE chip/reg checks */
    chan_cfg_calls = chan_info_calls = 0;
    channel_mailbox_t cmb = {
        .status = 0xff, .chan = 3, .type = CHANNEL_IOX, .unit = 2,
        .reg = GPIOA, .flags = CHANNEL_F_AUTO_RESET, .ctrl_port = 0x42, .data_port = 0x43,
    };
    exec_dma_raw(DMA_CMD_CHAN_CFG, &cmb, sizeof cmb);
    assert(chan_cfg_calls == 1 && cmb.status == DMA_ST_OK);
    assert(last_chan_mb.chan == 3 && last_chan_mb.type == CHANNEL_IOX && last_chan_mb.data_port == 0x43);

    cmb.status = 0xff;
    exec_dma_raw(DMA_CMD_CHAN_INFO, &cmb, sizeof cmb);
    assert(chan_info_calls == 1 && cmb.status == DMA_ST_OK);

    memset(mock_iox_regs, 0, sizeof mock_iox_regs);
    dma_iox_mailbox_t imb = { .status = 0xff, .chip = 2, .reg = GPIOA, .value = 0xA5 };
    exec_dma_raw(DMA_CMD_IOX_WRITE, &imb, sizeof imb);
    assert(imb.status == DMA_ST_OK && mock_iox_regs[2][GPIOA] == 0xA5);

    imb = (dma_iox_mailbox_t){ .status = 0xff, .chip = 2, .reg = GPIOA, .value = 0x00 };
    exec_dma_raw(DMA_CMD_IOX_READ, &imb, sizeof imb);
    assert(imb.status == DMA_ST_OK && imb.value == 0xA5);

    imb = (dma_iox_mailbox_t){ .status = 0xff, .chip = 0, .reg = GPIOA, .value = 0x11 };
    exec_dma_raw(DMA_CMD_IOX_WRITE, &imb, sizeof imb);
    assert(imb.status == DMA_ST_RANGE);

    imb = (dma_iox_mailbox_t){ .status = 0xff, .chip = 8, .reg = GPIOA, .value = 0x11 };
    exec_dma_raw(DMA_CMD_IOX_READ, &imb, sizeof imb);
    assert(imb.status == DMA_ST_RANGE);

    imb = (dma_iox_mailbox_t){ .status = 0xff, .chip = 1, .reg = OLATB + 1, .value = 0x11 };
    exec_dma_raw(DMA_CMD_IOX_READ, &imb, sizeof imb);
    assert(imb.status == DMA_ST_RANGE);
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

    tmb = (dma_timer_mailbox_t){ .flags = DMA_TMR_F_SET_SECS, .ticks = 0, .secs = 42 };
    exec_dma_raw(DMA_CMD_SYS_SET_TIMER, &tmb, sizeof tmb);
    assert(tmb.status == DMA_ST_OK && tmb.ticks == 1234 && tmb.secs == 42 && tmb.subtick == 0);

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

int main(void)
{
    test_disks_cfg_and_rw();
    test_floppy_sizes_and_fallback();
    test_sys_rtc_args_and_routing();
    test_timer();
    return 0;
}
