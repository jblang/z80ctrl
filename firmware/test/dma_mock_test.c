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

static unsigned sync_calls, seek_calls, disk_sync_calls;
static uint8_t last_fat_cmd;
static unsigned bdos_calls;
static FRESULT force_sync_err;
static DRESULT force_disk_sync_err;
static FATFS mock_fs = { .pdrv = 0 };
#if FF_USE_FASTSEEK
static FRESULT map_result;
#endif
static bool fail_image_probe;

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
    dma_function();
    dma_function = NULL;
    DMA_PENDING_CLEAR();
    mem_read(dma_mailbox_address(), mb, (uint32_t)sz);
}

#if FEAT_ROMWBW
static void test_numbered_images(void)
{
    reset_vfiles();
    add_vfile_bytes("/ROMWBW/HD0.IMG", NULL, 1024 * 512UL, 0);
    add_vfile_bytes("/ROMWBW/HD1.IMG", NULL, 1024 * 512UL, 0);
    add_vfile_bytes("/MANUAL.IMG", NULL, 512, 0);
    assert(diskimg_mount(2, "/MANUAL.IMG", 0));
    assert(diskimg_init() == 6);
    assert(!diskimg_is_mounted(0));
    assert(diskimg_get(1)->automatic && !diskimg_get(2)->automatic);
    assert(f_size(&diskimg_get(2)->fp) == 512);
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
        } floppies[] = {
        { "/ROMWBW/HD0.IMG", 368640UL },
        { "/ROMWBW/HD1.IMG", 737280UL },
        { "/ROMWBW/HD2.IMG", 1182720UL },
        { "/ROMWBW/HD3.IMG", 1228800UL },
    };

    for (unsigned i = 0; i < 4; i++)
        add_vfile_bytes(floppies[i].path, NULL, floppies[i].size, 0);

    assert(diskimg_init() == 0x1e);
    for (unsigned i = 0; i < 4; i++) {
        const diskimg_slot_t* slot = diskimg_get(i + 1);
        assert(diskimg_is_block(slot));
        assert(f_size(&slot->fp) == floppies[i].size);
        assert(slot->format == DISKIMG_FMT_RAW512_FD);
    }
    add_vfile_bytes("/ROMWBW/fd144.img", NULL, 1474560UL, 0);
    assert(diskimg_mount(4, "/ROMWBW/fd144.img", 0));
    add_vfile_bytes("/ROMWBW/simh.dsk", NULL, 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xe5, 3);
    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", 0) == FEAT_SIMH_FLOPPY);
    assert(!diskimg_is_block(diskimg_get(5)));
    /* A 16-track length is a multiple of 512 bytes and is treated as RAW512_HD. */
    add_vfile_bytes("/OVERLAP.DSK", NULL, 16UL * 4384UL, 0);
    memset(find_vfile("/OVERLAP.DSK")->data, 0xe5, 3);
    assert(diskimg_mount(5, "/OVERLAP.DSK", 0));
    assert(diskimg_is_block(diskimg_get(5)));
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
    /* A block image cannot be accessed through the floppy controller. */
    UINT io;
    assert(diskimg_read_raw137(5, 0, 0, guest, &io) == FR_NOT_READY);
    assert(diskimg_write_raw137(5, 0, 0, guest, &io) == FR_DENIED);
    floppy_select(5);
    floppy_control(0x04);
    assert(floppy_status() == 0xff);

    assert(diskimg_mount(5, "/ROMWBW/simh.dsk", 0));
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
    assert(sync_calls == before_sync + 5); /* Units 1..5 are mounted writable. */
    assert(find_vfile("/ROMWBW/simh.dsk")->data[28 * 137] == 0);
    /* Full sync flushes the staged sector first. */
    diskimg_sync_all(true);
    assert(sync_calls == before_sync + 10);
    assert(find_vfile("/ROMWBW/simh.dsk")->data[28 * 137] == 0xab);
    floppy_select(0xff);
#endif
    reset_vfiles();
}

#endif

static void test_args_and_routing(void)
{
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

    uint8_t reply[DMA_MAILBOX_SIZE] = {0};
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

    /* Every retired or unknown opcode is ignored without acquiring the bus. */
    for (unsigned cmd = 0; cmd <= UINT8_MAX; cmd++) {
        if (cmd == DMA_CMD_SET_MB || cmd == DMA_CMD_BDOS || cmd == DMA_CMD_SYS_GET_ARGS ||
            (cmd >= FAT_CMD_OPEN && cmd <= FAT_CMD_GETFREE))
            continue;
        dma_command((uint8_t)cmd);
        assert(!DMA_PENDING_GET() && !dma_function);
    }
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

static void test_mailbox_move(void)
{
    reset_vfiles();
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    select_mailbox(0x1a1a, 0x1a1a);
    select_mailbox(0xfff5, 0x1a1a);
    select_mailbox(0xffff, 0x1a1a);

    guest[DMA_MAILBOX_ADDR] = 0xaa;
    dma_args_mailbox_t args = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK && guest[DMA_MAILBOX_ADDR] == 0xaa);
    fat_mailbox_t fat = { 0 };
    exec_dma_raw(FAT_CMD_GETFREE, &fat, sizeof fat);
    assert(last_fat_cmd == FAT_CMD_GETFREE);
    bdos_calls = 0;
    bdos_mailbox_t bdos = { .func = BDOS_PROBE };
    exec_dma_raw(DMA_CMD_BDOS, &bdos, sizeof bdos);
    assert(FEAT_CPM_FAT ? bdos_calls == 1 : bdos.ret == 0xff);

    dma_command(DMA_CMD_SET_MB);
    dma_command(0xf4);
    assert(dma_mailbox_address() == 0x1a1a && dma_probe() == DMA_MAGIC);
    dma_command(0xff);
    assert(!dma_function && !DMA_PENDING_GET() && dma_mailbox_address() == 0xfff4);

    select_mailbox(0, 0);
    char* argv[] = { "a" };
    dma_set_prg_args(1, argv);
    args = (dma_args_mailbox_t){ .maxlen = 2, .bufaddr = 11 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_RANGE);
    args.bufaddr = 12;
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK && !memcmp(guest + 12, "a", 2));
    dma_clear_prg_args();

    dma_command(DMA_CMD_SET_MB);
    dma_command(0x34);
    dma_mailbox_reset();
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK);
}

int main(void)
{
#if FEAT_ROMWBW
    test_numbered_images();
#if FF_USE_FASTSEEK
    test_image_maps();
#endif
    test_sequential_block_io();
    test_floppy_sizes();
#endif
    test_args_and_routing();
    test_mailbox_move();
    return 0;
}
