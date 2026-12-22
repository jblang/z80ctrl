#include <assert.h>
#include <stdarg.h>
#include <string.h>

#include "bdos/internal.h"
#include "searchpath.h"
#include "calendar.h"
#include "dma.h"
#include "memory.h"
#include "ffwrap.h"
#include "harvard.h"

enum { TEST_REQUEST_ADDR = 0xfef0 };
enum { FCB_ADDRESS = 0x005c, DMA_ADDRESS = 0x0080 };
static uint8_t guest[0x10000];
static const char* mock_cwd = "/";

typedef struct {
    const char* dir;
    const char* name;
    FSIZE_t size;
    BYTE attr;
    uint8_t data;
    bool present;
} mock_file;

static mock_file entries[4];
static const char* mock_drives[BDOS_MAX_DRIVES];
static uint8_t mock_readonly;
static FATFS mock_fs;
static FRESULT open_failure, close_failure, opendir_failure, readdir_failure, unlink_failure;
static FRESULT sync_failure;
static UINT write_limit;
static unsigned opens, closes, reads, writes, unlinks, renames;
static unsigned chmods, syncs, fcb_written;
static uint8_t current_drive, current_user, read_only;
static uint16_t fcb_address = FCB_ADDRESS, dma_address = DMA_ADDRESS;
static uint8_t saved[4 * RECSIZ];
static FSIZE_t seek_limit;
static uint8_t last_mode;
static FRESULT logged_error;
static unsigned trace_lines;


FRESULT f_getcwd(TCHAR* path, UINT len)
{
    if (strlen(mock_cwd) >= len)
        return FR_NOT_ENOUGH_CORE;
    strcpy(path, mock_cwd);
    return FR_OK;
}
void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(buf, guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    if (addr >= FCB_ADDRESS && addr < FCB_ADDRESS + FCB_SEQ_SIZE)
        fcb_written += len;
    memcpy(guest + addr, buf, len);
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    mem_write(addr, buf, len);
}

bool simh_image_has_file(const FIL* file) { (void)file; return false; }

const char* share_drive_root(uint8_t drive)
{
    return drive < BDOS_MAX_DRIVES ? mock_drives[drive] : NULL;
}

uint8_t share_readonly_drives(void)
{
    return mock_readonly;
}

int printf_P(const char* format, ...)
{
    if (strstr(format, "BDOS %u"))
        ++trace_lines;
    if (strcmp(format, "FatFs error %d: %S\n") == 0) {
        va_list args;
        va_start(args, format);
        logged_error = va_arg(args, int);
        va_end(args);
    }
    return 0;
}

int putchar(int c) { return c; }

static mock_file* opened_entry(FIL* file)
{
    assert(file->obj.sclust >= 1 && file->obj.sclust <= sizeof entries / sizeof entries[0]);
    mock_file* entry = &entries[file->obj.sclust - 1];
    assert(entry->present);
    return entry;
}

static void split_mock_path(const char* path, const char** out_dir, const char** out_name)
{
    const char* slash = strrchr(path, '/');
    if (slash == NULL) {
        *out_dir = ".";
        *out_name = path;
    } else if (slash == path) {
        *out_dir = "/";
        *out_name = slash + 1;
    } else {
        static char dir_buf[BDOS_ROOT_MAX];
        size_t len = (size_t)(slash - path);
        assert(len < sizeof dir_buf);
        memcpy(dir_buf, path, len);
        dir_buf[len] = '\0';
        *out_dir = dir_buf;
        *out_name = slash + 1;
    }
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    opens++;
    last_mode = mode;
    memset(file, 0, sizeof *file);
    if (open_failure != FR_OK)
        return open_failure;
    const char* dir;
    const char* base;
    split_mock_path(name, &dir, &base);
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        mock_file* entry = &entries[i];
        if (strcasecmp(entry->dir, dir) != 0 || strcasecmp(entry->name, base) != 0)
            continue;
        if (mode & FA_CREATE_NEW) {
            if (entry->present)
                return FR_EXIST;
            entry->present = true;
            entry->size = 0;
        } else if (!entry->present) {
            return FR_NO_FILE;
        }
        if (entry->attr & AM_DIR)
            return FR_NO_FILE;
        if ((mode & FA_WRITE) && (entry->attr & AM_RDO))
            return FR_DENIED;
        file->obj.fs = &mock_fs;
        file->obj.id = mock_fs.id;
        if (mock_fs.cdir != 0 && i == 0)
            i = 1; // The same name in the alternate directory has different data.
        file->obj.sclust = i + 1;
        entry = &entries[i];
        file->obj.attr = entry->attr;
        file->obj.objsize = entry->size;
        file->fptr = 0;
        file->flag = mode;
        file->err = FR_OK;
        return FR_OK;
    }
    return FR_NO_FILE;
}

FRESULT f_close(FIL* file)
{
    closes++;
    if (file->obj.sclust == 0)
        return FR_INVALID_OBJECT;
    if (close_failure != FR_OK)
        return close_failure;
    file->obj.sclust = 0;
    return FR_OK;
}

FRESULT f_lseek(FIL* file, FSIZE_t offset)
{
    opened_entry(file);
    file->fptr = offset > seek_limit ? seek_limit : offset;
    return FR_OK;
}

FRESULT f_read(FIL* file, void* buf, UINT len, UINT* read)
{
    mock_file* entry = opened_entry(file);
    assert(file->flag & FA_READ);
    reads++;
    FSIZE_t available = file->fptr < entry->size ? entry->size - file->fptr : 0;
    *read = available < len ? available : len;
    memset(buf, entry->data, *read);
    file->fptr += *read;
    return FR_OK;
}

FRESULT f_write(FIL* file, const void* buf, UINT len, UINT* written)
{
    mock_file* entry = opened_entry(file);
    assert(file->flag & FA_WRITE);
    writes++;
    *written = len < write_limit ? len : write_limit;
    if (*written > 0 && file->fptr + *written <= sizeof saved)
        memcpy(saved + file->fptr, buf, *written);
    file->fptr += *written;
    if (file->fptr > entry->size)
        entry->size = file->obj.objsize = file->fptr;
    return FR_OK;
}

FRESULT f_opendir(DIR* dir, const TCHAR* path)
{
    if (opendir_failure == FR_OK) {
        dir->obj.fs = &mock_fs;
        dir->obj.id = mock_fs.id;
        dir->dptr = 0;
        dir->dir = (BYTE*)(uintptr_t)path;
    }
    return opendir_failure;
}

FRESULT f_closedir(DIR* dir) { (void)dir; return FR_OK; }

FRESULT f_truncate(FIL* file) { (void)file; assert(0); return FR_OK; }

FRESULT f_stat(const TCHAR* path, FILINFO* info)
{
    const char* dir;
    const char* base;
    split_mock_path(path, &dir, &base);
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present &&
            strcasecmp(entries[i].dir, dir) == 0 &&
            strcasecmp(entries[i].name, base) == 0) {
            memset(info, 0, sizeof *info);
            strcpy(info->fname, entries[i].name);
            info->fattrib = entries[i].attr;
            info->fsize = entries[i].size;
            return FR_OK;
        }
    }
    return FR_NO_FILE;
}

FRESULT f_sync(FIL* file)
{
    opened_entry(file);
    syncs++;
    return sync_failure;
}

static unsigned mtime_writes;
FRESULT f_utime(const TCHAR* path, const FILINFO* info)
{
    assert(strcmp(path, "ALPHA.BIN") == 0);
    assert(info->fdate == 0x585d && info->ftime == 0xbf60);
    mtime_writes++;
    return FR_OK;
}

FRESULT f_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    chmods++;
    const char* dir;
    const char* base;
    split_mock_path(path, &dir, &base);
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present &&
            strcasecmp(entries[i].dir, dir) == 0 &&
            strcasecmp(entries[i].name, base) == 0) {
            entries[i].attr = (entries[i].attr & ~mask) | (attr & mask);
            return FR_OK;
        }
    }
    return FR_NO_FILE;
}

FRESULT f_readdir(DIR* dir, FILINFO* info)
{
    if (readdir_failure != FR_OK)
        return readdir_failure;
    const char* target_dir = dir->dir ? (const char*)(uintptr_t)dir->dir : ".";
    while (dir->dptr < sizeof entries / sizeof entries[0]) {
        const mock_file* entry = &entries[dir->dptr++];
        if (entry->present && strcasecmp(entry->dir, target_dir) == 0) {
            memset(info, 0, sizeof *info);
            strcpy(info->fname, entry->name);
            info->fattrib = entry->attr;
            info->fsize = entry->size;
            return FR_OK;
        }
    }
    info->fname[0] = '\0';
    return FR_OK;
}

FRESULT f_unlink(const TCHAR* path)
{
    unlinks++;
    if (unlink_failure != FR_OK)
        return unlink_failure;
    const char* dir;
    const char* base;
    split_mock_path(path, &dir, &base);
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present &&
            strcasecmp(entries[i].dir, dir) == 0 &&
            strcasecmp(entries[i].name, base) == 0) {
            entries[i].present = false;
            return FR_OK;
        }
    }
    return FR_NO_FILE;
}

FRESULT f_rename(const TCHAR* from, const TCHAR* to)
{
    assert(strcmp(from, "ALPHA.BIN") == 0 && strcmp(to, "NEW.BIN") == 0);
    renames++;
    entries[0].name = "new.bin";
    return FR_OK;
}

static uint16_t command(uint8_t number)
{
    bdos_mailbox_t mailbox = {
        .func = number,
        .rodsk = read_only,
        .de = fcb_address,
        .dma = dma_address,
        .ret = 0x1234,
        .curdrv = current_drive,
        .usernum = current_user,
    };
    mem_write(TEST_REQUEST_ADDR, &mailbox, sizeof mailbox);
    bdos_execute(TEST_REQUEST_ADDR);
    mem_read(TEST_REQUEST_ADDR, &mailbox, sizeof mailbox);
    assert(mailbox.func == number && mailbox.rodsk == read_only &&
        mailbox.de == fcb_address && mailbox.dma == dma_address &&
        mailbox.curdrv == current_drive && mailbox.usernum == current_user);
    return mailbox.ret;
}

static void reset(void)
{
    open_failure = close_failure = opendir_failure = readdir_failure = unlink_failure = FR_OK;
    assert(command(DRV_ALLRESET) == BDOS_OK);
    memset(guest, 0, sizeof guest);
    memset(saved, 0xfe, sizeof saved);
    memset(mock_drives, 0, sizeof mock_drives);
    mock_readonly = 0;
    entries[0] = (mock_file){ ".", "alpha.bin", 2 * RECSIZ, 0, 0xa1, true };
    entries[1] = (mock_file){ ".", "beta.bin", 2 * RECSIZ, 0, 0xb2, true };
    entries[2] = (mock_file){ ".", "new.bin", 0, 0, 0, false };
    entries[3] = (mock_file){ "/B", "remote.bin", 2 * RECSIZ, 0, 0xc3, false };
    opens = closes = reads = writes = unlinks = renames = chmods = syncs = 0;
    current_drive = current_user = read_only = 0;
#if FEAT_SEARCH_PATH
    assert(searchpath_set((char[]){0}));
#endif
    mock_cwd = ".";
    assert(bdos_capture_launch_root() == FR_OK);
    mock_cwd = "/";
    mock_fs = (FATFS){ .id = 1, .fs_type = FS_FAT32 };
    seek_limit = UINT32_MAX;
    fcb_address = FCB_ADDRESS;
    dma_address = DMA_ADDRESS;
    write_limit = RECSIZ;
    logged_error = FR_OK;
    sync_failure = FR_OK;
}

static void set_fcb(const char* name, uint8_t extent)
{
    fcb_t fcb = { .ex = extent };
    fcb_setname(fcb.fn, name);
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
}

static fcb_t get_fcb(void)
{
    fcb_t fcb;
    mem_read(FCB_ADDRESS, &fcb, sizeof fcb);
    return fcb;
}

static void check_retry_and_close(void)
{
    reset();
    set_fcb("alpha.bin", 0);
    fcb_t original = get_fcb();
    open_failure = FR_DISK_ERR;
    assert(command(F_OPEN) == 0x01ff && logged_error == FR_DISK_ERR);
    assert(memcmp(&guest[FCB_ADDRESS], &original, sizeof original) == 0);
    assert(opens == 1 && closes == 0);

    open_failure = FR_OK;
    assert(command(F_OPEN) == BDOS_OK && opens == 2);
    assert(last_mode == (FA_READ | FA_WRITE));
    assert(command(F_OPEN) == BDOS_OK && opens == 2);
    assert(command(F_READ) == BDOS_OK && opens == 2 && reads == 1);
    assert(get_fcb().cr == 1 && guest[DMA_ADDRESS] == 0xa1);

    assert(command(F_CLOSE) == BDOS_OK && closes == 1);
    assert(command(F_CLOSE) == BDOS_OK && closes == 1);
    assert(command(F_READ) == BDOS_OK && opens == 3 && reads == 2);
    assert(last_mode == FA_READ);
    assert(command(F_READ) == BDOS_EOF && reads == 2);
    assert(command(DRV_ALLRESET) == BDOS_OK && closes == 2);
    assert(command(DRV_ALLRESET) == BDOS_OK && closes == 2);
}

static void check_modes_and_switching(void)
{
    reset();
    entries[0].attr = AM_RDO;
    set_fcb("a?pha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && last_mode == FA_READ);
    assert(memcmp(get_fcb().fn, "ALPHA   \xc2I\xce", 11) == 0);
    assert(command(F_READ) == BDOS_OK && opens == 1 && guest[DMA_ADDRESS] == 0xa1);

    set_fcb("beta.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && opens == 2 && closes == 0);
    set_fcb("alpha.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xa1);
    assert(command(F_WRITE) == 0x03ff && !writes);
    set_fcb("beta.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xb2);
    assert(command(F_MAKE) == BDOS_ERROR && logged_error == FR_EXIST);
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    close_failure = FR_DISK_ERR;
    assert(command(F_CLOSE) == 0x01ff);
    close_failure = FR_OK;
    assert(command(F_CLOSE) == BDOS_OK);
    entries[0].attr = 0;
    assert(command(F_WRITE) == BDOS_OK && writes == 1);

    set_fcb("new.bin", 0);
    assert(command(F_MAKE) == BDOS_OK && last_mode == (FA_READ | FA_WRITE | FA_CREATE_NEW));
    write_limit = 12;
    assert(command(F_WRITE) == BDOS_DISK_FULL);
    assert(get_fcb().cr == 0 && entries[2].size == 12);
}

static void check_record_counts(void)
{
    const struct {
        uint32_t bytes;
        uint8_t extent, records;
    } cases[] = {
        { 0, 0, 0 }, { 1, 0, 1 }, { 128, 0, 1 }, { 129, 0, 2 },
        { 16256, 0, 127 }, { 16383, 0, 128 }, { 16384, 0, 128 },
        { 16385, 1, 1 }, { 32639, 1, 127 }, { 32767, 1, 128 },
        { 32768, 1, 128 }, { 32769, 2, 1 }, { 65536, 3, 128 },
    };
    reset();
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        entries[0].size = cases[i].bytes;
        set_fcb("alpha.bin", '?');
        assert(command(F_SFIRST) == BDOS_OK);
        dir_t entry;
        mem_read(DMA_ADDRESS, &entry, sizeof entry);
        assert(entry.ex == cases[i].extent && entry.rc == cases[i].records);
        assert(command(F_SNEXT) == BDOS_ERROR);
    }
    set_fcb("alpha.bin", 0);
    entries[0].size = 32768;
    assert(command(F_SIZE) == BDOS_OK);
    fcb_t sized = get_fcb();
    assert(sized.r0 == 0 && sized.r1 == 1 && sized.r2 == 0);

    set_fcb("a?pha.bin", 0);
    sized = get_fcb();
    opendir_failure = FR_NOT_READY;
    assert(command(F_SIZE) == 0x01ff && logged_error == FR_NOT_READY);
    assert(memcmp(&guest[FCB_ADDRESS], &sized, sizeof sized) == 0);
    assert(command(F_SNEXT) == BDOS_ERROR);
    opendir_failure = FR_OK;
    readdir_failure = FR_NO_PATH;
    assert(command(F_SIZE) == BDOS_ERROR && logged_error == FR_NO_PATH);
    assert(memcmp(&guest[FCB_ADDRESS], &sized, sizeof sized) == 0);
    readdir_failure = FR_OK;

    set_fcb("missing.bin", 0);
    assert(command(F_SIZE) == BDOS_ERROR);
    assert(command(F_CLOSE) == BDOS_ERROR);
    set_fcb("alpha.bin", 2);
    assert(command(F_ATTRIB) == BDOS_OK && chmods == 1);
    trace_lines = 0;
#if FEAT_DEBUG_BDOS
    bdos_debug = 1;
#endif
    assert(command(0xfe) == BDOS_ERROR && logged_error == FR_INVALID_PARAMETER);
#if FEAT_DEBUG_BDOS
    assert(trace_lines == 3); /* Before, Error, After. */
    fcb_address = UINT16_MAX;
    assert(command(F_OPEN) == BDOS_ERROR);
    assert(trace_lines == 4); /* Only After, with no decoded FCB. */
    fcb_address = FCB_ADDRESS;
    bdos_debug = 0;
#else
    assert(trace_lines == 0);
#endif
}

static void check_rename_and_delete(void)
{
    reset();
    entries[0].size = 32768;
    set_fcb("alpha.bin", '?');
    assert(command(F_OPEN) == BDOS_OK);
    unlink_failure = FR_WRITE_PROTECTED;
    assert(command(F_DELETE) == 0x02ff && logged_error == FR_WRITE_PROTECTED);
    assert(unlinks == 1 && closes == 2 && entries[0].present);
    unlink_failure = FR_OK;
    assert(command(F_DELETE) == BDOS_OK && unlinks == 2 && !entries[0].present);
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_NO_FILE);

    reset();
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    fcb_t fcb = get_fcb();
    fcb_setname(fcb.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RENAME) == BDOS_OK && renames == 1 && closes == 3);
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_NO_FILE);
    set_fcb("new.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xa1);
}

static void check_attributes_and_drives(void)
{
    reset();
    entries[0].attr = AM_HID | AM_ARC;
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    fcb_t fcb = get_fcb();
    assert(fcb.rc == 2);
    fcb.fn[8] |= 0x80;
    fcb.fn[9] |= 0x80;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_ATTRIB) == BDOS_OK && closes == 2 && chmods == 1);
    assert(entries[0].attr == (AM_HID | AM_ARC | AM_RDO | AM_SYS));
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && last_mode == FA_READ);
    uint8_t name[11];
    memcpy(name, get_fcb().fn, sizeof name);
    assert((name[8] & 0x80) && (name[9] & 0x80) && !(name[10] & 0x80));
    assert(command(F_WRITE) == 0x03ff && writes == 0);
    fcb = get_fcb();
    fcb.al[0] = 0;
    fcb_setname(fcb.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RENAME) == 0x03ff && renames == 0);
    set_fcb("alpha.bin", 0);
    assert(command(F_ATTRIB) == BDOS_OK);
    assert(entries[0].attr == (AM_HID | AM_ARC));

    current_drive = 1;
    assert(command(F_DELETE) == 0x04ff && unlinks == 0);
    fcb = get_fcb();
    fcb.dr = 1; // An explicit A: is available even when another drive was selected.
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READ) == BDOS_OK);
    current_user = 31;
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xa1);
    assert(command(F_SFIRST) == BDOS_OK && guest[DMA_ADDRESS] == 31);
    current_user = 0;
    read_only = 1;
    assert(command(F_DELETE) == 0x02ff && logged_error == FR_WRITE_PROTECTED && unlinks == 0);
    assert(command(F_OPEN) == BDOS_OK);
    assert(command(DRV_ALLRESET) == BDOS_OK);

    reset();
    entries[0].attr = AM_DIR;
    set_fcb("alpha.bin", 0);
    assert(command(F_ATTRIB) == BDOS_ERROR && chmods == 0);
    fcb = get_fcb();
    fcb_setname(fcb.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RENAME) == BDOS_ERROR && renames == 0);
}

static void check_record_io(void)
{
    reset();
    entries[0].size = 1;
    set_fcb("alpha.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xa1);
    assert(guest[DMA_ADDRESS + 1] == 0x1a && guest[DMA_ADDRESS + RECSIZ - 1] == 0x1a);

    fcb_t fcb = get_fcb();
    fcb.r0 = 2;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    memset(guest + DMA_ADDRESS, 0x7c, RECSIZ);
    assert(command(F_WRITEZF) == BDOS_OK && entries[0].size == 3 * RECSIZ);
    for (size_t i = 1; i < 2 * RECSIZ; i++)
        assert(saved[i] == 0);
    for (size_t i = 2 * RECSIZ; i < 3 * RECSIZ; i++)
        assert(saved[i] == 0x7c);
    assert(get_fcb().cr == 2 && get_fcb().r0 == 2);

    fcb = get_fcb();
    fcb.r2 = 1;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READRAND) == BDOS_RECORD_RANGE);
    fcb.r2 = 0;
    fcb.r1 = 1;
    fcb.r0 = 0;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READRAND) == BDOS_UNWRITTEN_EXTENT);
    fcb.r1 = 0;
    fcb.r0 = 3;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READRAND) == BDOS_EOF);
    fcb.r0 = 1;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    seek_limit = 0;
    unsigned previous_writes = writes;
    assert(command(F_WRITERAND) == BDOS_ERROR && writes == previous_writes);
    seek_limit = UINT32_MAX;
    assert(command(F_OPEN) == BDOS_OK);
    unsigned prior_syncs = syncs;
    assert(command(F_SIZE) == BDOS_OK && get_fcb().r0 == 3 && syncs == prior_syncs);
    sync_failure = FR_DISK_ERR;
    assert(command(F_SIZE) == BDOS_OK && get_fcb().r0 == 3 && syncs == prior_syncs);

    sync_failure = FR_OK;
    assert(command(F_CLOSE) == BDOS_OK);
    entries[0].size = FILE_LIMIT;
    fcb = get_fcb();
    fcb.s2 = 15;
    fcb.ex = 31;
    fcb.cr = 127;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RANDREC) == BDOS_OK);
    fcb = get_fcb();
    assert(fcb.r0 == 255 && fcb.r1 == 255 && fcb.r2 == 0);
    assert(command(F_READ) == BDOS_OK && get_fcb().s2 == 16);
    assert(command(F_RANDREC) == BDOS_OK);
    fcb = get_fcb();
    assert(fcb.r0 == 0 && fcb.r1 == 0 && fcb.r2 == 1);
    assert(command(F_READ) == BDOS_EOF);
    assert(command(F_WRITE) == BDOS_DISK_FULL);
}

static void check_search_and_directory_cache(void)
{
    reset();
    entries[0].size = EXTSIZ + 1;
    set_fcb("alpha.bin", 1);
    assert(command(F_SFIRST) == BDOS_OK);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.ex == 1 && dir.rc == 1);
    set_fcb("alpha.bin", 4);
    assert(command(F_SFIRST) == BDOS_ERROR);
    assert(command(F_SNEXT) == BDOS_ERROR);
    entries[0].size = 4 * EXTSIZ + 1;
    entries[2].present = true;
    entries[3] = (mock_file){ ".", "fifth.bin", RECSIZ, 0, 0xc3, true };
    set_fcb("alpha.bin", '?');
    assert(command(F_SFIRST) == BDOS_OK);
    set_fcb("beta.bin", 0);
    assert(command(F_SIZE) == BDOS_OK);
    assert(command(F_SNEXT) == 1);
    mem_read(DMA_ADDRESS + sizeof dir, &dir, sizeof dir);
    assert(dir.ex == 4 && dir.rc == 1);
    assert(guest[DMA_ADDRESS + 3 * sizeof dir] == 0x21);
    set_fcb("new.bin", 0);
    assert(command(F_SFIRST) == 0);
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.uu == 0 && memcmp(dir.fn, "NEW     BI", 10) == 0);
    set_fcb("fifth.bin", 0);
    assert(command(F_SFIRST) == 1);
    mem_read(DMA_ADDRESS + sizeof dir, &dir, sizeof dir);
    assert(dir.uu == 0 && memcmp(dir.fn, "FIFTH   BI", 10) == 0);
    assert(guest[DMA_ADDRESS + 2 * sizeof dir] == 0xe5);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    unsigned before_move = opens;
    mock_fs.cdir = 5;
    assert(command(F_READ) == BDOS_OK && opens == before_move + 1);
    assert(guest[DMA_ADDRESS] == 0xb2);

    set_fcb("sub/a.bin", 0);
    unsigned previous_opens = opens;
    assert(command(F_READ) == BDOS_ERROR && opens == previous_opens && logged_error == FR_INVALID_NAME);
}

static void check_record_writeback(void)
{
    reset();
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    fcb_written = 0;
    assert(command(F_READ) == BDOS_OK && get_fcb().cr == 1);
    assert(fcb_written == 1);
    dma_address = FCB_ADDRESS;
    assert(command(F_READ) == BDOS_OK);
    assert(get_fcb().cr == 2 && get_fcb().rc == 2 && get_fcb().s1 == 0x80);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    dma_address = FCB_ADDRESS + offsetof(fcb_t, rc);
    assert(command(F_READRAND) == BDOS_OK);
    assert(get_fcb().cr == 0 && get_fcb().rc == 2);
}

static void check_shared_paths(void)
{
    reset();
#if FEAT_SEARCH_PATH
    char path[] = "/B";
    assert(searchpath_set(path));
#endif
    entries[3].present = true;
    set_fcb("remote.bin", 0);
    if (!FEAT_SEARCH_PATH) {
        assert(command(F_OPEN) == BDOS_ERROR);
        return;
    }
    assert(command(F_OPEN) == BDOS_OK);
    fcb_t resolved = get_fcb();
    assert((resolved.fn[6] & 0x80) && resolved.s1 == 0xc0);
    assert(command(F_WRITE) == 0x02ff && writes == 0);
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    set_fcb("beta.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    entries[2] = (mock_file){ ".", "remote.bin", RECSIZ, 0, 0x55, true };
    fcb_setname(resolved.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &resolved, sizeof resolved);
    assert(command(F_DELETE) == 0x02ff && unlinks == 0);
    assert(command(F_RENAME) == 0x02ff && renames == 0);
    assert(command(F_ATTRIB) == 0x02ff && chmods == 0);
    assert(command(F_SETSTAMP) == 0x02ff && mtime_writes == 0);
    assert(entries[2].present && entries[3].present);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xc3);
    set_fcb("remote.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && !(get_fcb().fn[6] & 0x80));
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0x55);

    assert(command(F_CLOSE) == BDOS_OK);
    entries[2].present = false;
    bdos_invalidate_search();
#if FEAT_SEARCH_PATH
    assert(searchpath_set((char[]){0}));
#endif
    mock_drives[1] = "/B";
    set_fcb("remote.bin", 0);
    assert(command(F_OPEN) == BDOS_ERROR);
    entries[3].attr |= AM_SYS;
    assert(command(F_OPEN) == BDOS_ERROR);
    guest[FCB_ADDRESS] = 2;
    assert(command(F_OPEN) == BDOS_OK && !(get_fcb().fn[6] & 0x80));
    assert(command(F_WRITE) == BDOS_OK);
}

static void check_allocation_and_reset(void)
{
    reset();
    fcb_address = 0x300;
    entries[0].size = 2 * BDOS_BLOCK_SIZE + 1;
    memset(guest + fcb_address - 1, 0x55, BDOS_ALV_BYTES + 2);
    opendir_failure = FR_DISK_ERR;
    assert(command(DRV_ALLOCVEC) == BDOS_OK);
    opendir_failure = FR_OK;
    current_drive = 2;
    assert(command(DRV_ALLOCVEC) == BDOS_ERROR);
    for (unsigned i = 0; i < BDOS_ALV_BYTES + 2; ++i)
        assert(guest[fcb_address - 1 + i] == 0x55);
    mock_drives[1] = "/B";
    current_drive = 1;
    fcb_address = UINT16_MAX; /* The vector is in guest code, so AVR ignores DE. */
    assert(command(DRV_ALLOCVEC) == BDOS_OK);
    assert(command(DRV_LOGINVEC) == 3);
    current_drive = 0;
    fcb_address = FCB_ADDRESS;

    set_fcb("alpha.bin", '?');
    assert(command(F_SFIRST) == BDOS_OK);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.al[0] == BDOS_DIR_BLOCKS && dir.al[1] == BDOS_DIR_BLOCKS + 1);
    assert(dir.al[2] == BDOS_DIR_BLOCKS + 2 && dir.al[3] == 0);
    assert(command(F_SNEXT) == BDOS_ERROR);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && closes == 0);
    fcb_address = 1;
    assert(command(DRV_RESET) == BDOS_OK && closes == 1);
    assert(command(F_SNEXT) == BDOS_ERROR);
}

static void check_multidrive_and_guards(void)
{
    reset();
    mock_drives[1] = "/B";
    mock_drives[3] = "/D";
    mock_readonly = 1u << 3;
    entries[3].present = true;

    /* DRV_LOGINVEC / DRV_ROVEC / DRV_SET */
    assert(command(DRV_LOGINVEC) == 1);
    read_only = (1u << 0);
    assert(command(DRV_ROVEC) == ((1u << 0) | (1u << 3)));
    read_only = 0;

    fcb_address = 0;
    assert(command(DRV_SET) == BDOS_OK);
    fcb_address = 1;
    assert(command(DRV_SET) == BDOS_OK);
    assert(command(DRV_LOGINVEC) == 3);
    fcb_address = 2;
    assert(command(DRV_SET) == 0x04ff);
    fcb_address = FCB_ADDRESS;

    /* Read and write on mounted B: */
    current_drive = 1;
    set_fcb("remote.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xc3);
    assert(command(F_SFIRST) == BDOS_OK);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(memcmp(dir.fn, "REMOTE  BI\xce", 11) == 0);

    /* Software R/O on B: blocks write */
    read_only = (1u << 1);
    assert(command(F_WRITE) == 0x02ff && logged_error == FR_WRITE_PROTECTED);
    read_only = 0;

    /* Hardware R/O on mounted D: reflected in DRV_ROVEC and blocks write */
    fcb_t fcb = { .dr = 4 };
    fcb_setname(fcb.fn, "remote.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_WRITE) == 0x02ff && logged_error == FR_WRITE_PROTECTED);

    /* Unmounted C: fails */
    fcb.dr = 3;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_OPEN) == 0x04ff);
    current_drive = 0;

    /* Address wraparound guards */
    fcb_address = 0xFFF0;
    assert(command(F_OPEN) == BDOS_ERROR);
    fcb_address = FCB_ADDRESS;

    set_fcb("alpha.bin", 0);
    dma_address = 0xFFC0;
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_INVALID_PARAMETER);
    dma_address = 0x10000u - RECSIZ;
    assert(command(F_READ) == BDOS_OK && guest[UINT16_MAX] == 0xa1);
}

static void check_selective_reset(void)
{
    reset();
    mock_drives[1] = "/B";
    entries[3].present = true;
    entries[3].size = BDOS_EXTENTS_PER_ENTRY * EXTSIZ + RECSIZ;

    set_fcb("remote.bin", 0);
    fcb_t fcb = get_fcb();
    fcb.dr = 2;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_OPEN) == BDOS_OK);
    fcb.ex = '?';
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_SFIRST) == BDOS_OK);
    assert(command(DRV_LOGINVEC) == 3);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_OK);
    fcb_address = 1;
    current_drive = 1;
    assert(command(DRV_RESET) == BDOS_OK && closes == 1);
    assert(command(DRV_LOGINVEC) == 2);
    assert(command(F_SNEXT) == 1);

    fcb_address = 2;
    current_drive = 0;
    assert(command(DRV_RESET) == BDOS_OK && closes == 2);
    assert(command(DRV_LOGINVEC) == 1);
    assert(command(F_SNEXT) == BDOS_ERROR);

    entries[3].name = "$B.SUB";
    fcb_address = 1;
    assert(command(DRV_SET) == BDOS_OK);
    fcb_address = 4;
    assert(command(DRV_RESET) == 0xff);
    assert(command(DRV_ALLRESET) == BDOS_OK && command(DRV_LOGINVEC) == 1);
}

static void check_fixed_launch_root(void)
{
    reset();
    mock_cwd = "/B";
    assert(bdos_capture_launch_root() == FR_OK);
    entries[3].present = true;
    set_fcb("remote.bin", 0);
    assert(command(F_OPEN) == BDOS_OK && opens == 1);

    mock_cwd = "/OTHER";
    mock_fs.cdir = 5;
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xc3);
    assert(opens == 1 && closes == 0);
    assert(command(F_CLOSE) == BDOS_OK);

    entries[2] = (mock_file){ "/OTHER", "remote.bin", RECSIZ, 0, 0xd4, true };
    assert(bdos_capture_launch_root() == FR_OK);
    set_fcb("remote.bin", 0);
    assert(command(F_READ) == BDOS_OK && guest[DMA_ADDRESS] == 0xd4);
}

static void check_file_dates(void)
{
    reset();
    set_fcb("alpha.bin", 0);
    fcb_t original = get_fcb();
    uint8_t dma[RECSIZ];
    memset(dma, 0x6d, sizeof dma);
    mem_write(DMA_ADDRESS, dma, sizeof dma);
    assert(command(102) == BDOS_ERROR);
    const uint8_t stamp[4] = { 0x5d, 0x58, 0x60, 0xbf };
    dma_address = 0x400;
    mem_write(dma_address, stamp, sizeof stamp);
    assert(command(F_SETSTAMP) == 1 && mtime_writes == 1);
    entries[0].attr = AM_RDO;
    assert(command(F_SETSTAMP) == BDOS_ERROR && mtime_writes == 1);
    entries[0].attr = 0;
    read_only = 1;
    assert(command(F_SETSTAMP) == 0x02ff && mtime_writes == 1);
    assert(memcmp(guest + FCB_ADDRESS, &original, sizeof original) == 0);
    assert(memcmp(guest + DMA_ADDRESS, dma, sizeof dma) == 0);
    assert(opens == 2 && closes == 2 && reads == 0 && writes == 0);
}

static void check_missing_clock(void)
{
    reset();
    const uint8_t clock[sizeof(zsdos_clock_t)] = { 0x26, 0x12, 0x10, 0x14, 0x50, 0x12 };
    fcb_address = 0x300;
    mem_write(fcb_address, clock, sizeof clock);
    assert(command(BDOS_CLOCK_READ) == BDOS_ERROR);
    assert(memcmp(guest + fcb_address, clock, sizeof clock) == 0);
    assert(command(BDOS_CLOCK_WRITE) == BDOS_ERROR);
    assert(memcmp(guest + fcb_address, clock, sizeof clock) == 0);
}

static void check_control_transport(void)
{
    uint8_t data[3] = {BDOS_PROBE, 0, 0};
    bdos_control_reset();
    bdos_control_execute(0x50, data);
    assert(data[0] == BDOS_REVISION && data[1] == 0 && data[2] == 0);
    assert(bdos_control_operands(F_OPEN) == 1);
    assert(bdos_control_operands(F_SFIRST) == 1);
    assert(bdos_control_operands(20) == 0xff);
    data[0] = data[1] = 0;
    bdos_control_start(0x51);
    bdos_control_set(0x51, data[0] | (uint16_t)data[1] << 8);
    bdos_control_start(0x51); /* Incomplete replacement invalidates address zero. */
    bdos_control_execute(0x54, data);
    assert(data[0] == 0xff && data[1] == 1 && data[2] == 0);
    data[0] = 0x5c;
    data[1] = 0;
    bdos_control_set(0x51, data[0] | (uint16_t)data[1] << 8);
    bdos_control_start(0x52);
    bdos_control_execute(0x54, data);
    assert(data[0] == 0xff && data[1] == 1);
    data[0] = 0xff;
    data[1] = 0xff;
    bdos_control_set(0x52, data[0] | (uint16_t)data[1] << 8);
    bdos_control_execute(0x54, data);
    assert(data[0] == 0xff && data[1] == 1);
    bdos_control_reset();
}

static void check_failed_reset(void)
{
    uint8_t data[3];
    /* A complete reset request starts the interlock before bus acquisition.
     * A missed grant and a failed close both keep file operations blocked. */
    reset();
    bdos_control_reset();
    set_fcb("alpha.bin", 0);
    bdos_control_set(0x51, FCB_ADDRESS);
    data[0] = F_OPEN;
    data[1] = 0;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0 && data[1] == 0);
    bdos_control_pending_reset();
    data[0] = F_DELETE;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0xff && data[1] == 1 && unlinks == 0);
    close_failure = FR_DISK_ERR;
    data[0] = DRV_ALLRESET;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0xff && data[1] == 1);
    data[0] = F_DELETE;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0xff && data[1] == 1 && unlinks == 0);
    close_failure = FR_OK;
    data[0] = DRV_ALLRESET;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0 && data[1] == 0);
    bdos_control_set(0x51, FCB_ADDRESS);
    data[0] = F_OPEN;
    data[1] = 0;
    bdos_control_execute(0x50, data);
    assert(data[0] == 0 && data[1] == 0);
    bdos_control_reset();
}

int main(void)
{
    const char tail[BDOS_COMMAND_TAIL_SIZE] = { 0 };
    assert(command(DRV_LOGINVEC) == (FEAT_CPNET_FAT ? 0 : BDOS_ERROR));
    assert(command(BDOS_PROBE) == (FEAT_CPNET_FAT ? BDOS_REVISION : BDOS_ERROR));
    char* args[] = { "DIR", "*.*", "B:report.*" };
    bdos_init(3, args, tail);
    check_control_transport();
    fcb_t defaults = get_fcb();
    assert(!memcmp(defaults.fn, "???????????", 11));
    assert(defaults.al[0] == 2 && !memcmp(defaults.al + 1, "REPORT  ???", 11));
    fcb_setname(defaults.fn, "*.txt");
    assert(!memcmp(defaults.fn, "????????TXT", 11));
    bdos_finish();
    bdos_init(0, NULL, tail);
    guest[TEST_REQUEST_ADDR - 1] = 0x55;
    assert(command(DRV_LOGINVEC) == 1);
    assert(guest[TEST_REQUEST_ADDR - 1] == 0x55);

    check_record_counts();
    check_retry_and_close();
    check_modes_and_switching();
    check_rename_and_delete();
    check_attributes_and_drives();
    check_record_io();
    check_search_and_directory_cache();
    check_record_writeback();
    check_shared_paths();
    check_allocation_and_reset();
    check_multidrive_and_guards();
    check_selective_reset();
    check_fixed_launch_root();
    check_file_dates();
    check_missing_clock();
    check_failed_reset();
    if (!FEAT_CPNET_FAT) {
        reset();
        set_fcb("alpha.bin", 0);
        assert(command(F_OPEN) == BDOS_OK);
        assert(command(F_CLOSE) == BDOS_OK);
    }
    bdos_finish();
    if (!FEAT_CPNET_FAT) {
        assert(command(F_DELETE) == BDOS_ERROR && unlinks == 0);
        assert(guest[TEST_REQUEST_ADDR + offsetof(bdos_mailbox_t, count)] == 0);
    }
    assert(command(DRV_LOGINVEC) == (FEAT_CPNET_FAT ? 0 : BDOS_ERROR));
    assert(command(BDOS_PROBE) == (FEAT_CPNET_FAT ? BDOS_REVISION : BDOS_ERROR));
    return 0;
}
