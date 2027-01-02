#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "ffwrap.h"
#include "diskio.h"
#include "simh/internal.h"
#include "simh/floppy.h"
#include "bdos/internal.h"
#include "simh/acia.h"
#include "dma.h"
#include "export_bdos.h"

_Static_assert(FF_FS_TINY == 1, "Use the firmware's FatFs configuration");

#include "fat_image.h"

static uint8_t guest[65536];

/* Create an empty 8 MiB FAT16 volume with two FAT copies. */
static FILE* make_fat16_image(void)
{
    enum { SECTOR_SIZE = 512, SECTORS = 16384, FAT_SECTORS = 32, FAT_COPIES = 2 };
    const uint8_t boot[SECTOR_SIZE] = {
        0xeb, 0x3c, 0x90, 'M', 'S', 'D', 'O', 'S', '5', '.', '0',
        [11] = SECTOR_SIZE & 0xff, SECTOR_SIZE >> 8,
        [13] = 2,                  /* Sectors per cluster */
        [14] = 1,                  /* Reserved sectors */
        [16] = FAT_COPIES,
        [17] = 0, 2,               /* 512 root entries */
        [19] = SECTORS & 0xff, SECTORS >> 8,
        [21] = 0xf8,               /* Fixed disk */
        [22] = FAT_SECTORS,
        [24] = 63,                 /* Sectors per track */
        [26] = 255,                /* Heads */
        [36] = 0x80, 0, 0x29,      /* Extended boot signature */
        [43] = 'N', 'O', ' ', 'N', 'A', 'M', 'E', ' ', ' ', ' ', ' ',
        [54] = 'F', 'A', 'T', '1', '6', ' ', ' ', ' ',
        [510] = 0x55, 0xaa,
    };
    const uint8_t first_fat_sector[SECTOR_SIZE] = { 0xf8, 0xff, 0xff, 0xff };
    const uint8_t empty_sector[SECTOR_SIZE] = { 0 };
    FILE* stream = tmpfile();
    assert(stream);
    assert(fwrite(boot, sizeof boot, 1, stream) == 1);
    for (unsigned sector = 1; sector < SECTORS; sector++) {
        const uint8_t* contents = (sector == 1 || sector == 1 + FAT_SECTORS)
            ? first_fat_sector : empty_sector;
        assert(fwrite(contents, SECTOR_SIZE, 1, stream) == 1);
    }
    assert(fflush(stream) == 0);
    return stream;
}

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

int printf_P(const char* fmt, ...)
{
    (void)fmt;
    return 0;
}

static fcb_t make_fcb(void)
{
    fcb_t fcb = { .dr = 1 };
    fcb_setname(fcb.fn, "SAME.BIN");
    return fcb;
}

static void write_shared_file(void)
{
    fcb_t fcb = make_fcb();
    assert(export_file(F_MAKE, 15, &fcb) == 0);
    memset(guest + EXPORT_DMA, 0x41, RECSIZ);
    assert(export_file(F_WRITE, 0, &fcb) == 0);
    memset(guest + EXPORT_DMA, 0x1a, RECSIZ);
    assert(export_file(F_WRITE, 15, &fcb) == 0);
    assert(export_file(F_CLOSE, 1, &fcb) == 0);
    fcb.fn[5] |= 0x80;
    fcb.cr = 1;
    assert(export_file(F_ATTRIB, 1, &fcb) == 0);
}

static void verify_user(uint8_t user)
{
    fcb_t fcb = make_fcb();
    fcb.cr = 0xff;
    assert(export_file(F_OPEN, user, &fcb) == 0 && fcb.cr == 1);
    fcb.cr = 0;
    assert(export_file(F_READ, user, &fcb) == 0 && guest[EXPORT_DMA] == 0xbf);
    assert(export_file(F_READ, user, &fcb) == 0);
    for (uint8_t i = 0; i < RECSIZ; i++)
        assert(guest[EXPORT_DMA + i] == 0x1a);
    assert(export_file(F_READ, user, &fcb) == 1);
    assert(export_file(F_CLOSE, user, &fcb) == 0);
}

static void verify_ordinary_subdirectory(void)
{
    assert(f_mkdir("/OLD") == FR_OK && f_mkdir("/OLD/_USERS.CPM") == FR_OK);
    FIL nested;
    assert(f_open(&nested, "/OLD/_USERS.CPM/LAYOUT.ID", FA_WRITE | FA_CREATE_NEW) == FR_OK);
    UINT written;
    assert(f_write(&nested, "keep", 4, &written) == FR_OK && written == 4);
    assert(f_close(&nested) == FR_OK);

    fcb_t file = make_fcb();
    assert(metadata_apply(F_MAKE, "/OLD", 31, &file, NULL) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, "/OLD", 1, &file, NULL) == BDOS_OK);
    fcb_setname(file.fn, "_USERS.CPM");
    FRESULT fr;
    assert((fr = metadata_open("/OLD", 0, &file, false, NULL)) != FR_OK);
    assert(fr == FR_NO_FILE);

    file.dr = '?';
    const dir_t* entries;
    uint8_t bytes;
    assert(search_begin("/OLD", 31, true, &file) == FR_OK);
    uint8_t slot = search_result(&entries, &bytes);
    assert(bytes == RECSIZ && entries[slot].uu == 0 &&
           memcmp(entries[slot].fn, "SAME    BI", 10) == 0);
    assert(search_next(15) == FR_NO_FILE);
    FILINFO info;
    assert(f_stat("/OLD/_USERS.CPM/LAYOUT.ID", &info) == FR_OK && info.fsize == 4);
}

static fat_mailbox_t native_file(uint8_t op, const char* path, uint8_t arg)
{
    fat_mailbox_t mb = { 0 };
    uint8_t data[7] = { 0, 1, arg };
    if (path)
        mem_write(0x100, path, strlen(path) + 1);
    switch (op) {
    case FAT_CMD_OPEN:
        fat_control_execute(0x30, data);
        if (data[0] & 0x80)
            mb.status = data[0] & 0x7f;
        else {
            mb.handle = data[0];
            mb.ofs = (uint32_t)data[1] | ((uint32_t)data[2] << 8) |
                ((uint32_t)data[3] << 16) | ((uint32_t)data[4] << 24);
        }
        break;
    case FAT_CMD_WRITE:
        data[0] = 0;
        data[1] = 2;
        fat_control_set(0x32, data[0] | (uint16_t)data[1] << 8);
        data[0] = 1;
        data[1] = 0;
        fat_control_set(0x33, data[0] | (uint16_t)data[1] << 8);
        fat_control_execute(0x44 + arg, data);
        mb.status = data[0];
        break;
    case FAT_CMD_CLOSE:
        fat_control_execute(0x48 + arg, data);
        mb.status = data[0];
        break;
    default:
        assert(op == FAT_CMD_UNLINK);
        fat_control_execute(0x3c, data);
        mb.status = data[0];
        break;
    }
    return mb;
}

static void verify_native_conflicts(void)
{
    assert(f_mkdir("/LOCK") == FR_OK);
    const char* path = "/LOCK/SAME.BIN";
    const char* alias = "0:/LOCK/../LOCK/same.bin";
    const char* root = "/LOCK";
    uint8_t data[RECSIZ];
    memset(data, 'A', sizeof data);
    fcb_t fcb = make_fcb();
    FRESULT fr;
    assert(metadata_apply(F_MAKE, root, 0, &fcb, &fr) == BDOS_OK);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_OK);

    /* A native reader sees unsynced CP/M writes and can share a CP/M reader. */
    fat_mailbox_t reader = native_file(FAT_CMD_OPEN, alias, FA_READ);
    assert(reader.status == FR_OK && reader.ofs == RECSIZ);
    fcb.cr = 0;
    assert(metadata_open(root, 0, &fcb, false, NULL) == FR_OK);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_READ, data, &fr) == BDOS_OK && data[0] == 'A');
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(metadata_apply(F_TRUNC, root, 0, &fcb, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(metadata_apply(F_ATTRIB, root, 0, &fcb, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    fcb_setname(fcb.al + 1, "MOVED.BIN");
    assert(metadata_apply(F_RENAME, root, 0, &fcb, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(metadata_apply(F_DELETE, root, 0, &fcb, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(native_file(FAT_CMD_OPEN, path, FA_WRITE | FA_CREATE_ALWAYS).status == FR_LOCKED);
    assert(native_file(FAT_CMD_CLOSE, NULL, reader.handle).status == FR_OK);

    /* A native writer takes over the file after the cache is closed. */
    assert(metadata_open(root, 0, &fcb, false, NULL) == FR_OK);
    fat_mailbox_t writer = native_file(FAT_CMD_OPEN, alias, FA_READ | FA_WRITE);
    assert(writer.status == FR_OK && writer.ofs == RECSIZ);
    assert(metadata_open(root, 0, &fcb, false, NULL) == FR_LOCKED);
    fcb.cr = 1;
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_READ, data, &fr) == BDOS_ERROR && fr == FR_LOCKED);

    /* Another file can still be created and written. Match empty files by entry. */
    fcb_setname(fcb.fn, "EMPTY.BIN");
    assert(metadata_apply(F_MAKE, root, 0, &fcb, &fr) == BDOS_OK);
    reader = native_file(FAT_CMD_OPEN, "/LOCK/EMPTY.BIN", FA_READ);
    assert(reader.status == FR_OK && reader.ofs == 0);
    assert(metadata_open(root, 0, &fcb, false, NULL) == FR_OK);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_ERROR && fr == FR_LOCKED);
    assert(native_file(FAT_CMD_UNLINK, "/LOCK/EMPTY.BIN", 0).status == FR_LOCKED);
    assert(native_file(FAT_CMD_CLOSE, NULL, reader.handle).status == FR_OK);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, root, 0, &fcb, &fr) == BDOS_OK);

    guest[0x200] = 'X';
    assert(native_file(FAT_CMD_WRITE, NULL, writer.handle).status == FR_OK);
    assert(native_file(FAT_CMD_CLOSE, NULL, writer.handle).status == FR_OK);
    fcb = make_fcb();
    assert(metadata_open(root, 0, &fcb, false, NULL) == FR_OK);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_READ, data, &fr) == BDOS_OK);
    assert(data[0] == 'X' && data[1] == 'A');
    memset(data, 'B', sizeof data);
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_WRITE, data, &fr) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, root, 0, &fcb, &fr) == BDOS_OK);

    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    FILINFO info;
    assert(f_stat(path, &info) == FR_OK && info.fsize == 2 * RECSIZ);
    fcb = make_fcb();
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_READ, data, &fr) == BDOS_OK);
    assert(data[0] == 'X');
    for (unsigned i = 1; i < RECSIZ; i++)
        assert(data[i] == 'A');
    assert(record_transfer(root, 0, &fcb, BDOS_SEQ_READ, data, &fr) == BDOS_OK);
    for (unsigned i = 0; i < RECSIZ; i++)
        assert(data[i] == 'B');
    assert(metadata_apply(F_CLOSE, root, 0, &fcb, &fr) == BDOS_OK);
}

static void verify_shared_path_mutation(void)
{
    assert(f_chdir("/LOCK") == FR_OK);
    uint8_t data[RECSIZ];
    memset(data, 'A', sizeof data);
    fcb_t file = make_fcb();
    fcb_setname(file.fn, "REN.BIN");
    assert(metadata_apply(F_MAKE, ".", 0, &file, NULL) == BDOS_OK);
    assert(record_transfer(".", 0, &file, BDOS_SEQ_WRITE, data, NULL) == BDOS_OK);

    fcb_setname(file.al + 1, "MOVED.BIN");
    assert(metadata_apply(F_RENAME, "/LOCK", 0, &file, NULL) == BDOS_OK);
    assert(bdos_close_cache() == FR_OK);
    FILINFO info;
    assert(f_stat("/LOCK/REN.BIN", &info) == FR_NO_FILE);
    assert(f_stat("/LOCK/MOVED.BIN", &info) == FR_OK && info.fsize == RECSIZ);
    assert(f_chdir("/") == FR_OK);
}

static void verify_shared_path_close_and_size(void)
{
    assert(f_chdir("/LOCK") == FR_OK);
    fcb_t file = make_fcb();
    fcb_setname(file.fn, "ALIAS.BIN");
    uint8_t data[RECSIZ];
    memset(data, 'A', sizeof data);
    assert(metadata_apply(F_MAKE, ".", 0, &file, NULL) == BDOS_OK);
    assert(record_transfer(".", 0, &file, BDOS_SEQ_WRITE, data, NULL) == BDOS_OK);

    fcb_t pattern = file;
    fcb_setname(pattern.fn, "ALIA?.BIN");
    assert(metadata_apply(F_SIZE, "/LOCK", 0, &pattern, NULL) == BDOS_OK);
    assert(fcb_randoffset(&pattern) == RECSIZ);

    memset(data, 'B', sizeof data);
    assert(record_transfer(".", 0, &file, BDOS_SEQ_WRITE, data, NULL) == BDOS_OK);
    FRESULT fr;
    unsigned before_failure = sync_requests;
    fail_sync = true;
    assert(metadata_apply(F_SIZE, "/LOCK", 0, &file, &fr) == BDOS_OK && fr == FR_OK);
    assert(fcb_randoffset(&file) == 2 * RECSIZ && sync_requests == before_failure);
    assert(metadata_apply(F_CLOSE, "/LOCK", 0, &file, &fr) == BDOS_ERROR && fr == FR_DISK_ERR);
    fail_sync = false;
    assert(sync_requests == before_failure + 1);
    unsigned before_retry = sync_requests;
    assert(metadata_apply(F_CLOSE, "/LOCK", 0, &file, NULL) == BDOS_OK);
    assert(sync_requests == before_retry + 1);

    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    FIL persisted;
    assert(f_open(&persisted, "/LOCK/ALIAS.BIN", FA_READ) == FR_OK);
    assert(f_size(&persisted) == 2 * RECSIZ);
    for (unsigned record = 0; record < 2; record++) {
        UINT count;
        assert(f_read(&persisted, data, sizeof data, &count) == FR_OK && count == sizeof data);
        for (unsigned i = 0; i < sizeof data; i++)
            assert(data[i] == 'A' + record);
    }
    assert(f_close(&persisted) == FR_OK);
}

static void verify_raw_timestamps(void)
{
    enum { CREATION_TENTHS = 13, CREATION_TIME = 14, ACCESS_DATE = 18, MODIFICATION_TIME = 22 };
    const char* path = "/LOCK/TIME.BIN";
    const DWORD original_time = fat_time;
    const BYTE creation[] = { 73, 0x71, 0x4a, 0x89, 0x5c };
    const BYTE access[] = { 0x8a, 0x5c };
    const BYTE written_time[] = { 0xa1, 0x4a, 0x8b, 0x5c };
    const BYTE replacement_time[] = { 0x20, 0x50, 0x8c, 0x5c };
    FIL file;
    UINT count;

    assert(f_open(&file, path, FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&file, "old", 3, &count) == FR_OK && count == 3);
    /* Locate the short entry while mounted and edit it with no cached window. */
    LBA_t sector = file.dir_sect;
    size_t offset = file.dir_ptr - fs.win;
    assert(f_close(&file) == FR_OK && f_mount(NULL, "", 0) == FR_OK);

    BYTE raw[512];
    assert(disk_read(0, raw, sector, 1) == RES_OK);
    BYTE* entry = raw + offset;
    assert(!memcmp(entry, "TIME    BIN", 11));
    memcpy(entry + CREATION_TENTHS, creation, sizeof creation);
    memcpy(entry + ACCESS_DATE, access, sizeof access);
    assert(disk_write(0, raw, sector, 1) == RES_OK);
    assert(disk_ioctl(0, CTRL_SYNC, NULL) == RES_OK && f_mount(&fs, "", 1) == FR_OK);

    fat_time = 0x5c8b4aa1UL;
    assert(f_open(&file, path, FA_WRITE) == FR_OK);
    assert(f_write(&file, "written", 7, &count) == FR_OK && count == 7);
    assert(f_close(&file) == FR_OK);
    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    assert(disk_read(0, raw, sector, 1) == RES_OK);
    assert(!memcmp(entry + CREATION_TENTHS, creation, sizeof creation));
    assert(!memcmp(entry + ACCESS_DATE, access, sizeof access));
    assert(!memcmp(entry + MODIFICATION_TIME, written_time, sizeof written_time));
    FILINFO info;
    assert(f_stat(path, &info) == FR_OK && info.fsize == 7);

    fat_time = 0x5c8c5020UL;
    assert(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    assert(f_write(&file, "new", 3, &count) == FR_OK && count == 3);
    assert(f_close(&file) == FR_OK);
    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    assert(disk_read(0, raw, sector, 1) == RES_OK);
    assert(entry[CREATION_TENTHS] == 0);
    assert(!memcmp(entry + CREATION_TIME, replacement_time, sizeof replacement_time));
    assert(entry[ACCESS_DATE] == 0 && entry[ACCESS_DATE + 1] == 0);
    assert(!memcmp(entry + MODIFICATION_TIME, replacement_time, sizeof replacement_time));
    assert(f_stat(path, &info) == FR_OK && info.fsize == 3);
    assert(f_unlink(path) == FR_OK);
    fat_time = original_time;
}

static void check_image_discovery(void)
{
    const char* path = "/ROMWBW/HD0.IMG";
    assert(f_mkdir("/ROMWBW") == FR_OK);
    fat_mailbox_t writer = native_file(FAT_CMD_OPEN, path, FA_CREATE_NEW | FA_WRITE);
    assert(writer.status == FR_OK);
    assert(!simh_image_mount(0, "/romwbw/./hd0.img", 0));
    assert(native_file(FAT_CMD_CLOSE, NULL, writer.handle).status == FR_OK);

    /* Discovery must see the first cluster and size committed by the cached writer. */
    fcb_t file = make_fcb();
    fcb_setname(file.fn, "HD0.IMG");
    uint8_t block[SIMH_BLOCK_SIZE];
    memset(block, 0x5a, sizeof block);
    assert(metadata_open("/ROMWBW", 0, &file, false, NULL) == FR_OK);
    for (unsigned i = 0; i < sizeof block / RECSIZ; i++)
        assert(record_transfer("/ROMWBW", 0, &file, BDOS_SEQ_WRITE, block, NULL) == BDOS_OK);
    fail_sync = true;
    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(!simh_image_get(0)->mounted);
    fail_sync = false;
    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(simh_image_get(0)->mounted);
    FRESULT fr;
    assert(record_transfer("/ROMWBW", 0, &file, BDOS_SEQ_WRITE, block, &fr) == BDOS_ERROR);
    assert(fr == FR_DENIED);
    memset(block, 0, sizeof block);
    fail_next_read = true;
    assert(!sector_read_block(0, 0, block));
    assert(f_error(&simh_image_get(0)->fp) == FR_DISK_ERR);
    assert(sector_read_block(0, 0, block) && block[sizeof block - 1] == 0x5a);
    assert(simh_image_unmount(0) == FR_OK);

    writer = native_file(FAT_CMD_OPEN, path, FA_READ | FA_WRITE);
    assert(writer.status == FR_OK);
    simh_image_discover(SIMH_DISCOVER_ROMWBW);
    assert(!simh_image_get(0)->mounted);
    assert(native_file(FAT_CMD_CLOSE, NULL, writer.handle).status == FR_OK);
    assert(f_chmod(path, AM_RDO, AM_RDO) == FR_OK);
    assert(simh_image_mount(0, path, 0) && simh_image_get(0)->readonly);
    assert(!sector_write_block(0, 0, block));
    assert(simh_image_unmount(0) == FR_OK);
    assert(f_chmod(path, 0, AM_RDO) == FR_OK && f_unlink(path) == FR_OK);
    assert(f_unlink("/ROMWBW") == FR_OK);
}

static void check_empty_mounted_image(void)
{
    FIL fp;
    FILINFO info;
    assert(!simh_image_mount(1, "/SHARE/MISSING.IMG", 0) && !simh_image_get(1)->mounted);
    assert(f_stat("/SHARE/MISSING.IMG", &info) == FR_NO_FILE);

    assert(f_open(&fp, "/SHARE/EMPTY.IMG", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_close(&fp) == FR_OK);
    assert(!simh_image_mount(1, "/SHARE/EMPTY.IMG", 0) && !simh_image_get(1)->mounted);
    assert(!simh_image_mount(2, "/share/./empty.img", 0) && !simh_image_get(2)->mounted);
    assert(f_unlink("/SHARE/EMPTY.IMG") == FR_OK);
}

/* The mount listing uses the on-disk name after the shared window has moved. */
static void check_open_image_names(void)
{
    FIL writable, readonly;
    UINT count;
    char name[13], byte;
    assert(f_open(&writable, "/SHARE/NEW.IMG", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_open(&readonly, "/SHARE/SAME.BIN", FA_READ) == FR_OK);
    assert(f_read(&readonly, &byte, 1, &count) == FR_OK && count == 1);
    assert(f_write(&writable, "X", 1, &count) == FR_OK && count == 1);
    assert(fs.winsect != readonly.dir_sect);
    assert(f_getshortname(&readonly, name) == FR_OK && !strcmp(name, "SAME.BIN"));
    assert(f_tell(&readonly) == 1);
    assert(f_read(&readonly, &byte, 1, &count) == FR_OK && count == 1 && byte == 'A');
    assert(fs.winsect != writable.dir_sect);
    assert(f_getshortname(&writable, name) == FR_OK && !strcmp(name, "NEW.IMG"));
    assert(f_tell(&readonly) == 2 && f_tell(&writable) == 1);
    assert(f_close(&readonly) == FR_OK && f_close(&writable) == FR_OK);
    assert(f_getshortname(&readonly, name) == FR_INVALID_OBJECT);
    assert(f_open(&readonly, "/SHARE/NEW.IMG", FA_READ) == FR_OK);
    assert(f_read(&readonly, &byte, 1, &count) == FR_OK && count == 1 && byte == 'X');
    assert(f_close(&readonly) == FR_OK && f_unlink("/SHARE/NEW.IMG") == FR_OK);
}

/* Build a path one byte short of the buffer, then one exactly as long. */
static void check_cwd_limit(unsigned capacity)
{
    /* Each /1234567 adds eight bytes. Reserve the last eight for the leaf. */
    assert(capacity >= 8 && capacity % 8 == 0);
    unsigned depth = capacity / 8 - 1;
    for (unsigned i = 0; i < depth; ++i)
        assert(f_mkdir("1234567") == FR_OK && f_chdir("1234567") == FR_OK);

    for (unsigned full = 0; full <= 1; ++full) {
        const char* leaf = full ? "ABCDEFG" : "ABCDEF";
        assert(f_mkdir(leaf) == FR_OK && f_chdir(leaf) == FR_OK);
        FRESULT expected = full ? FR_NOT_ENOUGH_CORE : FR_OK;
        if (capacity == BDOS_ROOT_MAX) {
            assert(bdos_capture_launch_root() == expected);
            if (!full)
                assert(strlen(launch_root()) == capacity - 1);
        } else {
            uint8_t data[7] = { 0, 2, FAT_PATH_MAX };
            fat_control_execute(0x3f, data);
            assert(data[0] == expected);
            if (!full)
                assert(data[1] == capacity - 1 && !guest[0x200 + data[1]]);
        }
        assert(f_chdir("..") == FR_OK && f_unlink(leaf) == FR_OK);
    }
    for (unsigned i = 0; i < depth; ++i)
        assert(f_chdir("..") == FR_OK && f_unlink("1234567") == FR_OK);
}

static void check_absolute_paths(void)
{
    assert(f_chdir("/SHARE") == FR_OK);
    char cwd[sizeof "/SHARE"];
    assert(resolve_absolute(NULL, cwd, sizeof cwd) == FR_OK && !strcmp(cwd, "/SHARE"));
    char short_cwd[sizeof cwd - 1];
    assert(resolve_absolute(".", short_cwd, sizeof short_cwd) != FR_OK);
    char path[sizeof "/FILE.BIN"];
    assert(resolve_absolute(".././FILE.BIN", path, sizeof path) == FR_OK);
    assert(!strcmp(path, "/FILE.BIN"));
    assert(resolve_absolute("\\SHARE\\..\\FILE.BIN", path, sizeof path) == FR_OK);
    assert(!strcmp(path, "/FILE.BIN"));
    assert(resolve_absolute("Z:\\SHARE\\..\\FILE.BIN", path, sizeof path) == FR_OK);
    assert(!strcmp(path, "/FILE.BIN"));
    char nested[sizeof "/SHARE/A.TXT"];
    assert(resolve_absolute(".\\SUB\\..\\A.TXT", nested, sizeof nested) == FR_OK);
    assert(!strcmp(nested, "/SHARE/A.TXT"));
    assert(resolve_absolute("z:SUB\\..\\A.TXT", nested, sizeof nested) == FR_OK);
    assert(!strcmp(nested, "/SHARE/A.TXT"));
    assert(resolve_absolute("Z:", cwd, sizeof cwd) == FR_OK && !strcmp(cwd, "/SHARE"));
    assert(resolve_absolute("C:\\FILE.BIN", path, sizeof path) == FR_INVALID_DRIVE);
    assert(f_getcwd(cwd, sizeof cwd) == FR_OK && !strcmp(cwd, "/SHARE"));

    char root[2];
    assert(resolve_absolute("/", root, sizeof root) == FR_OK && !strcmp(root, "/"));
    assert(resolve_absolute("\\", root, sizeof root) == FR_OK && !strcmp(root, "/"));
    assert(resolve_absolute("z:/", root, sizeof root) == FR_OK && !strcmp(root, "/"));
    assert(resolve_absolute("0:/", root, sizeof root) == FR_OK && !strcmp(root, "/"));
    assert(f_stat("Z:/SHARE", NULL) == FR_OK);
    assert(f_stat("C:/SHARE", NULL) == FR_INVALID_DRIVE);
    assert(resolve_absolute("/", root, 1) == FR_INVALID_NAME);
    assert(resolve_absolute("/", root, 0) == FR_INVALID_NAME);
    assert(f_chdir("/") == FR_OK);
    assert(f_getcwd(root, sizeof root) == FR_OK && !strcmp(root, "/"));
    root[1] = 'X';
    assert(f_getcwd(root, 1) == FR_NOT_ENOUGH_CORE && root[1] == 'X');
    assert(f_getcwd(root, 0) == FR_NOT_ENOUGH_CORE);
    check_cwd_limit(BDOS_ROOT_MAX);
    check_cwd_limit(FAT_PATH_MAX);
    assert(bdos_capture_launch_root() == FR_OK);
}

static void verify_warm_record_chdir_and_remount(void)
{
    assert(f_mkdir("/DIRA") == FR_OK && f_mkdir("/DIRB") == FR_OK);
    uint8_t buf[RECSIZ];
    FRESULT fr;

    fcb_t fa = make_fcb();
    assert(metadata_apply(F_MAKE, "/DIRA", 0, &fa, &fr) == BDOS_OK);
    memset(buf, 0xA1, sizeof buf);
    assert(record_transfer("/DIRA", 0, &fa, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, "/DIRA", 0, &fa, &fr) == BDOS_OK);

    fcb_t fb = make_fcb();
    assert(metadata_apply(F_MAKE, "/DIRB", 0, &fb, &fr) == BDOS_OK);
    memset(buf, 0xB2, sizeof buf);
    assert(record_transfer("/DIRB", 0, &fb, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, "/DIRB", 0, &fb, &fr) == BDOS_OK);

    /* Relative "." must follow f_chdir instead of reusing the previous directory's slot. */
    assert(f_chdir("/DIRA") == FR_OK);
    fcb_t rel = make_fcb();
    assert(record_transfer(".", 0, &rel, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xA1);
    assert(f_chdir("/DIRB") == FR_OK);
    rel = make_fcb();
    assert(record_transfer(".", 0, &rel, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xB2);

    /* Alias interoperability between "." (in /DIRA) and "/DIRA" on warm reads and writes. */
    assert(f_chdir("/DIRA") == FR_OK);
    fcb_t dot = make_fcb();
    memset(buf, 0xC3, sizeof buf);
    assert(record_transfer(".", 0, &dot, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    fcb_t abs = make_fcb();
    assert(record_transfer("/DIRA", 0, &abs, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xC3);
    memset(buf, 0xD4, sizeof buf);
    assert(record_transfer("/DIRA", 0, &abs, BDOS_SEQ_WRITE, buf, &fr) == BDOS_OK);
    assert(record_transfer(".", 0, &dot, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xD4);
    assert(dot.cr == 2 && dot.ex == 0 && dot.rc == 2);
    assert((dot.al[0] | (uint16_t)dot.al[1] << 8) == BDOS_DIR_BLOCKS);
    assert(metadata_apply(F_CLOSE, "/DIRA", 0, &abs, &fr) == BDOS_OK);

    /* Remount and confirm length, contents, EOF, and FCB extent/record fields. */
    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    assert(f_chdir("/") == FR_OK);
    FILINFO info;
    assert(f_stat("/DIRA/SAME.BIN", &info) == FR_OK && info.fsize == 2 * RECSIZ);
    fcb_t check = make_fcb();
    assert(metadata_open("/DIRA", 0, &check, false, NULL) == FR_OK);
    assert(check.ex == 0 && check.rc == 2);
    assert((check.al[0] | (uint16_t)check.al[1] << 8) == BDOS_DIR_BLOCKS);
    assert(record_transfer("/DIRA", 0, &check, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xC3 && check.cr == 1 && check.rc == 2);
    assert(record_transfer("/DIRA", 0, &check, BDOS_SEQ_READ, buf, &fr) == BDOS_OK);
    assert(buf[0] == 0xD4 && check.cr == 2 && check.rc == 2);
    assert(record_transfer("/DIRA", 0, &check, BDOS_SEQ_READ, buf, &fr) == BDOS_EOF);
    assert(metadata_apply(F_CLOSE, "/DIRA", 0, &check, &fr) == BDOS_OK);
}

static void verify_floppy_fast_seek_and_extend(void)
{
    enum { SECTOR = SIMH_RAW137_SIZE };
    uint8_t sec0[SECTOR], sec1[SECTOR], sec5[SECTOR], buf[SECTOR];
    memset(sec0, 0x11, sizeof sec0);
    memset(sec1, 0x22, sizeof sec1);
    memset(sec5, 0x55, sizeof sec5);

    FIL fp;
    UINT io = 0;
    assert(f_open(&fp, "/SHORT.DSK", FA_WRITE | FA_CREATE_NEW) == FR_OK);
    assert(f_write(&fp, sec0, sizeof sec0, &io) == FR_OK && io == SECTOR);
    assert(f_write(&fp, sec1, sizeof sec1, &io) == FR_OK && io == SECTOR);
    assert(f_close(&fp) == FR_OK);
    assert(!simh_image_mount(0, "/SHORT.DSK", 0) && !simh_image_get(0)->mounted);
    assert(f_unlink("/SHORT.DSK") == FR_OK);

    assert(f_open(&fp, "/FULL77.DSK", FA_WRITE | FA_CREATE_NEW) == FR_OK);
    assert(f_write(&fp, sec0, sizeof sec0, &io) == FR_OK && io == SECTOR);
    assert(f_write(&fp, sec1, sizeof sec1, &io) == FR_OK && io == SECTOR);
    memset(buf, 0, sizeof buf);
    for (unsigned s = 2; s < 77u * SIMH_RAW137_SPT; s++)
        assert(f_write(&fp, buf, sizeof buf, &io) == FR_OK && io == SECTOR);
    assert(f_close(&fp) == FR_OK);

    assert(simh_image_mount(0, "/FULL77.DSK", 0));
    assert(simh_image_get(0)->fp.cltbl != NULL);
    assert(sector_read_floppy(0, 0, 1, buf, &io) == FR_OK && io == SECTOR);
    assert(!memcmp(buf, sec1, SECTOR));
    assert(sector_read_floppy(0, 0, 0, buf, &io) == FR_OK && io == SECTOR);
    assert(!memcmp(buf, sec0, SECTOR));

    assert(sector_write_floppy(0, 0, 5, sec5, &io) == FR_OK && io == SECTOR);
    assert(simh_image_get(0)->fp.cltbl != NULL);
    /* Writing past the fixed 77-track EOF must be rejected without clearing cltbl. */
    assert(!sector_can_write_floppy(simh_image_get(0), 77, 0));
    assert(sector_write_floppy(0, 77, 0, sec5, &io) == FR_DENIED);
    assert(simh_image_get(0)->fp.cltbl != NULL);
    assert(f_size(&simh_image_get(0)->fp) == SIMH_RAW137_77_BYTES);

    /* Monitor-return sync(false) keeps staged Altair write; sync(true) commits it. */
    simh_floppy_select(0);
    simh_floppy_control(0x04);
    assert(simh_floppy_sector() == 0);
    simh_floppy_control(0x80);
    simh_floppy_write(0xde);
    simh_floppy_write(0xad);
    simh_image_sync_all(false);
    assert(sector_read_floppy(0, 0, 0, buf, &io) == FR_OK && buf[0] == 0x11);
    simh_image_sync_all(true);
    assert(sector_read_floppy(0, 0, 0, buf, &io) == FR_OK && buf[0] == 0xde && buf[1] == 0xad);
    simh_floppy_select(0xff);
    assert(simh_image_unmount(0) == FR_OK);

    assert(simh_image_mount(0, "/FULL77.DSK", 0));
    assert(simh_image_get(0)->fp.cltbl != NULL);
    assert(sector_read_floppy(0, 0, 5, buf, &io) == FR_OK && io == SECTOR);
    assert(!memcmp(buf, sec5, SECTOR));
    assert(simh_image_unmount(0) == FR_OK);
    assert(f_unlink("/FULL77.DSK") == FR_OK);
}

static void verify_block_ctrl_sync_and_sync_all(void)
{
    enum { MODIFICATION_TIME = 22 };
    const DWORD original_time = fat_time;
    const DWORD initial_time = (46UL << 25) | (12UL << 21) | (11UL << 16) | (10UL << 11) | (0UL << 5);
    const DWORD updated_time = (46UL << 25) | (12UL << 21) | (12UL << 16) | (11UL << 11) | (20UL << 5);
    fat_time = initial_time;

    FIL fp;
    uint8_t block[SIMH_BLOCK_SIZE];
    UINT io = 0;
    memset(block, 0xaa, sizeof block);
    assert(f_open(&fp, "/BLK.IMG", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    for (unsigned i = 0; i < 4; i++)
        assert(f_write(&fp, block, sizeof block, &io) == FR_OK && io == sizeof block);
    LBA_t dir_sect = fp.dir_sect;
    size_t dir_off = (size_t)(fp.dir_ptr - fs.win);
    assert(f_close(&fp) == FR_OK);

    assert(simh_image_mount(1, "/BLK.IMG", 0));
    fat_time = updated_time;
    BYTE raw[512];
    const BYTE old_mtime[] = {
        (BYTE)initial_time, (BYTE)(initial_time >> 8),
        (BYTE)(initial_time >> 16), (BYTE)(initial_time >> 24),
    };
    const BYTE new_mtime[] = {
        (BYTE)updated_time, (BYTE)(updated_time >> 8),
        (BYTE)(updated_time >> 16), (BYTE)(updated_time >> 24),
    };

    memset(block, 0x55, sizeof block);
    unsigned before_sync = sync_requests;
    assert(sector_write_block(1, 1, block));
    assert(sync_requests == before_sync + 1);
    assert(disk_read(0, raw, dir_sect, 1) == RES_OK);
    assert(!memcmp(raw + dir_off + MODIFICATION_TIME, old_mtime, sizeof old_mtime));

    fail_sync = true;
    assert(!sector_write_block(1, 2, block));
    fail_sync = false;

    simh_image_sync_all(false);
    assert(disk_read(0, raw, dir_sect, 1) == RES_OK);
    assert(!memcmp(raw + dir_off + MODIFICATION_TIME, new_mtime, sizeof new_mtime));
    assert(simh_image_unmount(1) == FR_OK);
    assert(f_unlink("/BLK.IMG") == FR_OK);
    fat_time = original_time;
}

static void verify_bdos_attrs_real_fatfs(void)
{
    assert(f_mkdir("/ATTR") == FR_OK);
    FIL fp;
    UINT io = 0;
    uint8_t data[RECSIZ];
    memset(data, 0x33, sizeof data);
    assert(f_open(&fp, "/ATTR/RW.BIN", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&fp, data, sizeof data, &io) == FR_OK && io == sizeof data);
    assert(f_close(&fp) == FR_OK);
    assert(f_chmod("/ATTR/RW.BIN", AM_SYS, AM_RDO | AM_SYS | AM_ARC) == FR_OK);

    assert(f_open(&fp, "/ATTR/RO.BIN", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&fp, data, sizeof data, &io) == FR_OK && io == sizeof data);
    assert(f_close(&fp) == FR_OK);
    assert(f_chmod("/ATTR/RO.BIN", AM_RDO | AM_SYS | AM_ARC, AM_RDO | AM_SYS | AM_ARC) == FR_OK);

    fcb_t rw = make_fcb();
    fcb_setname(rw.fn, "RW.BIN");
    assert(metadata_open("/ATTR", 0, &rw, false, NULL) == FR_OK);
    assert(!(rw.fn[8] & 0x80) && (rw.fn[9] & 0x80) && (rw.fn[10] & 0x80));

    /* Write updates cached AM_ARC for both direct and alias opens. */
    FRESULT fr;
    memset(data, 0x44, sizeof data);
    assert(record_transfer("/ATTR", 0, &rw, BDOS_SEQ_WRITE, data, &fr) == BDOS_OK);
    rw = make_fcb();
    fcb_setname(rw.fn, "RW.BIN");
    assert(metadata_open("/ATTR", 0, &rw, false, NULL) == FR_OK);
    assert(!(rw.fn[8] & 0x80) && (rw.fn[9] & 0x80) && !(rw.fn[10] & 0x80));
    assert(f_chdir("/ATTR") == FR_OK);
    fcb_t alias = make_fcb();
    fcb_setname(alias.fn, "RW.BIN");
    assert(metadata_open(".", 0, &alias, false, NULL) == FR_OK);
    assert(!(alias.fn[8] & 0x80) && (alias.fn[9] & 0x80) && !(alias.fn[10] & 0x80));
    assert(f_chdir("/") == FR_OK);

    /* AM_RDO falls back to FA_READ and preserves all three attributes. */
    fcb_t ro = make_fcb();
    fcb_setname(ro.fn, "RO.BIN");
    assert(metadata_open("/ATTR", 0, &ro, false, NULL) == FR_OK);
    assert((ro.fn[8] & 0x80) && (ro.fn[9] & 0x80) && !(ro.fn[10] & 0x80));
    assert(record_transfer("/ATTR", 0, &ro, BDOS_SEQ_WRITE, data, &fr) == BDOS_ERROR);
    assert(fr == FR_DENIED);
    assert(bdos_close_cache() == FR_OK);
    assert(f_chmod("/ATTR/RO.BIN", 0, AM_RDO) == FR_OK);
    assert(f_unlink("/ATTR/RO.BIN") == FR_OK && f_unlink("/ATTR/RW.BIN") == FR_OK);
    assert(f_unlink("/ATTR") == FR_OK);
}

int main(int argc, char** argv)
{
    assert(argc == 1 || argc == 2);
    const char* path = argc == 2 ? argv[1] : NULL;
    image = path ? fopen(path, "r+b") : make_fat16_image();
    assert(image && f_mount(&fs, "", 1) == FR_OK);
    assert(f_mkdir("/SHARE") == FR_OK && bdos_share(0, "/SHARE", false));
    check_absolute_paths();
    write_shared_file();
    check_open_image_names();
    check_empty_mounted_image();
    check_image_discovery();
    FILINFO file;
    assert(f_stat("/SHARE/SAME.BIN", &file) == FR_OK && file.fdate == (WORD)(fat_time >> 16));
    const DWORD updated = (46UL << 25) | (12UL << 21) | (10UL << 16) | (9UL << 11) | (34UL << 5) | 21UL;
    fat_time = updated;

    fcb_t fcb = make_fcb();
    uint8_t data[RECSIZ];
    assert(metadata_open("/SHARE", 31, &fcb, false, NULL) == FR_OK);
    assert(record_transfer("/SHARE", 31, &fcb, BDOS_SEQ_READ, data, NULL) == BDOS_OK);
    assert(data[0] == 0x41);
    memset(data, 0xbf, sizeof data);
    assert(record_transfer("/SHARE", 31, &fcb, BDOS_RANDOM_WRITE, data, NULL) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, "/SHARE", 31, &fcb, NULL) == BDOS_OK);
    assert(f_stat("/SHARE/_USERS.CPM", &file) == FR_NO_FILE);
    fcb_setname(fcb.fn, "_USERS.CPM");
    assert(metadata_apply(F_MAKE, "/SHARE", 16, &fcb, NULL) == BDOS_OK);
    assert(metadata_apply(F_CLOSE, "/SHARE", 0, &fcb, NULL) == BDOS_OK);
    assert(f_stat("/SHARE/_USERS.CPM", &file) == FR_OK && !(file.fattrib & AM_DIR));

    bdos_unshare_all();
    assert(f_mount(NULL, "", 0) == FR_OK && fflush(image) == 0);
    if (path) {
        assert(fclose(image) == 0);
        image = fopen(path, "r+b");
    }
    assert(image && f_mount(&fs, "", 1) == FR_OK && bdos_share(0, "/SHARE", false));
    verify_user(0);
    verify_user(15);
    fcb = make_fcb();
    assert(record_transfer("/SHARE", 31, &fcb, BDOS_SEQ_READ, data, NULL) == BDOS_OK);
    assert(data[0] == 0xbf);
    assert(f_stat("/SHARE/SAME.BIN", &file) == FR_OK && file.fsize == 129);
    assert(file.fdate == (WORD)(updated >> 16) && file.ftime == (WORD)updated);

    fcb = make_fcb();
    assert(export_file(F_OPEN, 31, &fcb) == 0x09ff);
    mem_write(EXPORT_FCB, &fcb, sizeof fcb);
    bdos_mailbox_t result = export_call(F_SFIRST, 15, EXPORT_FCB, 0);
    assert(result.ret == 0 && result.count == sizeof(dir_t));
    assert(guest[EXPORT_DMA] == 15 && !memcmp(guest + EXPORT_DMA + 1, "SAME    BI", 10));
    fcb.dr = 0xbf;
    mem_write(EXPORT_FCB, &fcb, sizeof fcb);
    result = export_call(F_SFIRST, 0, EXPORT_FCB, 0);
    assert(result.ret == 0 && result.count == RECSIZ);
    uint8_t* sector = guest + EXPORT_DMA;
    assert(sector[0] == 0x20 && sector[12] == 1 && sector[96] == 0xe5);
    assert(!memcmp(sector + 33, "SAME    BI", 10) && !memcmp(sector + 65, "_USERS  CP", 10));
    const uint8_t next[] = { 1, 2, 0xff };
    for (unsigned i = 0; i < sizeof next; i++) {
        result = export_call(F_SNEXT, 0, EXPORT_FCB, 0);
        assert(result.ret == next[i] && result.count == 0);
    }
    result = export_call(F_SFIRST, 0, EXPORT_FCB, 0);
    assert(result.count == RECSIZ);
    for (uint32_t i = 0; i < 65536UL; ++i)
        bdos_invalidate_search();
    assert(export_call(F_SNEXT, 0, EXPORT_FCB, 0).ret == 0xff);

    verify_ordinary_subdirectory();
    bdos_unshare_all();
    verify_native_conflicts();
    verify_shared_path_mutation();
    verify_shared_path_close_and_size();
    verify_warm_record_chdir_and_remount();
    verify_floppy_fast_seek_and_extend();
    verify_block_ctrl_sync_and_sync_all();
    verify_bdos_attrs_real_fatfs();
    verify_raw_timestamps();

    /* Sync flushes dirty data while preserving mounts, shares, and open handles. */
    assert(f_mkdir("/SYNCDIR") == FR_OK);
    assert(bdos_share(0, "/SYNCDIR", false));
    FIL stale_fp;
    UINT sync_io = 0;
    assert(f_open(&stale_fp, "/SYNCDIR/STALE.TXT", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&stale_fp, "hello", 5, &sync_io) == FR_OK && sync_io == 5);
    assert(f_sync(&stale_fp) == FR_OK);
    unsigned syncs_before = sync_requests;
    simh_image_sync_all(true);
    assert(bdos_close_cache() == FR_OK);
    assert(fat_sync_all() == FR_OK);
    assert(disk_sync(0) == RES_OK && sync_requests > syncs_before);
    assert(share_drive_root(0) != NULL);

    /* Simulated card pull: probe fails, STA_NOINIT is set, drop makes zero writes,
     * and subsequent access returns FR_NOT_READY. */
    probe_fail = true;
    disk_no_media = true;
    assert(disk_ioctl(0, CTRL_PROBE, NULL) == RES_NOTRDY);
    assert(disk_status(0) & STA_NOINIT);
    unsigned drops_sync_before = sync_requests;
    simh_image_drop_all();
    bdos_drop_cache();
    bdos_drop_shares();
    fat_drop_all();
    acia_drop_files();
    assert(sync_requests == drops_sync_before && share_drive_root(0) == NULL);
    assert(f_stat("/SYNCDIR/STALE.TXT", &file) == FR_NOT_READY);

    /* Reinsertion remounts cleanly, increments fs.id, and rejects the stale FIL. */
    WORD old_id = fs.id;
    disk_no_media = false;
    assert(f_stat("/SYNCDIR/STALE.TXT", &file) == FR_OK && file.fsize == 5);
    assert(fs.id != old_id);
    assert(f_read(&stale_fp, data, 1, &sync_io) == FR_INVALID_OBJECT);
    assert(f_unlink("/SYNCDIR/STALE.TXT") == FR_OK);
    assert(f_unlink("/SYNCDIR") == FR_OK);

#if FEAT_RECURSIVE
    /* Real FatFs deltree and copy_tree: refuse self/descendant copies, root, cwd,
     * cwd ancestor, AM_RDO, and mounted images; copy and delete nested trees. */
    assert(f_mkdir("/TREE") == FR_OK);
    assert(f_mkdir("/TREE/A") == FR_OK);
    assert(f_mkdir("/TREE/A/B") == FR_OK);
    assert(f_mkdir("/TREE/A/B/C") == FR_OK);
    assert(f_mkdir("/TREE/EMPTY") == FR_OK);
    FIL tfp;
    UINT tio = 0;
    assert(f_open(&tfp, "/TREE/A/B/C/DEEP.TXT", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&tfp, "deep", 4, &tio) == FR_OK && tio == 4 && f_close(&tfp) == FR_OK);
    assert(f_open(&tfp, "/TREE/A/SIB.TXT", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    assert(f_write(&tfp, "sib", 3, &tio) == FR_OK && tio == 3 && f_close(&tfp) == FR_OK);
    assert(f_open(&tfp, "/TREE/BLK.IMG", FA_CREATE_NEW | FA_WRITE) == FR_OK);
    uint8_t blk[SIMH_BLOCK_SIZE];
    memset(blk, 0, sizeof blk);
    for (unsigned i = 0; i < 4; i++)
        assert(f_write(&tfp, blk, sizeof blk, &tio) == FR_OK && tio == sizeof blk);
    assert(f_close(&tfp) == FR_OK);

    assert(ffw_copy_tree("/TREE", "/TREE", false, NULL) == FR_DENIED);
    assert(ffw_copy_tree("/TREE", "/TREE/A/COPY", false, NULL) == FR_DENIED);
    assert(ffw_copy_tree("/TREE", "/TREE2", false, NULL) == FR_OK);
    assert(f_stat("/TREE2/EMPTY", &file) == FR_OK && (file.fattrib & AM_DIR));
    assert(ffw_copy_tree("/TREE/A/SIB.TXT", "/TREE2/EMPTY", false, NULL) == FR_OK);
    assert(f_stat("/TREE2/EMPTY/SIB.TXT", &file) == FR_OK);
    assert(ffw_copy_tree("/TREE/A/SIB.TXT", "/TREE2/EMPTY", false, NULL) == FR_EXIST);
    assert(ffw_copy_tree("/TREE/A/SIB.TXT", "/TREE2/EMPTY", true, NULL) == FR_OK);
    assert(f_open(&tfp, "/TREE2/A/B/C/DEEP.TXT", FA_READ) == FR_OK);
    assert(f_read(&tfp, data, 4, &tio) == FR_OK && tio == 4 && !memcmp(data, "deep", 4));
    assert(f_close(&tfp) == FR_OK);
    assert(f_open(&tfp, "/TREE2/A/SIB.TXT", FA_READ) == FR_OK);
    assert(f_read(&tfp, data, 3, &tio) == FR_OK && tio == 3 && !memcmp(data, "sib", 3));
    assert(f_close(&tfp) == FR_OK);
    assert(ffw_deltree("/TREE2", NULL) == FR_OK);
    assert(f_stat("/TREE2", &file) == FR_NO_FILE);

    assert(ffw_deltree("/", NULL) == FR_DENIED);
    assert(f_chdir("/TREE/A/B") == FR_OK);
    assert(ffw_deltree("/TREE/A/B", NULL) == FR_DENIED);
    assert(ffw_deltree("/TREE/A", NULL) == FR_DENIED);
    assert(f_chdir("/") == FR_OK);

    assert(f_chmod("/TREE/A/B/C/DEEP.TXT", AM_RDO, AM_RDO) == FR_OK);
    assert(ffw_deltree("/TREE", NULL) == FR_DENIED);
    assert(f_stat("/TREE/A/B/C/DEEP.TXT", &file) == FR_OK);
    assert(f_chmod("/TREE/A/B/C/DEEP.TXT", 0, AM_RDO) == FR_OK);

    assert(simh_image_mount(1, "/TREE/BLK.IMG", 0));
    assert(ffw_deltree("/TREE", NULL) == FR_DENIED);
    assert(simh_image_unmount(1) == FR_OK);

    assert(ffw_deltree("/TREE", NULL) == FR_OK);
    assert(f_stat("/TREE", &file) == FR_NO_FILE);
#endif

#if FEAT_VOL_LABEL
    char vlabel[12];
    DWORD vsn = 0;
    assert(ffw_getlabel(vlabel, &vsn) == FR_OK && vlabel[0] == '\0');
    assert(ffw_setlabel("Z80CTRL") == FR_OK);
    assert(ffw_getlabel(vlabel, &vsn) == FR_OK && strcmp(vlabel, "Z80CTRL") == 0);
    assert(ffw_setlabel("") == FR_OK);
    assert(ffw_getlabel(vlabel, &vsn) == FR_OK && vlabel[0] == '\0');
#endif

    assert(f_mount(NULL, "", 0) == FR_OK && fclose(image) == 0);
    puts("FAT timestamps, shared file data, and native handle conflicts verified");
}
