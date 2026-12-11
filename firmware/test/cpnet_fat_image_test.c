#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ff.h"
#include "diskio.h"
#include "diskimg.h"
#include "cpnet.h"
#include "dma.h"

_Static_assert(FF_FS_TINY == 1, "Use the firmware's FatFs configuration");

static FILE* image;
static FATFS fs;
static DWORD fat_time = (46UL << 25) | (12UL << 21) | (9UL << 16);
static bool fail_sync;
static unsigned sync_requests;

DSTATUS disk_status(BYTE drive)
{
    return drive == 0 ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE drive)
{
    return disk_status(drive);
}

DRESULT disk_read(BYTE drive, BYTE* data, LBA_t lba, UINT count)
{
    if (drive || fseek(image, (long)lba * 512, SEEK_SET) != 0)
        return RES_ERROR;
    return fread(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE drive, const BYTE* data, LBA_t lba, UINT count)
{
    if (drive || fseek(image, (long)lba * 512, SEEK_SET) != 0)
        return RES_ERROR;
    return fwrite(data, 512, count, image) == count ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void* out)
{
    (void)out;
    if (drive != 0 || command != CTRL_SYNC)
        return RES_PARERR;
    sync_requests++;
    return fail_sync || fflush(image) != 0 ? RES_ERROR : RES_OK;
}

DWORD get_fattime(void)
{
    return fat_time;
}

/* Mounted images use FatFs directly, without an AVR stdio stream. */
void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    assert(0);
}
void fdev_set_udata(FILE* stream, void* data) { assert(0); }
void* fdev_get_udata(FILE* stream) { assert(0); return NULL; }

static uint8_t guest[65536];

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

static void request(cpnet_msg_t* packet, uint8_t function, uint8_t size)
{
    packet->fmt = CPNET_FMT_REQ;
    packet->did = CPNET_SERVER_ID;
    packet->sid = CPNET_DEFAULT_CLIENT_ID;
    packet->fnc = function;
    packet->siz = size;
    assert(cpnet_dispatch(packet));
}

static fcb_t make_fcb(void)
{
    fcb_t fcb = { .dr = 1 };
    fcb_setname(fcb.fn, "SAME.BIN");
    return fcb;
}

static void file_request(cpnet_msg_t* packet, uint8_t function, uint8_t user,
                         fcb_t* fcb, uint8_t extra)
{
    packet->msg[0] = user;
    memcpy(&packet->msg[1], fcb, sizeof *fcb);
    request(packet, function, sizeof *fcb + extra);
    if (packet->siz >= sizeof *fcb)
        memcpy(fcb, &packet->msg[1], sizeof *fcb);
}

static void write_shared_file(void)
{
    cpnet_msg_t packet = { 0 };
    fcb_t fcb = make_fcb();
    file_request(&packet, 22, 15, &fcb, 0);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0);
    memset(&packet.msg[1 + sizeof fcb], 0x41, RECSIZ);
    file_request(&packet, 21, 0, &fcb, RECSIZ);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0);
    memset(&packet.msg[1 + sizeof fcb], 0x1a, RECSIZ);
    file_request(&packet, 21, 15, &fcb, RECSIZ);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0);
    file_request(&packet, 16, 1, &fcb, 0);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0);
    fcb.fn[5] |= 0x80;
    fcb.cr = 1;
    file_request(&packet, 30, 1, &fcb, 0);
    assert(packet.siz == 0 && packet.msg[0] == 0);
}

static void verify_user(uint8_t user)
{
    cpnet_msg_t packet = { 0 };
    fcb_t fcb = make_fcb();
    fcb.cr = 0xff;
    file_request(&packet, 15, user, &fcb, 0);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0 && fcb.cr == 1);
    fcb.cr = 0;
    file_request(&packet, 20, user, &fcb, 0);
    assert(packet.siz == sizeof fcb + RECSIZ && packet.msg[0] == 0);
    assert(packet.msg[1 + sizeof fcb] == 0xbf);
    file_request(&packet, 20, user, &fcb, 0);
    assert(packet.siz == sizeof fcb + RECSIZ && packet.msg[0] == 0);
    for (uint8_t i = 0; i < RECSIZ; i++)
        assert(packet.msg[1 + sizeof fcb + i] == 0x1a);
    file_request(&packet, 20, user, &fcb, 0);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 1);
    file_request(&packet, 16, user, &fcb, 0);
    assert(packet.siz == sizeof fcb && packet.msg[0] == 0);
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
    assert(cpmfs_user_fcb_op(F_MAKE, "/OLD", 31, &file, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_user_fcb_op(F_CLOSE, "/OLD", 1, &file, false, NULL, NULL) == CPMFS_OK);
    fcb_setname(file.fn, "_USERS.CPM");
    FRESULT fr;
    assert(cpmfs_user_fcb_op(F_OPEN, "/OLD", 0, &file, false, NULL, &fr) == CPMFS_ERROR);
    assert(fr == FR_NO_FILE);

    file.dr = '?';
    dir_t entry;
    assert(cpmfs_user_search_first("/OLD", 31, true, 31, &file, &entry, &fr) == CPMFS_OK);
    assert(entry.uu == 0 && memcmp(entry.fn, "SAME    BI", 10) == 0);
    assert(cpmfs_search_next(&entry, &fr) == CPMFS_ERROR && fr == FR_NO_FILE);
    FILINFO info;
    assert(f_stat("/OLD/_USERS.CPM/LAYOUT.ID", &info) == FR_OK && info.fsize == 4);
}

static fat_mailbox_t native_file(uint8_t op, const char* path, uint8_t arg)
{
    fat_mailbox_t mb = { 0 };
    if (path) {
        mb.buf1 = 0x100;
        mb.flags = arg;
        mem_write(mb.buf1, path, strlen(path) + 1);
    } else {
        mb.handle = arg;
        mb.buf1 = 0x200;
        mb.buf2 = 1;
    }
    mem_write(DMA_MAILBOX_ADDR, &mb, sizeof mb);
    fat_execute(op);
    mem_read(DMA_MAILBOX_ADDR, &mb, sizeof mb);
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
    assert(cpmfs_fcb_op(F_MAKE, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_OK);

    /* A native reader sees unsynced CP/M writes and can share a CP/M reader. */
    fat_mailbox_t reader = native_file(FAT_CMD_OPEN, alias, FA_READ);
    assert(reader.status == FR_OK && reader.ofs == RECSIZ);
    fcb.cr = 0;
    assert(cpmfs_fcb_op(F_OPEN, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_READ, root, &fcb, false, data, &fr) == CPMFS_OK && data[0] == 'A');
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(cpmfs_fcb_op(F_TRUNC, root, &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(cpmfs_fcb_op(F_ATTRIB, root, &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    fcb_setname(fcb.al + 1, "MOVED.BIN");
    assert(cpmfs_fcb_op(F_RENAME, root, &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(cpmfs_fcb_op(F_DELETE, root, &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(native_file(FAT_CMD_OPEN, path, FA_WRITE | FA_CREATE_ALWAYS).status == FR_LOCKED);
    assert(native_file(FAT_CMD_CLOSE, NULL, reader.handle).status == FR_OK);

    /* A native writer takes over the file after the cache is closed. */
    assert(cpmfs_fcb_op(F_OPEN, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    fat_mailbox_t writer = native_file(FAT_CMD_OPEN, alias, FA_READ | FA_WRITE);
    assert(writer.status == FR_OK && writer.ofs == RECSIZ);
    assert(cpmfs_fcb_op(F_OPEN, root, &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    fcb.cr = 1;
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(cpmfs_fcb_op(F_READ, root, &fcb, false, data, &fr) == CPMFS_ERROR && fr == FR_LOCKED);

    /* Another file can still be created and written. Match empty files by entry. */
    fcb_setname(fcb.fn, "EMPTY.BIN");
    assert(cpmfs_fcb_op(F_MAKE, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    reader = native_file(FAT_CMD_OPEN, "/LOCK/EMPTY.BIN", FA_READ);
    assert(reader.status == FR_OK && reader.ofs == 0);
    assert(cpmfs_fcb_op(F_OPEN, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_ERROR && fr == FR_LOCKED);
    assert(native_file(FAT_CMD_UNLINK, "/LOCK/EMPTY.BIN", 0).status == FR_LOCKED);
    assert(native_file(FAT_CMD_CLOSE, NULL, reader.handle).status == FR_OK);
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_CLOSE, root, &fcb, false, NULL, &fr) == CPMFS_OK);

    guest[0x200] = 'X';
    assert(native_file(FAT_CMD_WRITE, NULL, writer.handle).status == FR_OK);
    assert(native_file(FAT_CMD_CLOSE, NULL, writer.handle).status == FR_OK);
    fcb = make_fcb();
    assert(cpmfs_fcb_op(F_OPEN, root, &fcb, false, NULL, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_READ, root, &fcb, false, data, &fr) == CPMFS_OK);
    assert(data[0] == 'X' && data[1] == 'A');
    memset(data, 'B', sizeof data);
    assert(cpmfs_fcb_op(F_WRITE, root, &fcb, false, data, &fr) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_CLOSE, root, &fcb, false, NULL, &fr) == CPMFS_OK);

    assert(f_mount(NULL, "", 0) == FR_OK && f_mount(&fs, "", 1) == FR_OK);
    FILINFO info;
    assert(f_stat(path, &info) == FR_OK && info.fsize == 2 * RECSIZ);
    fcb = make_fcb();
    assert(cpmfs_fcb_op(F_READ, root, &fcb, false, data, &fr) == CPMFS_OK);
    assert(data[0] == 'X');
    for (unsigned i = 1; i < RECSIZ; i++)
        assert(data[i] == 'A');
    assert(cpmfs_fcb_op(F_READ, root, &fcb, false, data, &fr) == CPMFS_OK);
    for (unsigned i = 0; i < RECSIZ; i++)
        assert(data[i] == 'B');
    assert(cpmfs_fcb_op(F_CLOSE, root, &fcb, false, NULL, &fr) == CPMFS_OK);
}

static void verify_shared_path_mutation(void)
{
    assert(f_chdir("/LOCK") == FR_OK);
    uint8_t data[RECSIZ];
    memset(data, 'A', sizeof data);
    fcb_t file = make_fcb();
    fcb_setname(file.fn, "REN.BIN");
    assert(cpmfs_fcb_op(F_MAKE, ".", &file, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_WRITE, ".", &file, false, data, NULL) == CPMFS_OK);

    fcb_setname(file.al + 1, "MOVED.BIN");
    assert(cpmfs_fcb_op(F_RENAME, "/LOCK", &file, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_close_cache() == FR_OK);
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
    assert(cpmfs_fcb_op(F_MAKE, ".", &file, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_fcb_op(F_WRITE, ".", &file, false, data, NULL) == CPMFS_OK);

    fcb_t pattern = file;
    fcb_setname(pattern.fn, "ALIA?.BIN");
    assert(cpmfs_fcb_op(F_SIZE, "/LOCK", &pattern, false, NULL, NULL) == CPMFS_OK);
    assert(fcb_randoffset(&pattern) == RECSIZ);

    assert(cpmfs_fcb_op(F_WRITE, ".", &file, false, data, NULL) == CPMFS_OK);
    FRESULT fr;
    fail_sync = true;
    assert(cpmfs_fcb_op(F_SIZE, "/LOCK", &file, false, NULL, &fr) == CPMFS_ERROR && fr == FR_DISK_ERR);
    assert(cpmfs_fcb_op(F_CLOSE, "/LOCK", &file, false, NULL, &fr) == CPMFS_ERROR && fr == FR_DISK_ERR);
    fail_sync = false;
    unsigned before_retry = sync_requests;
    assert(cpmfs_fcb_op(F_CLOSE, "/LOCK", &file, false, NULL, NULL) == CPMFS_OK);
    assert(sync_requests == before_retry + 1);

    FILINFO info;
    assert(f_stat("/LOCK/ALIAS.BIN", &info) == FR_OK && info.fsize == sizeof data * 2);
    assert(f_chdir("/") == FR_OK);
}

static void check_empty_mounted_image(void)
{
    assert(diskimg_mount(1, "/SHARE/EMPTY.IMG", DISKIMG_MNT_CREATE));
    assert(!diskimg_get(1)->fp.obj.sclust);
    fcb_t fcb = make_fcb();
    fcb_setname(fcb.fn, "EMPTY.IMG");
    FRESULT fr;
    assert(cpmfs_fcb_op(F_DELETE, "/SHARE", &fcb, false, NULL, &fr) == CPMFS_ERROR && fr == FR_DENIED);
    assert(native_file(FAT_CMD_OPEN, "/SHARE/./EMPTY.IMG", FA_CREATE_ALWAYS | FA_WRITE).status == FR_DENIED);
    assert(diskimg_unmount(1) == FR_OK);
    assert(native_file(FAT_CMD_UNLINK, "/SHARE/EMPTY.IMG", 0).status == FR_OK);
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
    assert(f_getshortname(&readonly, name) == FR_OK && !strcmp(name, "SAME.BIN"));
    assert(f_getshortname(&writable, name) == FR_OK && !strcmp(name, "NEW.IMG"));
    assert(f_tell(&readonly) == 1 && f_tell(&writable) == 1);
    assert(f_read(&readonly, &byte, 1, &count) == FR_OK && count == 1 && byte == 'A');
    assert(f_close(&readonly) == FR_OK && f_close(&writable) == FR_OK);
    assert(f_getshortname(&readonly, name) == FR_INVALID_OBJECT);
    assert(f_open(&readonly, "/SHARE/NEW.IMG", FA_READ) == FR_OK);
    assert(f_read(&readonly, &byte, 1, &count) == FR_OK && count == 1 && byte == 'X');
    assert(f_close(&readonly) == FR_OK && f_unlink("/SHARE/NEW.IMG") == FR_OK);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    image = fopen(argv[1], "r+b");
    assert(image && f_mount(&fs, "", 1) == FR_OK);
    assert(f_mkdir("/SHARE") == FR_OK && cpnet_mount(0, "/SHARE", false));
    write_shared_file();
    check_open_image_names();
    check_empty_mounted_image();
    FILINFO file;
    assert(f_stat("/SHARE/SAME.BIN", &file) == FR_OK && file.fdate == (WORD)(fat_time >> 16));
    const DWORD updated = (46UL << 25) | (12UL << 21) | (10UL << 16) | (9UL << 11) | (34UL << 5) | 21UL;
    fat_time = updated;

    fcb_t fcb = make_fcb();
    uint8_t data[RECSIZ];
    assert(cpmfs_user_fcb_op(F_OPEN, "/SHARE", 31, &fcb, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_user_fcb_op(F_READ, "/SHARE", 31, &fcb, false, data, NULL) == CPMFS_OK);
    assert(data[0] == 0x41);
    memset(data, 0xbf, sizeof data);
    assert(cpmfs_user_fcb_op(F_WRITERAND, "/SHARE", 31, &fcb, false, data, NULL) == CPMFS_OK);
    assert(cpmfs_user_fcb_op(F_CLOSE, "/SHARE", 31, &fcb, false, NULL, NULL) == CPMFS_OK);
    assert(f_stat("/SHARE/_USERS.CPM", &file) == FR_NO_FILE);
    fcb_setname(fcb.fn, "_USERS.CPM");
    assert(cpmfs_user_fcb_op(F_MAKE, "/SHARE", 16, &fcb, false, NULL, NULL) == CPMFS_OK);
    assert(cpmfs_user_fcb_op(F_CLOSE, "/SHARE", 0, &fcb, false, NULL, NULL) == CPMFS_OK);
    assert(f_stat("/SHARE/_USERS.CPM", &file) == FR_OK && !(file.fattrib & AM_DIR));

    cpnet_unmount_all();
    assert(f_mount(NULL, "", 0) == FR_OK && fclose(image) == 0);
    image = fopen(argv[1], "r+b");
    assert(image && f_mount(&fs, "", 1) == FR_OK && cpnet_mount(0, "/SHARE", false));
    verify_user(0);
    verify_user(15);
    fcb = make_fcb();
    assert(cpmfs_user_fcb_op(F_READ, "/SHARE", 31, &fcb, false, data, NULL) == CPMFS_OK);
    assert(data[0] == 0xbf);
    assert(f_stat("/SHARE/SAME.BIN", &file) == FR_OK && file.fsize == 129);
    assert(file.fdate == (WORD)(updated >> 16) && file.ftime == (WORD)updated);

    cpnet_msg_t packet = { 0 };
    request(&packet, 101, 0);
    assert(packet.siz == 0 && packet.msg[0] == 0x01);
    fcb = make_fcb();
    file_request(&packet, 15, 31, &fcb, 0);
    assert(packet.siz == 1 && packet.msg[0] == 0xff && packet.msg[1] == 9);
    fcb = make_fcb();
    file_request(&packet, 102, 15, &fcb, 8);
    assert(packet.siz == 1 && packet.msg[0] == 0xff && packet.msg[1] == 12);

    fcb = make_fcb();
    packet.msg[0] = 0;
    packet.msg[1] = 15;
    memcpy(&packet.msg[2], &fcb, sizeof fcb);
    request(&packet, 17, sizeof fcb + 1);
    assert(packet.siz == sizeof(dir_t) && packet.msg[0] == 0 && packet.msg[1] == 15);
    assert(memcmp(&packet.msg[2], "SAME    BI", 10) == 0);

    fcb = make_fcb();
    fcb.dr = 0xbf;
    packet.msg[0] = 0;
    packet.msg[1] = 0;
    memcpy(&packet.msg[2], &fcb, sizeof fcb);
    request(&packet, 17, sizeof fcb + 1);
    assert(packet.siz == RECSIZ && packet.msg[0] == 0);
    assert(packet.msg[1] == 0x20 && packet.msg[13] == 0x01);
    assert(packet.msg[33] == 0 && packet.msg[65] == 0 && packet.msg[97] == 0xe5);
    assert(memcmp(&packet.msg[34], "SAME    BI", 10) == 0);
    assert(memcmp(&packet.msg[66], "_USERS  CP", 10) == 0);

    dir_t standalone;
    fcb = make_fcb();
    assert(cpmfs_user_search_first("/SHARE", 31, false, 31, &fcb, &standalone, NULL) == CPMFS_OK);
    assert(standalone.uu == 31);
    assert(cpmfs_search_next(&standalone, NULL) == CPMFS_ERROR);
    const uint8_t next[] = { 1, 2, 0xff };
    for (uint8_t i = 0; i < sizeof next; ++i) {
        packet.msg[1] = 0;
        request(&packet, 18, 1);
        assert(packet.siz == 0 && packet.msg[0] == next[i]);
    }

    fcb.dr = 0xbf;
    packet.msg[0] = 0;
    packet.msg[1] = 0;
    memcpy(&packet.msg[2], &fcb, sizeof fcb);
    request(&packet, 17, sizeof fcb + 1);
    assert(packet.siz == RECSIZ);
    /* Repeated filesystem changes must not revive cached directory slots. */
    for (uint32_t i = 0; i < 65536UL; ++i)
        cpmfs_invalidate();
    packet.msg[1] = 0;
    request(&packet, 18, 1);
    assert(packet.siz == 0 && packet.msg[0] == 0xff);

    verify_ordinary_subdirectory();
    cpnet_unmount_all();
    verify_native_conflicts();
    verify_shared_path_mutation();
    verify_shared_path_close_and_size();
    assert(f_mount(NULL, "", 0) == FR_OK && fclose(image) == 0);
    puts("FAT timestamps, shared file data, and native handle conflicts verified");
}
