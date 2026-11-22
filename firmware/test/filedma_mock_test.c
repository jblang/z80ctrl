#include <assert.h>
#include <string.h>

#include "../lib/emulation/filedma.c"

#define MAILBOX 0x8300
#define OBJECT 0x500
#define OTHER_OBJECT 0x600
#define INPUT 0x800
#define OTHER_INPUT 0x900
#define OUTPUT 0xa00

static uint8_t guest[0x10000];
void (*dma_function)(void);
static unsigned fat_calls, dma_writes;
static uint16_t write_addr, write_size;
static FRESULT result;
static const char* first_name;
static const char* second_name;
static const FILINFO metadata = {
    .fsize = 0x12345678, .fdate = 0x5966, .ftime = 0x4870,
    .fattrib = AM_ARC | AM_RDO, .fname = "DATA.BIN"
};

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(buf, guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    dma_writes++;
    write_addr = addr;
    write_size = len;
    memcpy(guest + addr, buf, len);
}

static FRESULT check_names(const char* first, const char* second)
{
    assert(first_name != NULL && strcmp(first, first_name) == 0);
    if (second_name != NULL)
        assert(second != NULL && strcmp(second, second_name) == 0);
    fat_calls++;
    return result;
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    file->flag = mode;
    return check_names(name, NULL);
}

FRESULT f_opendir(DIR* dir, const TCHAR* path) { return check_names(path, NULL); }
FRESULT f_unlink(const TCHAR* path) { return check_names(path, NULL); }
FRESULT f_mkdir(const TCHAR* path) { return check_names(path, NULL); }
FRESULT f_chdir(const TCHAR* path) { return check_names(path, NULL); }
FRESULT f_rename(const TCHAR* from, const TCHAR* to) { return check_names(from, to); }

FRESULT f_stat(const TCHAR* path, FILINFO* info)
{
    *info = metadata;
    return check_names(path, NULL);
}

FRESULT f_findfirst(DIR* dir, FILINFO* info, const TCHAR* path, const TCHAR* pattern)
{
    dir->pat = pattern; // Match FatFs's retained pointer semantics.
    *info = metadata;
    return check_names(path, pattern);
}

FRESULT f_findnext(DIR* dir, FILINFO* info)
{
    *info = metadata;
    return check_names(dir->pat, NULL);
}

FRESULT f_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    assert(attr == AM_RDO && mask == (AM_RDO | AM_SYS));
    return check_names(path, NULL);
}

FRESULT f_utime(const TCHAR* path, const FILINFO* info)
{
    assert(info->fdate == metadata.fdate && info->ftime == metadata.ftime);
    return check_names(path, NULL);
}

FRESULT f_getcwd(TCHAR* buf, UINT len)
{
    assert(len >= 1);
    memcpy(buf, "/", 2);
    fat_calls++;
    return result;
}

FRESULT f_close(FIL* file) { assert(0); return FR_INT_ERR; }
FRESULT f_lseek(FIL* file, FSIZE_t offset) { assert(0); return FR_INT_ERR; }
FRESULT f_truncate(FIL* file) { assert(0); return FR_INT_ERR; }
FRESULT f_sync(FIL* file) { assert(0); return FR_INT_ERR; }
FRESULT f_closedir(DIR* dir) { assert(0); return FR_INT_ERR; }
FRESULT f_readdir(DIR* dir, FILINFO* info) { assert(0); return FR_INT_ERR; }
FRESULT f_read(FIL* file, void* buf, UINT len, UINT* read) { assert(0); return FR_INT_ERR; }
FRESULT ffw_write_exact(FIL* file, const void* buf, UINT len, UINT* written) { assert(0); return FR_INT_ERR; }

static FRESULT command(uint8_t number, uint16_t in, uint16_t len, uint16_t object, uint16_t out)
{
    dma_mailbox_t params = { .fpaddr = object, .inaddr = in, .outaddr = out, .maxlen = len,
        .mode = AM_RDO, .mask = AM_RDO | AM_SYS, .fr = 0xff };
    memcpy(guest + MAILBOX, &params, sizeof params);
    dma_writes = fat_calls = 0;
    file_dma_command(number);
    assert(dma_function == file_dma_execute);
    dma_function();
    dma_function = NULL;
    memcpy(&params, guest + MAILBOX, sizeof params);
    return params.fr;
}

static void check_invalid(uint8_t number, uint16_t len)
{
    assert(command(number, INPUT, len, OBJECT, OUTPUT) == FR_INVALID_PARAMETER);
    assert(fat_calls == 0 && dma_writes == 1);
    assert(write_addr == MAILBOX + offsetof(dma_mailbox_t, fr) && write_size == 1);
}

static void check_single_strings(void)
{
    const uint8_t commands[] = { F_OPEN, F_OPENDIR, F_STAT, F_UNLINK,
        F_CHMOD, F_UTIME, F_MKDIR, F_CHDIR };
    char longest[256];
    memset(longest, 'X', sizeof longest - 1);
    longest[sizeof longest - 1] = 0;
    first_name = longest;
    second_name = NULL;
    memcpy(guest + INPUT, longest, sizeof longest);

    for (unsigned i = 0; i < sizeof commands; i++) {
        uint8_t number = commands[i];
        check_invalid(number, 0);
        check_invalid(number, 255);
        memcpy(guest + OUTPUT, &metadata, sizeof metadata);
        assert(command(number, INPUT, 256, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
    }

    guest[INPUT + 255] = 'X';
    guest[INPUT + 256] = 0;
    check_invalid(F_OPEN, 257);
    check_invalid(F_CHDRIVE, 257);
    check_invalid(F_EXPAND, 0);
}

static void check_two_strings(void)
{
    const char both[] = "src\0dst";
    memcpy(guest + INPUT, both, sizeof both);
    first_name = "src";
    second_name = "dst";

    const uint8_t commands[] = { F_RENAME, F_FINDFIRST };
    for (unsigned i = 0; i < sizeof commands; i++) {
        uint8_t number = commands[i];
        check_invalid(number, 3); // First string has no terminator in the input.
        check_invalid(number, 4); // First string consumes the entire input.
        check_invalid(number, 7); // Second string has no terminator in the input.
        assert(command(number, INPUT, sizeof both, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
    }

    const char root[] = "\0*";
    memcpy(guest + INPUT, root, sizeof root);
    first_name = ""; // FatFs accepts an empty path for the current directory.
    second_name = "*";
    assert(command(F_FINDFIRST, INPUT, sizeof root, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
}

static void check_find_next(void)
{
    const char txt[] = "/\0*.TXT";
    const char bin[] = "/\0*.BIN";
    memcpy(guest + INPUT, txt, sizeof txt);
    memcpy(guest + OTHER_INPUT, bin, sizeof bin);
    first_name = "/";
    second_name = "*.TXT";
    assert(command(F_FINDFIRST, INPUT, sizeof txt, OBJECT, OUTPUT) == FR_OK);
    second_name = "*.BIN";
    assert(command(F_FINDFIRST, OTHER_INPUT, sizeof bin, OTHER_OBJECT, OUTPUT) == FR_OK);

    first_name = "*.TXT";
    second_name = NULL;
    assert(command(F_FINDNEXT, 0, 0, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
    first_name = "*.BIN";
    assert(command(F_FINDNEXT, 0, 0, OTHER_OBJECT, OUTPUT) == FR_OK && fat_calls == 1);

    guest[INPUT + sizeof txt - 1] = 'X';
    guest[INPUT + sizeof txt] = 0;
    check_invalid(F_FINDNEXT, 256); // The later NUL lies outside the saved pattern bound.
    first_name = "/";
    assert(command(F_OPENDIR, INPUT, 2, OBJECT, OUTPUT) == FR_OK);
    check_invalid(F_FINDNEXT, 0);
}

static void check_stat_and_cwd(void)
{
    first_name = "data.bin";
    second_name = NULL;
    size_t len = strlen(first_name) + 1;
    memcpy(guest + INPUT, first_name, len);
    memset(guest + OUTPUT, 0xA5, sizeof metadata);

    result = FR_NO_FILE;
    assert(command(F_STAT, INPUT, len, OUTPUT, OUTPUT) == FR_NO_FILE && fat_calls == 1);
    for (unsigned i = 0; i < sizeof metadata; i++)
        assert(guest[OUTPUT + i] == 0xA5);

    result = FR_OK;
    assert(command(F_STAT, INPUT, len, OUTPUT, OUTPUT) == FR_OK && fat_calls == 1);
    FILINFO info;
    memcpy(&info, guest + OUTPUT, sizeof info);
    assert(info.fsize == metadata.fsize && info.fdate == metadata.fdate && info.ftime == metadata.ftime);
    assert(info.fattrib == metadata.fattrib && strcmp(info.fname, metadata.fname) == 0);
    assert(guest[OUTPUT + sizeof metadata] == 0);

    check_invalid(F_GETCWD, 0);
    check_invalid(F_GETCWD, 1);
    assert(command(F_GETCWD, INPUT, 2, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
    assert(memcmp(guest + OUTPUT, "/", 2) == 0);
    assert(command(F_GETCWD, INPUT, 5, OBJECT, OUTPUT) == FR_OK && fat_calls == 1);
    assert(memcmp(guest + OUTPUT, "/\0\0\0", 5) == 0);
}

int main(void)
{
    assert(file_dma_reset() == 0xff);
    file_dma_command(MAILBOX & 0xff);
    file_dma_command(MAILBOX >> 8);
    check_single_strings();
    check_two_strings();
    check_find_next();
    check_stat_and_cwd();
    return 0;
}
