#include <assert.h>
#include <string.h>

#include "simh/hdsk.h"
#include "simh/internal.h"
#include "diskio.h"
#include "fat/fat.h"
#include "ffwrap.h"
#include "io.h"
#include "memory.h"

static uint8_t ram[65536];
static uint8_t media[512];
static uint8_t persisted[512];
static unsigned writes, file_syncs, block_syncs;
static FRESULT transfer_error, sync_error;
static bool short_transfer, short_write, readonly;
static uint32_t last_offset;
static uint8_t last_write[512];
static FATFS fs;
mem_type_t mem_type = MEM_64K;
void (*dma_function)(void);
uint8_t dma_pending;

void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    assert((uint32_t)addr + len <= sizeof ram);
    memcpy(buf, ram + addr, len);
}

void mem_write16(uint16_t addr, const void* buf, uint16_t len)
{
    assert((uint32_t)addr + len <= sizeof ram);
    memcpy(ram + addr, buf, len);
}

FRESULT fat_guard_mutation(const char* name, bool close_cpm)
{
    (void)name;
    assert(close_cpm);
    return FR_OK;
}
FRESULT f_open(FIL* fp, const TCHAR* name, BYTE mode)
{
    if (readonly && (mode & FA_WRITE))
        return FR_DENIED;
    FSIZE_t size = SIMH_HDSK_BYTES;
    if (!strcmp(name, "SMALL.IMG"))
        size = 1024;
    else if (!strcmp(name, "COMBO.IMG"))
        size = 49UL * 1024 * 1024;
    else if ( !strcmp(name, "LARGE.IMG"))
        size = 1024UL * 1024 * 1024;
    else if (!strcmp(name, "HUGE.IMG"))
        size = 1025UL * 1024 * 1024;
    *fp = (FIL){.obj.fs = &fs, .obj.objsize = size};
    return FR_OK;
}
FRESULT ffw_close(FIL* fp) { return f_sync(fp); }
FRESULT simh_floppy_flush(uint8_t unit) { (void)unit; return FR_OK; }
void simh_floppy_closed(uint8_t unit) { (void)unit; }
FRESULT f_lseek(FIL* fp, FSIZE_t offset)
{
#if FF_USE_FASTSEEK
    if (offset == CREATE_LINKMAP)
        return FR_OK;
#endif
    fp->fptr = offset;
    return FR_OK;
}
FRESULT f_read(FIL* fp, void* buf, UINT count, UINT* br)
{
    if (transfer_error)
        return transfer_error;
    last_offset = fp->fptr;
    *br = short_transfer ? count - 1 : count;
    assert(count <= sizeof media);
    if (fp->fptr < sizeof media && fp->fptr + count <= sizeof media)
        memcpy(buf, media + fp->fptr, *br);
    else
        memset(buf, 0x5a, *br);
    fp->fptr += *br;
    return FR_OK;
}
FRESULT ffw_write_exact(FIL* fp, const void* buf, UINT count, UINT* bw)
{
    if (transfer_error)
        return transfer_error;
    last_offset = fp->fptr;
    assert(count == 512);
    *bw = short_write ? count - 1 : count;
    if (fp->fptr + count <= sizeof media)
        memcpy(media + fp->fptr, buf, *bw);
    memcpy(last_write, buf, *bw);
    fp->fptr += *bw;
    writes++;
    return short_write ? FR_DENIED : FR_OK;
}
FRESULT f_sync(FIL* fp)
{
    (void)fp;
    file_syncs++;
    if (!sync_error)
        memcpy(persisted, media, sizeof persisted);
    return sync_error;
}
DRESULT disk_sync(BYTE drive)
{
    assert(drive == 0);
    block_syncs++;
    if (sync_error)
        return RES_ERROR;
    memcpy(persisted, media, sizeof persisted);
    return RES_OK;
}
const char* ffw_error(FRESULT result) { (void)result; return ""; }
int printf_P(const char* format, ...) { (void)format; return 0; }

#if FEAT_SIMH_HDSK
static void transfer(uint8_t sector, uint16_t track, uint16_t address, bool acquire)
{
    simh_hdsk_write(sector);
    simh_hdsk_write(track);
    simh_hdsk_write(track >> 8);
    simh_hdsk_write(address);
    simh_hdsk_write(address >> 8);
    assert(dma_function);
    if (acquire)
        dma_function();
    dma_function = NULL;
    dma_pending = 0;
}

static void request(uint8_t cmd, uint8_t disk, uint8_t sector, uint16_t track,
                    uint16_t address, bool acquire)
{
    simh_hdsk_write(cmd);
    simh_hdsk_write(disk);
    transfer(sector, track, address, acquire);
}

static void check_dpb(uint8_t disk)
{
    static const uint8_t expected[] = {
        32, 0, 5, 31, 1, 0xf9, 7, 0xff, 3, 0xff,
        0, 0, 0, 6, 0, 0, 0, 128, 0
    };
    simh_hdsk_write(4);
    simh_hdsk_write(disk);
    for (unsigned i = 0; i < sizeof expected; i++)
        assert(simh_hdsk_read() == expected[i]);
    assert(simh_hdsk_read() == 1);
}

static void check_altair(void)
{
    /* An 8 MiB image on A: (slot 0) is a 512-byte block disk, not FDh AltairZ80. */
    assert(!simh_image_mount(0, "I.DSK", SIMH_MOUNT_128));
    assert(simh_image_mount(0, "I.DSK", 0));
    assert(image_is_hdsk(simh_image_get(0)) && !simh_image_get(0)->hdsk_simh);
    assert(simh_image_unmount(0) == FR_OK);

    /* A small image on I: (slot 8) auto-detects as 512-byte FDh and rejects 128-byte mode. */
    assert(!simh_image_mount(8, "SMALL.IMG", SIMH_MOUNT_128));
    assert(simh_image_mount(8, "SMALL.IMG", 0));
    assert(image_is_hdsk(simh_image_get(8)) && !simh_image_get(8)->hdsk_simh);
    assert(simh_image_unmount(8) == FR_OK);

    /* An exact 8 MiB image on I: (slot 8) can be forced to 512-byte FDh mode. */
    assert(simh_image_mount(8, "I.DSK", SIMH_MOUNT_512));
    assert(image_is_hdsk(simh_image_get(8)) && !simh_image_get(8)->hdsk_simh);
    simh_hdsk_reset();
    simh_hdsk_write(4);
    simh_hdsk_write(0);
    assert(simh_hdsk_read() == 1);
    memset(media, 0x55, sizeof media);
    request(2, 0, 1, 0, 0x200, true);
    assert(simh_hdsk_read() == 0 && last_offset == 512 && ram[0x200] == 0x5a);
    assert(simh_image_unmount(8) == FR_OK);

    /* An exact 8 MiB image on I: (slot 8) auto-detects as 128-byte AltairZ80; L: (slot 11) uses explicit 128. */
    assert(simh_image_mount(8, "I.DSK", 0));
    assert(simh_image_mount(11, "J.DSK", SIMH_MOUNT_128));
    assert(image_is_hdsk(simh_image_get(8)) && simh_image_get(8)->hdsk_simh);
    assert(image_is_hdsk(simh_image_get(11)) && simh_image_get(11)->hdsk_simh);
    simh_hdsk_reset();
    check_dpb(0);
    check_dpb(3);
    check_dpb(2); /* Unattached drive retains the standard DPB. */

    /* FDh unit 4 is out of range (only 0-3 map to I:-L:). */
    request(2, 4, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1);

    memset(media, 0x21, sizeof media);
    memcpy(persisted, media, sizeof persisted);
    request(2, 0, 0, 0, 0xff80, true);
    assert(simh_hdsk_read() == 0 && ram[0xffff] == 0x21);
    request(2, 0, 31, 2047, 0x100, true);
    assert(simh_hdsk_read() == 0 && last_offset == SIMH_HDSK_BYTES - 512);
    memset(ram + 0x100, 0x31, 128);
    short_transfer = true;
    request(2, 0, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && ram[0x100] == 0x31);
    short_transfer = false;
    request(2, 0, 0, 0, 0x100, false);
    assert(simh_hdsk_read() == 1 && ram[0x100] == 0x31);
    mem_type = MEM_NONE;
    request(2, 0, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && ram[0x100] == 0x31);
    mem_type = MEM_64K;

    /* OUT stages the guest record. IN replaces only that record and
     * synchronizes the complete card block before acknowledging it. */
    unsigned sync_before = file_syncs;
    memset(ram + 0x100, 0x41, 128);
    request(3, 0, 1, 0, 0x100, true);
    assert(writes == 0);
    memset(ram + 0x100, 0x99, 128);
    assert(simh_hdsk_read() == 0 && writes == 1 && block_syncs == 1 && file_syncs == sync_before);
    for (unsigned i = 0; i < sizeof persisted; i++)
        assert(persisted[i] == ((i >= 128 && i < 256) ? 0x41 : 0x21));
    request(2, 0, 1, 0, 0x100, true);
    assert(simh_hdsk_read() == 0 && ram[0x100] == 0x41);

    /* A second interface may change a neighboring record before IN.
     * Read the block at commit time so those changes survive. */
    memset(ram + 0x100, 0x42, 128);
    request(3, 0, 1, 0, 0x100, true);
    uint8_t block[512];
    memset(block, 0x65, sizeof block);
    assert(sector_write_block(8, 0, block));
    assert(simh_hdsk_read() == 0 && writes == 3 && block_syncs == 3);
    for (unsigned i = 0; i < sizeof persisted; i++)
        assert(persisted[i] == ((i >= 128 && i < 256) ? 0x42 : 0x65));

    unsigned before = writes;
    request(3, 0, 1, 0, 0x100, true);
    simh_hdsk_write(1);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 0, 1, 0, 0x100, false);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 0, 32, 254, 0x100, true);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 0, 0, 2048, 0x100, true);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 0, 0, 0, 0xff81, true);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 255, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && writes == before);
    request(3, 0, 0, 0, 0x100, true);
    transfer_error = FR_DISK_ERR;
    assert(simh_hdsk_read() == 1 && writes == before);
    transfer_error = FR_OK;
    request(3, 0, 0, 0, 0x100, true);
    short_transfer = true;
    assert(simh_hdsk_read() == 1 && writes == before);
    short_transfer = false;
    request(3, 0, 0, 0, 0x100, true);
    short_write = true;
    assert(simh_hdsk_read() == 1 && writes == before + 1 && block_syncs == 3);
    short_write = false;
    request(3, 0, 0, 0, 0x100, true);
    sync_error = FR_DISK_ERR;
    assert(simh_hdsk_read() == 1 && writes == before + 2 && block_syncs == 4);
    sync_error = FR_OK;

    /* Every acknowledged record is visible to DMA and persistent. */
    unsigned syncs = block_syncs;
    for (uint8_t i = 0; i < 4; i++) {
        memset(ram + 0x100, 0x51 + i, 128);
        request(3, 0, i, 0, 0x100, true);
        assert(simh_hdsk_read() == 0 && block_syncs == syncs + i + 1);
        assert(persisted[i * 128] == 0x51 + i);
    }
    assert(sector_read_block(8, 0, block));
    for (unsigned i = 0; i < sizeof persisted; i++)
        assert(block[i] == persisted[i] && persisted[i] == 0x51 + i / 128);

    sync_error = FR_DISK_ERR;
    assert(simh_image_unmount(8) == FR_DISK_ERR && simh_image_get(8)->mounted);
    sync_error = FR_OK;
    assert(simh_image_unmount(8) == FR_OK);
    readonly = true;
    assert(simh_image_mount(8, "I.DSK", 0));
    before = writes;
    request(3, 0, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && writes == before);
    simh_hdsk_write(4);
    simh_hdsk_write(0);
    assert(simh_hdsk_read() == 32);
    simh_hdsk_write(1);
    assert(simh_hdsk_read() == 1);
    request(2, 0, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 0);
    readonly = false;
}

static void check_media_change(void)
{
    assert(simh_image_mount(8, "FIRST.IMG", 0));
    assert(simh_image_mount(9, "OTHER.IMG", 0));
    unsigned before = writes;
    request(3, 0, 0, 0, 0x100, true);
    assert(simh_image_mount(8, "SECOND.IMG", 0));
    assert(simh_hdsk_read() == 1 && writes == before);

    /* A swap between the unit byte and the DMA address also cancels
     * the transfer without interpreting the trailing bytes as commands. */
    simh_hdsk_write(3);
    simh_hdsk_write(0);
    assert(simh_image_mount(8, "FIRST.IMG", 0));
    transfer(3, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && writes == before);

    /* An unrelated close or a failed close leaves the original target. */
    request(3, 0, 0, 0, 0x100, true);
    assert(simh_image_unmount(9) == FR_OK);
    sync_error = FR_DISK_ERR;
    assert(simh_image_unmount(8) == FR_DISK_ERR);
    sync_error = FR_OK;
    assert(simh_hdsk_read() == 0 && writes == before + 1);
}

static void check_romwbw(void)
{
    assert(simh_image_mount(8, "COMBO.IMG", 0));
    assert(simh_image_mount(9, "LARGE.IMG", 0));
    simh_hdsk_reset();
    request(2, 0, 8, 0, 0xfe00, true);
    assert(simh_hdsk_read() == 0 && last_offset == 8 * 512 && ram[0xffff] == 0x5a);
    request(2, 0, 255, 391, 0x100, true);
    assert(simh_hdsk_read() == 0 && last_offset == 49UL * 1024 * 1024 - 512);
    request(2, 0, 0, 392, 0x100, true);
    assert(simh_hdsk_read() == 1);
    request(2, 1, 255, 8191, 0x100, true);
    assert(simh_hdsk_read() == 0 && last_offset == 1024UL * 1024 * 1024 - 512);
    request(2, 1, 0, 8192, 0x100, true);
    assert(simh_hdsk_read() == 1);
    request(2, 0, 0, 0, 0xfe01, true);
    assert(simh_hdsk_read() == 1);
    memset(ram + 0x100, 0xab, 512);
    unsigned before = block_syncs;
    request(3, 0, 255, 391, 0x100, true);
    assert(simh_hdsk_read() == 0 && last_offset == 49UL * 1024 * 1024 - 512 && block_syncs == before + 1);
    assert(last_write[0] == 0xab && last_write[511] == 0xab);
    request(3, 0, 0, 392, 0x100, true);
    assert(simh_hdsk_read() == 1 && block_syncs == before + 1);
    request(3, 0, 0, 0, 0x100, true);
    simh_hdsk_reset();
    assert(simh_hdsk_read() == 1 && block_syncs == before + 1);
    simh_hdsk_write(4);
    simh_hdsk_write(0);
    assert(simh_hdsk_read() == 1);
    readonly = true;
    assert(simh_image_mount(8, "COMBO.IMG", 0));
    request(3, 0, 0, 0, 0x100, true);
    assert(simh_hdsk_read() == 1 && block_syncs == before + 1);
    readonly = false;
}
#endif /* FEAT_SIMH_HDSK */

#if FEAT_BLOCK_DISK
static void test_block_control(void)
{
    const uint8_t lba0_addr[6] = { 0, 0, 0, 0, 0x00, 0x02 };
    const uint8_t lba0_flag[6] = { 0, 0, 0, 0x80, 0x00, 0x02 };
    const uint8_t lba1_addr[6] = { 1, 0, 0, 0, 0x00, 0x02 };
    const uint8_t lba2_addr[6] = { 2, 0, 0, 0, 0x00, 0x02 };
    const uint8_t lba_hi_addr[6] = { 0, 0, 0, 0x01, 0x00, 0x02 };
    const uint8_t fe00_addr[6] = { 0, 0, 0, 0, 0x00, 0xfe };
    const uint8_t fe01_addr[6] = { 0, 0, 0, 0, 0x01, 0xfe };
    uint8_t info[5];

    assert(simh_image_unmount(0) == FR_OK);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba0_addr) == CTRL_ERR_IO);
    block_control_info(0, info);
    assert(!info[0] && !info[1] && !info[2] && !info[3] && !info[4]);
    block_control_info(8, info);
    assert(!info[0] && !info[1] && !info[2] && !info[3] && !info[4]);

    /* An 8 MiB image on A: (slot 0) is exposed as a 512-byte block disk. */
    assert(simh_image_mount(0, "I.DSK", 0));
    block_control_info(0, info);
    assert(control_get_u32(info) == SIMH_HDSK_BYTES / SIMH_BLOCK_SIZE && info[4] == 1);

    /* Unit 7 (H:, slot 7) is supported via BLK_READ+7 / BLK_WRITE+7. */
    assert(simh_image_mount(7, "SMALL.IMG", 0));
    block_control_info(7, info);
    assert(control_get_u32(info) == 2 && info[4] == 1);
    assert(block_control_execute(CTRL_CMD_BLK_READ + 7, lba0_addr) == CTRL_ERR_NONE);
    assert(simh_image_unmount(7) == FR_OK);

    memset(media, 0x3c, sizeof media);
    memset(persisted, 0, sizeof persisted);
    assert(simh_image_mount(0, "SMALL.IMG", 0));
    block_control_info(0, info);
    assert(control_get_u32(info) == 2 && info[4] == 1);
    memset(ram + 0x200, 0, 512);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba0_addr) == CTRL_ERR_NONE &&
           ram[0x200] == 0x3c && ram[0x3ff] == 0x3c);
    memset(ram + 0x200, 0, 512);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba0_flag) == CTRL_ERR_NONE &&
           ram[0x200] == 0x3c && ram[0x3ff] == 0x3c);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba1_addr) == CTRL_ERR_NONE &&
           last_offset == 512 && ram[0x200] == 0x5a);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba2_addr) == CTRL_ERR_RANGE);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba_hi_addr) == CTRL_ERR_RANGE);
    assert(block_control_execute(CTRL_CMD_BLK_READ, fe00_addr) == CTRL_ERR_NONE && ram[0xffff] == 0x3c);
    assert(block_control_execute(CTRL_CMD_BLK_READ, fe01_addr) == CTRL_ERR_IO);

    unsigned before_writes = writes;
    memset(ram + 0x200, 0xc3, 512);
    assert(block_control_execute(CTRL_CMD_BLK_WRITE, lba0_addr) == CTRL_ERR_NONE &&
           writes == before_writes + 1);
    assert(media[0] == 0xc3 && persisted[511] == 0xc3);
    assert(block_control_execute(CTRL_CMD_BLK_WRITE, lba2_addr) == CTRL_ERR_RANGE &&
           writes == before_writes + 1);

#if FEAT_SIMH_HDSK
    /* A native block request must discard a staged FDh write. */
    assert(simh_image_mount(8, "SMALL.IMG", 0));
    request(3, 0, 0, 0, 0x200, true);
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba0_addr) == CTRL_ERR_NONE);
    assert(simh_hdsk_read() == 1 && writes == before_writes + 1);
#endif

    readonly = true;
    assert(simh_image_mount(0, "SMALL.IMG", 0));
    block_control_info(0, info);
    assert(control_get_u32(info) == 2 && info[4] == 3);
    before_writes = writes;
    assert(block_control_execute(CTRL_CMD_BLK_READ, lba0_addr) == CTRL_ERR_NONE);
    assert(block_control_execute(CTRL_CMD_BLK_WRITE, lba0_addr) == CTRL_ERR_READONLY &&
           writes == before_writes);
    assert(block_control_execute(CTRL_CMD_BLK_WRITE, lba2_addr) == CTRL_ERR_READONLY &&
           writes == before_writes);
    readonly = false;

    assert(simh_image_mount(0, "HUGE.IMG", 0));
    block_control_info(0, info);
    assert(control_get_u32(info) == SIMH_HDSK_MAX_BLOCKS && info[4] == 9);
}
#endif /* FEAT_BLOCK_DISK */

int main(void)
{
#if FEAT_SIMH_HDSK
    check_altair();
    check_romwbw();
    check_media_change();
#endif
#if FEAT_BLOCK_DISK
    test_block_control();
#endif
    return 0;
}
