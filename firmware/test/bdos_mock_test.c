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
void (*dma_function)(void);

typedef struct {
    const char* name;
    FSIZE_t size;
    BYTE attr;
    uint8_t data;
    bool present;
} mock_file;

static mock_file entries[3];
static FATFS mock_fs;
static FRESULT open_failure, close_failure, opendir_failure, readdir_failure, unlink_failure;
static FRESULT sync_failure;
static UINT write_limit;
static unsigned opens, closes, reads, writes, unlinks, renames;
static unsigned chmods, syncs;
static uint8_t current_drive, current_user;
static uint16_t read_only, fcb_address = FCB_ADDRESS;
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

static unsigned cpnet_dma_sends, cpnet_dma_recvs;
static uint16_t cpnet_dma_last_addr;

bool diskimg_is_cluster_mounted(DWORD sclust) { (void)sclust; return false; }
FRESULT diskimg_probe_cluster(const char* path, DWORD* out_sclust)
{
    (void)path;
    if (out_sclust)
        *out_sclust = 0;
    return FR_OK;
}

void cpnet_dma_send(uint16_t addr)
{
    cpnet_dma_sends++;
    cpnet_dma_last_addr = addr;
}

void cpnet_dma_recv(uint16_t addr)
{
    cpnet_dma_recvs++;
    cpnet_dma_last_addr = addr;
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

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    opens++;
    last_mode = mode;
    assert(file->obj.sclust == 0);
    if (open_failure != FR_OK)
        return open_failure;
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        mock_file* entry = &entries[i];
        if (strcasecmp(entry->name, name) != 0)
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
    assert(strcmp(path, ".") == 0);
    if (opendir_failure == FR_OK)
        dir->dptr = 0;
    return opendir_failure;
}

FRESULT f_closedir(DIR* dir) { return FR_OK; }

FRESULT f_truncate(FIL* file) { (void)file; assert(0); return FR_OK; }

FRESULT f_stat(const TCHAR* path, FILINFO* info)
{
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present && strcasecmp(path, entries[i].name) == 0) {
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
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present && strcasecmp(path, entries[i].name) == 0) {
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
    while (dir->dptr < sizeof entries / sizeof entries[0]) {
        const mock_file* entry = &entries[dir->dptr++];
        if (entry->present) {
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
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        if (entries[i].present && strcasecmp(path, entries[i].name) == 0) {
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
    bdos_mailbox_t mailbox = { .fcbaddr = fcb_address, .ret = 0x1234, .dmaaddr = DMA_ADDRESS,
        .curdrv = current_drive, .usernum = current_user, .rodsk = read_only, .dlog = 1 };
    mem_write(MAILBOX, &mailbox, sizeof mailbox);
    bdos_dma_command(number);
    assert(dma_function == bdos_dma_execute);
    dma_function();
    dma_function = NULL;
    mem_read(MAILBOX, &mailbox, sizeof mailbox);
    assert(mailbox.fcbaddr == fcb_address && mailbox.dmaaddr == DMA_ADDRESS &&
        mailbox.rodsk == read_only && mailbox.dlog == 1);
    return mailbox.ret;
}

static void reset(void)
{
    open_failure = close_failure = opendir_failure = readdir_failure = unlink_failure = FR_OK;
    assert(bdos_dma_reset() == 0xa5);
    bdos_dma_command(MAILBOX & 0xff);
    bdos_dma_command(MAILBOX >> 8);
    assert(command(P_TERMCPM) == BDOS_SUCCESS);
    memset(guest, 0, sizeof guest);
    memset(saved, 0xfe, sizeof saved);
    entries[0] = (mock_file){ "alpha.bin", 2 * RECSIZ, 0, 0xa1, true };
    entries[1] = (mock_file){ "beta.bin", 2 * RECSIZ, 0, 0xb2, true };
    entries[2] = (mock_file){ "new.bin", 0, 0, 0, false };
    opens = closes = reads = writes = unlinks = renames = chmods = syncs = 0;
    current_drive = current_user = read_only = 0;
    mock_fs.cdir = 0;
    seek_limit = UINT32_MAX;
    fcb_address = FCB_ADDRESS;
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
    bdos_debug = 1;
    assert(command(0xff) == BDOS_ERROR && logged_error == FR_INVALID_PARAMETER);
    bdos_debug = 0;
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
    assert(command(DRV_ALLOCVEC) == BDOS_ERROR);
    assert(command(DRV_ALLRESET) == BDOS_SUCCESS);
    entries[0].size = 2 * ALLOC_BLOCK_SIZE + 1;
    memset(guest + fcb_address - 1, 0x55, ALLOC_VECTOR_BYTES + 2);
    assert(command(DRV_ALLOCVEC) == BDOS_SUCCESS);
    assert(guest[fcb_address - 1] == 0x55);
    assert(guest[fcb_address] == 0xff && guest[fcb_address + 1] == 0xff);
    assert(guest[fcb_address + 2] == 0xf0 && guest[fcb_address + 3] == 0);
    assert(guest[fcb_address + ALLOC_VECTOR_BYTES] == 0x55);
    fcb_address = UINT16_MAX;
    assert(command(DRV_ALLOCVEC) == BDOS_ERROR);
    fcb_address = FCB_ADDRESS;

    set_fcb("alpha.bin", '?');
    assert(command(F_SFIRST) == BDOS_SUCCESS);
    dir_t dir;
    mem_read(DMA_ADDRESS, &dir, sizeof dir);
    assert(dir.al[0] == 16 && dir.al[2] == 18 && dir.al[3] == 0);
    set_fcb("alpha.bin", 0);
    assert(command(F_OPEN) == BDOS_SUCCESS);
    assert(bdos_dma_reset() == 0xa5 && closes == 0);
    bdos_dma_command(MAILBOX & 0xff);
    bdos_dma_command(MAILBOX >> 8);
    assert(command(F_SNEXT) == BDOS_ERROR && closes == 1);
}

static void check_cpnet_dma_dispatch(void)
{
    const uint16_t pkt_addr = 0xD456;
    memset(guest + pkt_addr, 0xA5, 32);
    cpnet_dma_sends = cpnet_dma_recvs = 0;
    cpnet_dma_last_addr = 0;

    assert(bdos_dma_reset() == 0xa5);
    bdos_dma_command(pkt_addr & 0xff);
    bdos_dma_command(pkt_addr >> 8);
    bdos_dma_command(CPNET_DMA_SEND);
    assert(dma_function == bdos_dma_execute);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_sends == 1 && cpnet_dma_recvs == 0 && cpnet_dma_last_addr == pkt_addr);

    assert(bdos_dma_reset() == 0xa5);
    bdos_dma_command(pkt_addr & 0xff);
    bdos_dma_command(pkt_addr >> 8);
    bdos_dma_command(CPNET_DMA_RECV);
    assert(dma_function == bdos_dma_execute);
    dma_function();
    dma_function = NULL;
    assert(cpnet_dma_sends == 1 && cpnet_dma_recvs == 1 && cpnet_dma_last_addr == pkt_addr);

    for (size_t i = 0; i < 32; i++)
        assert(guest[pkt_addr + i] == 0xA5);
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
    check_cpnet_dma_dispatch();
    return 0;
}
