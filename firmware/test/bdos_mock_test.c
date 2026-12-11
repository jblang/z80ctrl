#include <assert.h>
#include <stdarg.h>
#include <string.h>

// Use the production mailbox and FCB layouts for the host-side DMA fixtures.
#include "../lib/emulation/bdos.c"

#define BDOS_SUCCESS CPMFS_OK
#define BDOS_EOF CPMFS_EOF
#define BDOS_DISK_FULL CPMFS_DISK_FULL
#define BDOS_UNWRITTEN_EXTENT CPMFS_UNWRITTEN_EXTENT
#define BDOS_RECORD_RANGE CPMFS_RECORD_RANGE
#define BDOS_ERROR CPMFS_ERROR

enum { MAILBOX = 0xf840, FCB_ADDRESS = 0x005c, DMA_ADDRESS = 0x0080 };
static uint8_t guest[0x10000];

typedef struct {
    const char* dir;
    const char* name;
    FSIZE_t size;
    BYTE attr;
    uint8_t data;
    bool present;
} mock_file;

static mock_file entries[4];
static cpnet_drive_t mock_drives[CPNET_MAX_DRIVES];
static FATFS mock_fs;
static FRESULT open_failure, close_failure, opendir_failure, readdir_failure, unlink_failure;
static FRESULT sync_failure;
static UINT write_limit;
static unsigned opens, closes, reads, writes, unlinks, renames;
static unsigned chmods, syncs;
static uint8_t current_drive, current_user, read_only;
static uint16_t fcb_address = FCB_ADDRESS, dma_address = DMA_ADDRESS;
static uint8_t saved[4 * RECSIZ];
static FSIZE_t seek_limit;
static uint8_t last_mode;
static FRESULT logged_error;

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

bool diskimg_is_cluster_mounted(DWORD sclust) { (void)sclust; return false; }
FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust)
{
    (void)path;
    if (out_sclust)
        *out_sclust = 0;
    return FR_OK;
}

const cpnet_drive_t* cpnet_get_drive(uint8_t drive)
{
    return (drive < CPNET_MAX_DRIVES && mock_drives[drive].mounted) ? &mock_drives[drive] : NULL;
}

int printf_P(const char* format, ...)
{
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
        static char dir_buf[CPNET_ROOT_MAX];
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
    assert(file->obj.sclust == 0);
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
        if ((mode & FA_WRITE) && (entry->attr & AM_RDO))
            return FR_DENIED;
        file->obj.fs = &mock_fs;
        file->obj.id = mock_fs.id;
        if (mock_fs.cdir != 0 && i == 0)
            i = 1; // The same name in the alternate directory has different data.
        file->obj.sclust = i + 1;
        entry = &entries[i];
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
    mem_write(MAILBOX, &mailbox, sizeof mailbox);
    bdos_execute(MAILBOX);
    mem_read(MAILBOX, &mailbox, sizeof mailbox);
    assert(mailbox.func == number && mailbox.rodsk == read_only &&
        mailbox.de == fcb_address && mailbox.dma == dma_address &&
        mailbox.curdrv == current_drive && mailbox.usernum == current_user);
    return mailbox.ret;
}

static void reset(void)
{
    open_failure = close_failure = opendir_failure = readdir_failure = unlink_failure = FR_OK;
    assert(command(P_TERMCPM) == BDOS_SUCCESS);
    memset(guest, 0, sizeof guest);
    memset(saved, 0xfe, sizeof saved);
    memset(mock_drives, 0, sizeof mock_drives);
    entries[0] = (mock_file){ ".", "alpha.bin", 2 * RECSIZ, 0, 0xa1, true };
    entries[1] = (mock_file){ ".", "beta.bin", 2 * RECSIZ, 0, 0xb2, true };
    entries[2] = (mock_file){ ".", "new.bin", 0, 0, 0, false };
    entries[3] = (mock_file){ "/B", "remote.bin", 2 * RECSIZ, 0, 0xc3, false };
    opens = closes = reads = writes = unlinks = renames = chmods = syncs = 0;
    current_drive = current_user = read_only = 0;
    mock_fs.cdir = 0;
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
    assert(command(F_OPEN) == BDOS_ERROR && logged_error == FR_DISK_ERR);
    assert(memcmp(&guest[FCB_ADDRESS], &original, sizeof original) == 0);
    assert(opens == 1 && closes == 0);

    open_failure = FR_OK;
    assert(command(F_OPEN) == BDOS_SUCCESS && opens == 2);
    assert(last_mode == (FA_READ | FA_WRITE));
    assert(command(F_OPEN) == BDOS_SUCCESS && opens == 2);
    assert(command(F_READ) == BDOS_SUCCESS && opens == 2 && reads == 1);
    assert(get_fcb().cr == 1 && guest[DMA_ADDRESS] == 0xa1);

    assert(command(F_CLOSE) == BDOS_SUCCESS && closes == 1);
    assert(command(F_CLOSE) == BDOS_SUCCESS && closes == 1);
    assert(command(F_READ) == BDOS_SUCCESS && opens == 3 && reads == 2);
    assert(last_mode == FA_READ);
    assert(command(F_READ) == BDOS_EOF && reads == 2);
    assert(command(P_TERMCPM) == BDOS_SUCCESS && closes == 2);
    assert(command(P_TERMCPM) == BDOS_SUCCESS && closes == 2);
}

static void check_modes_and_switching(void)
{
    reset();
    entries[0].attr = AM_RDO;
    set_fcb("a?pha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS && last_mode == FA_READ);
    assert(memcmp(get_fcb().fn, "ALPHA   \xc2IN", 11) == 0);
    assert(command(F_READ) == BDOS_SUCCESS && opens == 1 && guest[DMA_ADDRESS] == 0xa1);

    set_fcb("beta.bin", 0);
    close_failure = FR_DISK_ERR;
    assert(command(F_OPEN) == BDOS_ERROR && logged_error == FR_DISK_ERR);
    assert(opens == 1 && closes == 1);
    close_failure = FR_OK;
    assert(command(F_OPEN) == BDOS_SUCCESS && opens == 2 && closes == 2);

    set_fcb("alpha.bin", 0);
    assert(command(F_CLOSE) == BDOS_SUCCESS && closes == 2); // Beta is cached.
    set_fcb("beta.bin", 0);
    assert(command(F_READ) == BDOS_SUCCESS && opens == 2 && guest[DMA_ADDRESS] == 0xb2);
    assert(command(F_MAKE) == BDOS_ERROR && logged_error == FR_EXIST && opens == 3);

    set_fcb("alpha.bin", 0);
    assert(command(F_READ) == BDOS_SUCCESS && last_mode == FA_READ && opens == 4);
    assert(command(F_WRITE) == BDOS_ERROR && logged_error == FR_DENIED);
    assert(opens == 5 && last_mode == (FA_READ | FA_WRITE) && writes == 0);
    entries[0].attr = 0;
    assert(command(F_WRITE) == BDOS_SUCCESS && opens == 6 && writes == 1);

    set_fcb("new.bin", 0);
    assert(command(F_MAKE) == BDOS_SUCCESS && last_mode == (FA_READ | FA_WRITE | FA_CREATE_NEW));
    write_limit = 12;
    assert(command(F_WRITE) == BDOS_ERROR && logged_error == FR_DENIED);
    assert(get_fcb().cr == 0 && entries[2].size == 12);
}

static void check_record_counts(void)
{
    const struct {
        uint32_t bytes;
        uint8_t counts[3];
        unsigned extents;
    } cases[] = {
        { 16256, { 127 }, 1 },
        { 16383, { 128 }, 1 },
        { 16384, { 128 }, 1 },
        { 16385, { 128, 1 }, 2 },
        { 32639, { 128, 127 }, 2 },
        { 32767, { 128, 128 }, 2 },
        { 32768, { 128, 128 }, 2 },
        { 32769, { 128, 128, 1 }, 3 },
    };
    reset();
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        entries[0].size = cases[i].bytes;
        set_fcb("alpha.bin", '?');
        for (unsigned extent = 0; extent < cases[i].extents; extent++) {
            assert(command(extent == 0 ? F_SFIRST : F_SNEXT) == BDOS_SUCCESS);
            dir_t entry;
            mem_read(DMA_ADDRESS, &entry, sizeof entry);
            assert(entry.ex == extent && entry.rc == cases[i].counts[extent]);
        }
        assert(command(F_SNEXT) == BDOS_ERROR);
    }
    set_fcb("alpha.bin", 0);
    entries[0].size = 32768;
    assert(command(F_SIZE) == BDOS_SUCCESS);
    fcb_t sized = get_fcb();
    assert(sized.r0 == 0 && sized.r1 == 1 && sized.r2 == 0);

    opendir_failure = FR_NOT_READY;
    assert(command(F_SIZE) == BDOS_ERROR && logged_error == FR_NOT_READY);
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
    assert(command(F_RANDREC) == BDOS_SUCCESS && get_fcb().r1 == 1);
    assert(command(F_ATTRIB) == BDOS_SUCCESS && chmods == 1);
#if DEBUG_BDOS
    bdos_debug = 1;
#endif
    assert(command(0xff) == BDOS_ERROR && logged_error == FR_INVALID_PARAMETER);
#if DEBUG_BDOS
    bdos_debug = 0;
#endif
}

static void check_rename_and_delete(void)
{
    reset();
    entries[0].size = 32768;
    set_fcb("alpha.bin", '?');
    assert(command(F_OPEN) == BDOS_SUCCESS);
    unlink_failure = FR_WRITE_PROTECTED;
    assert(command(F_DELETE) == BDOS_ERROR && logged_error == FR_WRITE_PROTECTED);
    assert(unlinks == 1 && closes == 1 && entries[0].present);
    unlink_failure = FR_OK;
    assert(command(F_DELETE) == BDOS_SUCCESS && unlinks == 2 && !entries[0].present);
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_NO_FILE);

    reset();
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS);
    fcb_t fcb = get_fcb();
    fcb_setname(fcb.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RENAME) == BDOS_SUCCESS && renames == 1 && closes == 1);
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_NO_FILE);
    set_fcb("new.bin", 0);
    assert(command(F_READ) == BDOS_SUCCESS && guest[DMA_ADDRESS] == 0xa1);
}

static void check_attributes_and_drives(void)
{
    reset();
    entries[0].attr = AM_HID | AM_ARC;
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS);
    fcb_t fcb = get_fcb();
    assert(fcb.rc == 2);
    fcb.fn[8] |= 0x80;
    fcb.fn[9] |= 0x80;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_ATTRIB) == BDOS_SUCCESS && closes == 1 && chmods == 1);
    assert(entries[0].attr == (AM_HID | AM_ARC | AM_RDO | AM_SYS));
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS && last_mode == FA_READ);
    uint8_t name[11];
    memcpy(name, get_fcb().fn, sizeof name);
    assert((name[8] & 0x80) && (name[9] & 0x80) && !(name[10] & 0x80));
    assert(command(F_WRITE) == BDOS_ERROR && writes == 0);
    fcb = get_fcb();
    fcb.al[0] = 0;
    fcb_setname(fcb.al + 1, "new.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_RENAME) == BDOS_ERROR && renames == 0);
    set_fcb("alpha.bin", 0);
    assert(command(F_ATTRIB) == BDOS_SUCCESS);
    assert(entries[0].attr == (AM_HID | AM_ARC));

    current_drive = 1;
    assert(command(F_DELETE) == BDOS_ERROR && unlinks == 0);
    fcb = get_fcb();
    fcb.dr = 1; // An explicit A: is available even when another drive was selected.
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READ) == BDOS_SUCCESS);
    current_user = 1;
    assert(command(F_READ) == BDOS_ERROR);
    current_user = 0;
    read_only = 1;
    assert(command(F_DELETE) == BDOS_ERROR && logged_error == FR_WRITE_PROTECTED && unlinks == 0);
    assert(command(F_OPEN) == BDOS_SUCCESS);
    assert(command(DRV_ALLRESET) == BDOS_SUCCESS);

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
    assert(command(F_READ) == BDOS_SUCCESS && guest[DMA_ADDRESS] == 0xa1);
    assert(guest[DMA_ADDRESS + 1] == 0x1a && guest[DMA_ADDRESS + RECSIZ - 1] == 0x1a);

    fcb_t fcb = get_fcb();
    fcb.r0 = 2;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    memset(guest + DMA_ADDRESS, 0x7c, RECSIZ);
    assert(command(F_WRITEZF) == BDOS_SUCCESS && entries[0].size == 3 * RECSIZ);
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
    assert(command(F_SIZE) == BDOS_SUCCESS && get_fcb().r0 == 3 && syncs == 1);
    sync_failure = FR_DISK_ERR;
    assert(command(F_SIZE) == BDOS_ERROR && logged_error == FR_DISK_ERR);

    entries[0].size = FILE_LIMIT;
    assert(command(F_CLOSE) == BDOS_SUCCESS);
    fcb = get_fcb();
    fcb.s2 = 15;
    fcb.ex = 31;
    fcb.cr = 127;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_READ) == BDOS_SUCCESS && get_fcb().s2 == 16);
    assert(command(F_READ) == BDOS_EOF);
    assert(command(F_WRITE) == BDOS_DISK_FULL);
}

static void check_search_and_directory_cache(void)
{
    reset();
    entries[0].size = EXTSIZ + 1;
    set_fcb("alpha.bin", 1);
    assert(command(F_SFIRST) == BDOS_SUCCESS);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.ex == 1 && dir.rc == 1);
    set_fcb("alpha.bin", 2);
    assert(command(F_SFIRST) == BDOS_ERROR);
    assert(command(F_SNEXT) == BDOS_ERROR);
    set_fcb("alpha.bin", '?');
    assert(command(F_SFIRST) == BDOS_SUCCESS);
    set_fcb("beta.bin", 0);
    assert(command(F_SIZE) == BDOS_SUCCESS);
    assert(command(F_SNEXT) == BDOS_SUCCESS);
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.ex == 1 && dir.rc == 1);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS);
    mock_fs.cdir = 5;
    assert(command(F_READ) == BDOS_SUCCESS && opens == 2 && closes == 1);
    assert(guest[DMA_ADDRESS] == 0xb2);

    set_fcb("sub/a.bin", 0);
    unsigned previous_opens = opens;
    assert(command(F_READ) == BDOS_ERROR && opens == previous_opens && logged_error == FR_INVALID_NAME);
}

static void check_allocation_and_reset(void)
{
    reset();
    fcb_address = 0x300;
    entries[0].size = 2 * CPMFS_BLOCK_SIZE + 1;
    memset(guest + fcb_address - 1, 0x55, CPMFS_ALV_BYTES + 2);
    assert(command(DRV_ALLOCVEC) == BDOS_SUCCESS);
    assert(guest[fcb_address - 1] == 0x55);
    assert(guest[fcb_address] == 0xff && guest[fcb_address + 1] == 0x00);
    assert(guest[fcb_address + CPMFS_ALV_BYTES] == 0x55);
    fcb_address = UINT16_MAX;
    assert(command(DRV_ALLOCVEC) == BDOS_ERROR);
    fcb_address = FCB_ADDRESS;

    set_fcb("alpha.bin", '?');
    assert(command(F_SFIRST) == BDOS_SUCCESS);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.al[0] == CPMFS_DIR_BLOCKS && dir.al[1] == CPMFS_DIR_BLOCKS + 1 && dir.al[2] == 0);
    assert(command(F_SNEXT) == BDOS_SUCCESS);
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.al[0] == CPMFS_DIR_BLOCKS + 2 && dir.al[1] == 0);

    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS && closes == 0);
    assert(command(DRV_RESET) == BDOS_SUCCESS && closes == 1);
    assert(command(F_SNEXT) == BDOS_ERROR);
}

static void check_multidrive_and_guards(void)
{
    reset();
    mock_drives[1] = (cpnet_drive_t){ .root = "/B", .mounted = true, .readonly = false };
    mock_drives[3] = (cpnet_drive_t){ .root = "/D", .mounted = true, .readonly = true };
    entries[3].present = true;

    /* DRV_LOGINVEC / DRV_ROVEC / DRV_SET */
    assert(command(DRV_LOGINVEC) == ((1u << 0) | (1u << 1) | (1u << 3)));
    read_only = (1u << 0);
    assert(command(DRV_ROVEC) == ((1u << 0) | (1u << 3)));
    read_only = 0;

    fcb_address = 0;
    assert(command(DRV_SET) == BDOS_SUCCESS);
    fcb_address = 1;
    assert(command(DRV_SET) == BDOS_SUCCESS);
    fcb_address = 2;
    assert(command(DRV_SET) == BDOS_ERROR);
    fcb_address = FCB_ADDRESS;

    /* Read and write on mounted B: */
    current_drive = 1;
    set_fcb("remote.bin", 0);
    assert(command(F_READ) == BDOS_SUCCESS && guest[DMA_ADDRESS] == 0xc3);
    assert(command(F_SFIRST) == BDOS_SUCCESS);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(memcmp(dir.fn, "REMOTE  BIN", 11) == 0);

    fcb_address = 0x300;
    memset(guest + fcb_address, 0, CPMFS_ALV_BYTES);
    assert(command(DRV_ALLOCVEC) == BDOS_SUCCESS);
    assert(guest[fcb_address] == 0xf8 && guest[fcb_address + 1] == 0x00);
    fcb_address = FCB_ADDRESS;

    /* Software R/O on B: blocks write */
    read_only = (1u << 1);
    assert(command(F_WRITE) == BDOS_ERROR && logged_error == FR_WRITE_PROTECTED);
    read_only = 0;

    /* Hardware R/O on mounted D: reflected in DRV_ROVEC and blocks write */
    fcb_t fcb = { .dr = 4 };
    fcb_setname(fcb.fn, "remote.bin");
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_WRITE) == BDOS_ERROR && logged_error == FR_WRITE_PROTECTED);

    /* Unmounted C: fails */
    fcb.dr = 3;
    mem_write(FCB_ADDRESS, &fcb, sizeof fcb);
    assert(command(F_OPEN) == BDOS_ERROR);
    current_drive = 0;

    /* Address wraparound guards */
    guest[0xFFF8] = 0x77;
    bdos_execute(0xFFF8);
    assert(guest[0xFFF8] == 0x77);

    fcb_address = 0xFFF0;
    assert(command(F_OPEN) == BDOS_ERROR);
    fcb_address = FCB_ADDRESS;

    set_fcb("alpha.bin", 0);
    dma_address = 0xFFC0;
    assert(command(F_READ) == BDOS_ERROR && logged_error == FR_INVALID_PARAMETER);
    dma_address = DMA_ADDRESS;
}

int main(void)
{
    check_record_counts();
    check_retry_and_close();
    check_modes_and_switching();
    check_rename_and_delete();
    check_attributes_and_drives();
    check_record_io();
    check_search_and_directory_cache();
    check_allocation_and_reset();
    check_multidrive_and_guards();
    return 0;
}
