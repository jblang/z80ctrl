#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "simh/floppy.h"
#include "simh/internal.h"
#include "fat/fat.h"
#include "diskio.h"

static unsigned sync_calls, seek_calls, disk_sync_calls;
static FATFS mock_fs = { .pdrv = 0 };
static FRESULT close_result;
#if FF_USE_FASTSEEK
static FRESULT map_result;
#endif
static bool fail_image_probe;

typedef struct {
    const char* name;
    uint8_t* data;
    uint32_t size;
    uint8_t present;
    uint8_t deny_write;
} mock_vfile_t;

#define MAX_VFILES 16
static mock_vfile_t vfiles[MAX_VFILES];

int printf_P(const char* format, ...) { (void)format; return 0; }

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

static void add_vfile(const char* name, uint32_t size, bool deny_write)
{
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        if (!vfiles[i].present) {
            vfiles[i].name = name;
            vfiles[i].size = size;
            vfiles[i].present = 1;
            vfiles[i].deny_write = deny_write;
            vfiles[i].data = calloc(size ? size : 1, 1);
            assert(vfiles[i].data);
            return;
        }
    }
    assert(0);
}

static void reset_vfiles(void)
{
    for (uint8_t u = 0; u < SIMH_IMAGE_COUNT; u++)
        assert(simh_image_unmount(u) == FR_OK);
    for (unsigned i = 0; i < MAX_VFILES; i++) {
        free(vfiles[i].data);
        vfiles[i] = (mock_vfile_t){ 0 };
    }
    sync_calls = 0;
    disk_sync_calls = 0;
    seek_calls = 0;
}

FRESULT fat_guard_mutation(const char* path, bool close_bdos)
{
    assert(close_bdos);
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
    if (close_result != FR_OK)
        return close_result;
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
    return FR_OK;
}

DRESULT disk_sync(BYTE pdrv)
{
    if (pdrv != 0)
        return RES_PARERR;
    disk_sync_calls++;
    return RES_OK;
}

static void test_numbered_images(void)
{
    reset_vfiles();
#if FEAT_SIMH_HDSK
    add_vfile("/ROMWBW/HD0.IMG", SIMH_HDSK_BYTES, 0);
    add_vfile("/ROMWBW/HD2.IMG", 1024 * 512UL, 0);
#else
    add_vfile("/ROMWBW/HD0.IMG", 1024 * 512UL, 0);
#endif
    add_vfile("/ROMWBW/HD1.IMG", 1024 * 512UL, 0);
    add_vfile("/ROMWBW/HD7.IMG", 1024 * 512UL, 0);
    add_vfile("/MANUAL.IMG", 512, 0);
    assert(simh_image_mount(2, "/MANUAL.IMG", 0));
    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(simh_image_get(0)->mounted && simh_image_get(1)->mounted &&
           simh_image_get(2)->mounted && simh_image_get(7)->mounted);
    assert(simh_image_get(0)->automatic && simh_image_get(1)->automatic &&
           !simh_image_get(2)->automatic && simh_image_get(7)->automatic);
    assert(f_size(&simh_image_get(2)->fp) == 512);
#if FEAT_SIMH_HDSK
    assert(!simh_image_get(8)->mounted && !simh_image_get(9)->mounted &&
           !simh_image_get(10)->mounted && !simh_image_get(11)->mounted);
    simh_image_discover(SIMH_DISCOVER_ROMWBW_SIMH);
    assert(!simh_image_get(0)->mounted && !simh_image_get(1)->mounted &&
           simh_image_get(2)->mounted && !simh_image_get(7)->mounted);
    assert(!simh_image_get(2)->automatic && f_size(&simh_image_get(2)->fp) == 512);
    assert(simh_image_get(8)->mounted && simh_image_get(8)->automatic &&
           simh_image_get(8)->format == SIMH_IMAGE_HDSK && !simh_image_get(8)->hdsk_simh);
    assert(simh_image_get(9)->mounted && simh_image_get(9)->automatic &&
           simh_image_get(9)->format == SIMH_IMAGE_HDSK && !simh_image_get(9)->hdsk_simh);
    assert(!simh_image_get(10)->mounted && !simh_image_get(11)->mounted);
    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(simh_image_get(0)->mounted && simh_image_get(1)->mounted &&
           simh_image_get(2)->mounted && simh_image_get(7)->mounted);
    assert(!simh_image_get(8)->mounted && !simh_image_get(9)->mounted);

    add_vfile("/SIMH/I.DSK", SIMH_HDSK_BYTES, 0);
    add_vfile("/SIMH/J.DSK", SIMH_HDSK_BYTES, 0);
    add_vfile("/SIMH/K.DSK", 4096, 0);
    add_vfile("/SIMH/L.DSK", SIMH_HDSK_BYTES, 0);
    add_vfile("/CUSTOM.DSK", SIMH_HDSK_BYTES, 0);
    simh_image_discover(SIMH_DISCOVER_ALTAIR);
    assert(!simh_image_get(0)->mounted && !simh_image_get(1)->mounted &&
           simh_image_get(2)->mounted && !simh_image_get(7)->mounted);
    assert(!simh_image_get(2)->automatic && f_size(&simh_image_get(2)->fp) == 512);
    assert(simh_image_get(8)->mounted && simh_image_get(8)->automatic &&
           simh_image_get(8)->format == SIMH_IMAGE_HDSK && simh_image_get(8)->hdsk_simh);
    assert(simh_image_get(9)->mounted && simh_image_get(9)->automatic &&
           simh_image_get(9)->format == SIMH_IMAGE_HDSK && simh_image_get(9)->hdsk_simh);
    assert(!simh_image_get(10)->mounted);
    assert(simh_image_get(11)->mounted && simh_image_get(11)->automatic &&
           simh_image_get(11)->format == SIMH_IMAGE_HDSK && simh_image_get(11)->hdsk_simh);

    /* A manual mount on J: survives discovery across all three modes. */
    assert(simh_image_mount(9, "/CUSTOM.DSK", 0));
    simh_image_discover(SIMH_DISCOVER_ALTAIR);
    assert(simh_image_get(8)->mounted && simh_image_get(8)->automatic && simh_image_get(8)->hdsk_simh);
    assert(simh_image_get(9)->mounted && !simh_image_get(9)->automatic && simh_image_get(9)->hdsk_simh);
    assert(!simh_image_get(10)->mounted);
    assert(simh_image_get(11)->mounted && simh_image_get(11)->automatic && simh_image_get(11)->hdsk_simh);

    simh_image_discover(SIMH_DISCOVER_ROMWBW_SIMH);
    assert(simh_image_get(8)->mounted && simh_image_get(8)->automatic && !simh_image_get(8)->hdsk_simh);
    assert(simh_image_get(9)->mounted && !simh_image_get(9)->automatic && simh_image_get(9)->hdsk_simh);
    assert(!simh_image_get(11)->mounted);

    simh_image_discover(SIMH_DISCOVER_ALTAIR);
    assert(simh_image_get(8)->mounted && simh_image_get(8)->automatic && simh_image_get(8)->hdsk_simh);
    assert(simh_image_get(9)->mounted && !simh_image_get(9)->automatic && simh_image_get(9)->hdsk_simh);
    assert(simh_image_get(11)->mounted && simh_image_get(11)->automatic && simh_image_get(11)->hdsk_simh);

    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(simh_image_get(0)->mounted && simh_image_get(1)->mounted &&
           simh_image_get(2)->mounted && simh_image_get(7)->mounted);
    assert(!simh_image_get(8)->mounted && simh_image_get(9)->mounted && !simh_image_get(9)->automatic &&
           !simh_image_get(11)->mounted);
#endif
    reset_vfiles();
}

#if FF_USE_FASTSEEK
static void test_image_maps(void)
{
    reset_vfiles();
    add_vfile("/ONE.IMG", 4 * SIMH_BLOCK_SIZE, 0);
    add_vfile("/TWO.IMG", 4 * SIMH_BLOCK_SIZE, 1);
    assert(simh_image_mount(1, "/ONE.IMG", 0));
    assert(simh_image_mount(2, "/TWO.IMG", 0));
    const FIL* one = &simh_image_get(1)->fp;
    const FIL* two = &simh_image_get(2)->fp;
    assert(one->cltbl && two->cltbl && one->cltbl != two->cltbl);
    uint8_t block[SIMH_BLOCK_SIZE] = { 0x42 };
    assert(sector_write_block(1, 3, block) && disk_sync_calls == 1 && sync_calls == 0);
    assert(!sector_write_block(2, 3, block));

    map_result = FR_NOT_ENOUGH_CORE;
    assert(simh_image_mount(1, "/ONE.IMG", 0));
    assert(!one->cltbl && two->cltbl);
    block[0] = 0;
    assert(sector_read_block(1, 3, block) && block[0] == 0x42);
    assert(simh_image_unmount(1) == FR_OK);
    map_result = FR_DISK_ERR;
    assert(!simh_image_mount(1, "/ONE.IMG", SIMH_MOUNT_AUTO));
    assert(!simh_image_get(1)->mounted && !one->cltbl && !simh_image_has_file(one));
    /* Keep the file reserved for a retry without exposing it to the controller. */
    close_result = FR_DISK_ERR;
    assert(!simh_image_mount(1, "/ONE.IMG", SIMH_MOUNT_AUTO));
    assert(!simh_image_get(1)->mounted && !one->cltbl);
    assert(simh_image_has_file(one));
    assert(!sector_read_block(1, 0, block) && !sector_write_block(1, 0, block));
    close_result = FR_OK;
    assert(simh_image_unmount(1) == FR_OK && !simh_image_has_file(one));
    map_result = FR_OK;
    assert(simh_image_mount(1, "/ONE.IMG", 0) && one->cltbl);
    reset_vfiles();
}
#endif

static void test_sequential_block_io(void)
{
    reset_vfiles();
    add_vfile("/SEQ.IMG", 4 * SIMH_BLOCK_SIZE, 0);
    assert(simh_image_mount(1, "/SEQ.IMG", 0));
    uint8_t block[SIMH_BLOCK_SIZE] = { 0x5a };
    assert(sector_write_block(1, 0, block));
    block[0] = 0xa5;
    assert(sector_write_block(1, 1, block));
    assert(!seek_calls && disk_sync_calls == 2 && sync_calls == 0);

    assert(sector_read_block(1, 0, block) && block[0] == 0x5a);
    assert(seek_calls == 1);
    assert(!sector_read_block(1, 0x80000001UL, block));
    assert(!sector_write_block(1, 0x80000001UL, block));
    assert(seek_calls == 1 && disk_sync_calls == 2);
    assert(sector_read_block(1, 1, block) && block[0] == 0xa5);
    assert(seek_calls == 1);
    assert(sector_read_block(1, 3, block) && block[0] == 0);
    assert(seek_calls == 2);
    reset_vfiles();
}

static void test_image_formats(void)
{
    reset_vfiles();
    /* A recognized 512-byte floppy must never be exposed as a hard disk. */
    const uint32_t sizes[] = { 368640UL, 737280UL, 1182720UL, 1228800UL, 1474560UL };
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        add_vfile("/ROMWBW/HD0.IMG", sizes[i], 0);
        simh_image_discover(SIMH_DISCOVER_ROMWBW);
        assert(!simh_image_get(0)->mounted);
        assert(!simh_image_mount(0, "/ROMWBW/HD0.IMG", 0));
        reset_vfiles();
    }

    /* Slot 0 (A:) can hold either a floppy or a 512-byte block disk. */
    add_vfile("/BOOT.DSK", SIMH_RAW137_77_BYTES, 0);
    memset(find_vfile("/BOOT.DSK")->data, 0xe5, 3);
    assert(simh_image_mount(0, "/BOOT.DSK", 0) == FEAT_SIMH_FLOPPY);
    assert(!image_is_hdsk(simh_image_get(0)));
    assert(!simh_image_mount(0, "/BOOT.DSK", SIMH_MOUNT_512));
    add_vfile("/ROMWBW/HD0.IMG", 4096, 0);
    assert(simh_image_mount(0, "/ROMWBW/HD0.IMG", 0) && image_is_hdsk(simh_image_get(0)));
    assert(!simh_image_mount(0, "/ROMWBW/HD0.IMG", SIMH_MOUNT_128));
    assert(simh_image_mount(0, "/ROMWBW/HD0.IMG", SIMH_MOUNT_512) && image_is_hdsk(simh_image_get(0)));

#if FEAT_SIMH_HDSK
    /* Slots I-L (8-11) reject floppies, auto-detect 8 MiB as 128-byte HDSK, and honor explicit overrides. */
    assert(!simh_image_mount(8, "/BOOT.DSK", 0));
    assert(!simh_image_mount(8, "/BOOT.DSK", SIMH_MOUNT_512));
    add_vfile("/I.DSK", SIMH_HDSK_BYTES, 0);
    assert(simh_image_mount(8, "/I.DSK", 0));
    assert(image_is_hdsk(simh_image_get(8)) && simh_image_get(8)->hdsk_simh);
    assert(simh_image_mount(8, "/I.DSK", SIMH_MOUNT_512));
    assert(image_is_hdsk(simh_image_get(8)) && !simh_image_get(8)->hdsk_simh);
    assert(simh_image_mount(8, "/I.DSK", SIMH_MOUNT_128));
    assert(image_is_hdsk(simh_image_get(8)) && simh_image_get(8)->hdsk_simh);
    add_vfile("/LARGE.IMG", 4096, 0);
    assert(!simh_image_mount(11, "/LARGE.IMG", SIMH_MOUNT_128));
    assert(simh_image_mount(11, "/LARGE.IMG", SIMH_MOUNT_512));
    assert(image_is_hdsk(simh_image_get(11)) && !simh_image_get(11)->hdsk_simh);
    assert(simh_image_mount(11, "/LARGE.IMG", 0));
    assert(image_is_hdsk(simh_image_get(11)) && !simh_image_get(11)->hdsk_simh);
    assert(!simh_image_mount(12, "/LARGE.IMG", 0));
#else
    assert(!simh_image_mount(8, "/ROMWBW/HD0.IMG", 0));
#endif
    reset_vfiles();

    add_vfile("/ROMWBW/simh.dsk", 254UL * 4384UL, 0);
    memset(find_vfile("/ROMWBW/simh.dsk")->data, 0xe5, 3);
    assert(simh_image_mount(5, "/ROMWBW/simh.dsk", 0) == FEAT_SIMH_FLOPPY);
    assert(!image_is_hdsk(simh_image_get(5)));
    uint8_t block[SIMH_BLOCK_SIZE] = { 0 };
    assert(!sector_read_block(5, 0, block) && !sector_write_block(5, 0, block));
    assert(!disk_sync_calls);
    /* A 16-track length is a multiple of 512 bytes and is treated as a hard disk. */
    add_vfile("/OVERLAP.DSK", 16UL * 4384UL, 0);
    memset(find_vfile("/OVERLAP.DSK")->data, 0xe5, 3);
    assert(simh_image_mount(5, "/OVERLAP.DSK", 0));
    assert(image_is_hdsk(simh_image_get(5)));
    assert(simh_image_unmount(5) == FR_OK);
    /* Non-standard and 0-byte images are rejected. */
    add_vfile("/EMPTY.IMG", 0, 0);
    add_vfile("/ODD.IMG", 1000, 0);
    add_vfile("/SHORT.DSK", 76UL * 4384UL, 0);
    assert(!simh_image_mount(5, "/EMPTY.IMG", 0) && !simh_image_get(5)->mounted);
    assert(!simh_image_mount(5, "/ODD.IMG", 0) && !simh_image_get(5)->mounted);
    assert(!simh_image_mount(5, "/SHORT.DSK", 0) && !simh_image_get(5)->mounted);
    /* Header read failure rejects a 77-track Altair/SIMH image. */
    add_vfile("/ALT77.DSK", SIMH_RAW137_77_BYTES, 0);
    fail_image_probe = true;
    assert(!simh_image_mount(5, "/ALT77.DSK", 0));
    assert(!simh_image_get(5)->mounted);
    assert(!simh_image_mount(5, "/ALT77.DSK", SIMH_MOUNT_AUTO));
    assert(!simh_image_get(5)->mounted);
    /* A hard disk needs no signature. */
    add_vfile("/SMALL.IMG", 4096, 0);
    assert(simh_image_mount(5, "/SMALL.IMG", SIMH_MOUNT_AUTO));
    assert(f_tell(&simh_image_get(5)->fp) == 0);
    fail_image_probe = false;
#if FEAT_SIMH_FLOPPY
    /* A block image cannot be accessed through the floppy controller. */
    uint8_t buf[SIMH_RAW137_SIZE];
    UINT io;
    assert(sector_read_floppy(5, 0, 0, buf, &io) == FR_NOT_READY);
    assert(sector_write_floppy(5, 0, 0, buf, &io) == FR_DENIED);
    simh_floppy_select(5);
    simh_floppy_control(0x04);
    assert(simh_floppy_status() == 0xff);

    assert(simh_image_mount(5, "/ROMWBW/simh.dsk", 0));
    simh_floppy_select(5);
    simh_floppy_control(0x04);
    for (unsigned i = 0; i <= 28; i++)
        assert(simh_floppy_sector() == 2 * i);
    simh_floppy_control(0x80);
    assert(!(simh_floppy_status() & 1));
    simh_floppy_write(0xab);
    /* monitor-return sync without flush preserves the staged sector while syncing slots. */
    unsigned before_sync = sync_calls;
    simh_image_sync_all(false);
    assert(sync_calls == before_sync + 1);
    assert(find_vfile("/ROMWBW/simh.dsk")->data[28 * 137] == 0);
    /* Full sync flushes the staged sector first. */
    simh_image_sync_all(true);
    assert(sync_calls == before_sync + 2);
    assert(find_vfile("/ROMWBW/simh.dsk")->data[28 * 137] == 0xab);
    simh_floppy_select(0xff);
#endif
    reset_vfiles();
}

int main(void)
{
    test_numbered_images();
#if FF_USE_FASTSEEK
    test_image_maps();
#endif
    test_sequential_block_io();
    test_image_formats();
    return 0;
}
