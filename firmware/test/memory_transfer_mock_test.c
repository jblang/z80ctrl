#include <assert.h>
#include <inttypes.h>
#include <stdarg.h>
#include <string.h>

#include "ffwrap.h"
#include "diskio.h"
#include "avr_uart.h"
#include "bus.h"
#include "simh/image.h"
#include "simh/floppy.h"
#include "fat/fat.h"
#include "ihex.h"
#include "io.h"
#include "memory.h"
#include "memstream.h"
#include "tms9918.h"
#include "xmodem.h"
#include "z80ctrl.h"
#include "term.h"

static bool cancel_on_read;
static uart_rx_hook_t rx_hook;
uint8_t screenwidth = 80;
uint8_t screenheight = 24;

void uart_set_rx_hook(uart_rx_hook_t hook, void* context)
{
    assert(!context && !!hook != !!rx_hook);
    rx_hook = hook;
}

static uint8_t ram[0x100000];
static uint8_t vram[512];
static uint8_t file_data[1024];
static size_t file_size, read_position, file_position, write_limit;
static FRESULT read_result, write_result, open_write_result;
static FRESULT seek_result;
static bool short_read;
static FRESULT close_read_result, close_write_result;
static FRESULT stat_result, utime_result, chmod_result, unlink_result, guard_result;
static FILINFO stat_info, last_utime_info;
static BYTE last_chmod_attr, last_chmod_mask;
static DWORD mock_fattime;
static bool same_file_open;
static uint8_t open_modes[4];
static FATFS mock_fs;
static FILE* device_stream;
static void* stream_data;
static int (*stream_put)(char, FILE*);
static int (*stream_get)(FILE*);
static uint8_t uart_packet[3 + 128 + 2];
static uint8_t uart_reply[8];
static size_t uart_packet_pos, uart_reply_size;
static bool send_uart_packet;
static uint32_t bank;
static uint8_t addr_hi, addr_lo, data_out;
static bool memory_requested;
static bool data_output;
static bool ignore_bank, read_only_mem, four_window_mode;
static uint8_t four_win_enable, four_win_page;
static uint8_t mapper_port, mapper_value, four_win_pages[4];

static struct {
    unsigned bus, mem_reads, mem_writes, video_writes;
    unsigned opens, closes, file_reads, file_writes, hex_saves;
    unsigned closed_modes, write_errors;
    unsigned guards, stats, utimes, chmods, unlinks;
} calls;

static void reset(void)
{
    term_cancelled = false;
    cancel_on_read = false;
    memset(&calls, 0, sizeof calls);
    base_addr = 0;
    bank = 0;
    file_size = 0;
    read_position = 0;
    file_position = 0;
    write_limit = sizeof file_data;
    read_result = write_result = open_write_result = FR_OK;
    seek_result = FR_OK;
    short_read = false;
    close_read_result = close_write_result = FR_OK;
    stat_result = utime_result = chmod_result = unlink_result = guard_result = FR_OK;
    memset(&stat_info, 0, sizeof stat_info);
    memset(&last_utime_info, 0, sizeof last_utime_info);
    last_chmod_attr = last_chmod_mask = 0;
    mock_fattime = (46UL << 25) | (12UL << 21) | (15UL << 16) | (12UL << 11) | (30UL << 5);
    same_file_open = false;
    memset(open_modes, 0, sizeof open_modes);
    memory_requested = false;
    data_output = false;
    ignore_bank = false;
    read_only_mem = false;
    four_window_mode = false;
    four_win_enable = 0;
    four_win_page = 0;
    memset(four_win_pages, 0, sizeof four_win_pages);
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    assert(port == C && mask == GPIO_ALL);
    data_output = output;
    calls.bus++;
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    calls.bus++;
    if (port == A) {
        addr_lo = value;
    } else {
        assert(port == C);
        data_out = value;
    }
}

uint8_t mock_gpio_read(uint8_t port)
{
    calls.bus++;
    if (port == D)
        return 0; // The AVR owns the bus.
    assert(port == C && memory_requested && !data_output);
    calls.mem_reads++;
    return ram[bank + ((uint16_t)addr_hi << 8) + addr_lo];
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    assert(port == D && (mask == RD || mask == WR));
    calls.bus++;
    if (mask == WR && !high) {
        assert(memory_requested && data_output);
        if (!read_only_mem)
            ram[bank + ((uint16_t)addr_hi << 8) + addr_lo] = data_out;
        calls.mem_writes++;
    }
}

void iox0_write(uint8_t reg, uint8_t value)
{
    assert(reg == IOX_GPIO(ADDRHI_PORT));
    calls.bus++;
    addr_hi = value;
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    assert(reg == IOX_GPIO(CTRLX_PORT) && mask == MREQ);
    calls.bus++;
    memory_requested = false;
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    assert(reg == IOX_GPIO(CTRLX_PORT) && mask == MREQ);
    calls.bus++;
    memory_requested = true;
}

void iox0_write_clear16(uint8_t reg, uint8_t first, uint8_t second_mask)
{
    assert(reg == IOX_GPIO(ADDRHI_PORT) && second_mask == MREQ);
    calls.bus++;
    addr_hi = first;
    memory_requested = true;
}

uint8_t io_out(uint8_t port, uint8_t value)
{
    calls.bus++;
    mapper_port = port;
    mapper_value = value;
    if (four_window_mode) {
        if (port == MEM_BANK_BASE + 4) {
            four_win_enable = value;
        } else if (port >= MEM_BANK_BASE && port < MEM_BANK_BASE + 4 && four_win_enable) {
            four_win_pages[port - MEM_BANK_BASE] = value & 0x3f;
            if (port == MEM_BANK_BASE) {
                four_win_page = value & 0x3f;
                bank = (uint32_t)four_win_page << 14;
            }
        }
        return 1;
    }
    if (ignore_bank || read_only_mem) {
        assert(port == MEM_BANK_BASE || port == MEM_BANK_BASE + 4);
        return 0;
    }
    assert(port == MEM_BANK_BASE);
    bank = (uint32_t)(value & 0x0f) << 15;
    return 0;
}

void tms_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof vram);
    memcpy(vram + addr, buf, len);
    calls.video_writes += len;
}

FRESULT f_read(FIL* fp, void* buf, UINT len, UINT* read)
{
    calls.file_reads++;
    if (cancel_on_read)
        assert(rx_hook && rx_hook(NULL, 3));
    *read = 0;
    if (read_result != FR_OK)
        return read_result;
    size_t remaining = read_position < file_size ? file_size - read_position : 0;
    *read = remaining < len ? remaining : len;
    if (short_read && *read)
        --*read;
    if (*read > 0)
        memcpy(buf, file_data + read_position, *read);
    read_position += *read;
    fp->fptr = read_position;
    return FR_OK;
}

FRESULT f_write(FIL* fp, const void* buf, UINT len, UINT* written)
{
    calls.file_writes++;
    size_t remaining = file_position < write_limit ? write_limit - file_position : 0;
    *written = remaining < len ? remaining : len;
    if (*written > 0)
        memcpy(file_data + file_position, buf, *written);
    file_position += *written;
    fp->fptr = file_position;
    return write_result;
}

FRESULT fat_guard_mutation(const char* path, bool close_bdos)
{
    (void)path;
    assert(close_bdos);
    calls.guards++;
    return guard_result;
}

FRESULT f_open(FIL* fp, const TCHAR* name, BYTE mode)
{
    (void)name;
    if (calls.opens < sizeof open_modes)
        open_modes[calls.opens] = mode;
    calls.opens++;
    if ((mode & FA_WRITE) && open_write_result != FR_OK)
        return open_write_result;
    fp->flag = mode;
    fp->fptr = 0;
    fp->obj.objsize = file_size;
    fp->obj.fs = &mock_fs;
    fp->obj.id = 1;
    fp->obj.sclust = same_file_open ? 42 : (42 + calls.opens);
    fp->dir_ptr = NULL;
    fp->dir_sect = 0;
    return FR_OK;
}

FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    (void)path;
    calls.stats++;
    if (stat_result != FR_OK)
        return stat_result;
    if (fno)
        *fno = stat_info;
    return FR_OK;
}

FRESULT f_utime(const TCHAR* path, const FILINFO* fno)
{
    (void)path;
    calls.utimes++;
    if (fno)
        last_utime_info = *fno;
    return utime_result;
}

FRESULT f_chmod(const TCHAR* path, BYTE attr, BYTE mask)
{
    (void)path;
    calls.chmods++;
    last_chmod_attr = attr;
    last_chmod_mask = mask;
    return chmod_result;
}

FRESULT f_unlink(const TCHAR* path)
{
    (void)path;
    calls.unlinks++;
    return unlink_result;
}

DWORD get_fattime(void)
{
    return mock_fattime;
}

#if FEAT_RECURSIVE
FRESULT f_mkdir(const TCHAR* path) { (void)path; return FR_OK; }
FRESULT f_getcwd(TCHAR* path, UINT len)
{
    if (len < 2)
        return FR_NOT_ENOUGH_CORE;
    strcpy(path, "/");
    return FR_OK;
}
FRESULT f_opendir(DIR* dp, const TCHAR* path) { (void)dp; (void)path; return FR_OK; }
FRESULT f_readdir(DIR* dp, FILINFO* fno) { (void)dp; fno->fname[0] = '\0'; return FR_OK; }
FRESULT f_closedir(DIR* dp) { (void)dp; return FR_OK; }
FRESULT f_findfirst(DIR* dp, FILINFO* fno, const TCHAR* path, const TCHAR* pattern)
{
    (void)dp;
    (void)path;
    (void)pattern;
    fno->fname[0] = '\0';
    return FR_OK;
}
FRESULT f_findnext(DIR* dp, FILINFO* fno) { (void)dp; fno->fname[0] = '\0'; return FR_OK; }
#endif

#if FEAT_VOL_LABEL
static char mock_label[12];
static unsigned label_gets, label_sets;
FRESULT f_getlabel(const TCHAR* path, TCHAR* label, DWORD* vsn)
{
    (void)path;
    label_gets++;
    strcpy(label, mock_label);
    if (vsn)
        *vsn = 0x1234abcdUL;
    return FR_OK;
}
FRESULT f_setlabel(const TCHAR* label)
{
    label_sets++;
    snprintf(mock_label, sizeof mock_label, "%s", label);
    return FR_OK;
}
#endif

DRESULT disk_sync(BYTE pdrv)
{
    (void)pdrv;
    return RES_OK;
}

FRESULT f_close(FIL* fp)
{
    calls.closes++;
    calls.closed_modes |= fp->flag & (FA_READ | FA_WRITE);
    return fp->flag & FA_WRITE ? close_write_result : close_read_result;
}

FRESULT f_lseek(FIL* fp, FSIZE_t offset)
{
    if (seek_result != FR_OK)
        return seek_result;
#if FF_USE_FASTSEEK
    if (offset == CREATE_LINKMAP && fp->cltbl)
        return FR_NOT_ENOUGH_CORE;
#endif
    read_position = file_position = offset;
    fp->fptr = offset;
    return FR_OK;
}

FRESULT f_truncate(FIL* fp)
{
    return FR_OK;
}

void fdev_setup_stream(FILE* stream, int (*put)(char, FILE*), int (*get)(FILE*), int mode)
{
    assert(mode == _FDEV_SETUP_RW);
    device_stream = stream;
    stream_data = NULL;
    stream_put = put;
    stream_get = get;
}

void fdev_set_udata(FILE* stream, void* data)
{
    assert(stream == device_stream);
    stream_data = data;
}

void* fdev_get_udata(FILE* stream)
{
    assert(stream == device_stream);
    return stream_data;
}

uint16_t uart_testrx(uint8_t uart)
{
    assert(uart == 0);
    return send_uart_packet ? sizeof uart_packet - uart_packet_pos : 0;
}

uint8_t uart_getc(uint8_t uart)
{
    assert(uart_testrx(uart) > 0);
    return uart_packet[uart_packet_pos++];
}

void uart_putc(uint8_t uart, uint8_t data)
{
    assert(uart == 0 && uart_reply_size < sizeof uart_reply);
    if (uart_reply_size == 0 && data == 'C')
        send_uart_packet = true;
    uart_reply[uart_reply_size++] = data;
}

int save_ihex(uint32_t start, uint16_t end, FILE* stream)
{
    assert(start == UINT16_MAX && end == UINT16_MAX);
    calls.hex_saves++;
    if (stream == stdout) {
        assert(rx_hook);
        return 0;
    }
    assert(stream == device_stream && !rx_hook);
    return write_result == FR_OK ? 0 : EOF;
}

int printf_P(const char* format, ...)
{
    if (strcmp(format, "error writing file") == 0) {
        calls.write_errors++;
    } else if (strcmp(format, "error %S: %S\n") == 0) {
        va_list args;
        va_start(args, format);
        const char* op = va_arg(args, const char*);
        va_end(args);
        if (strcmp(op, "writing file") == 0)
            calls.write_errors++;
    }
    return 0;
}

static void check_fill(const char* command, uint32_t start, unsigned len)
{
    char start_text[9], end_text[9];
    snprintf(start_text, sizeof start_text, "%" PRIx32, start);
    snprintf(end_text, sizeof end_text, "%" PRIx32, start + len - 1);
    char* args[] = { (char*)command, start_text, end_text, "aa" };
    bool video = strcmp(command, "tmsfill") == 0;
    uint8_t* memory = video ? vram : ram;

    reset();
    memset(memory + start, 0, len + 1);
    (video ? cli_tmsfill : cli_fill)(4, args);
    assert(calls.mem_writes == (video ? 0 : len));
    assert(calls.video_writes == (video ? len : 0));
    for (unsigned i = 0; i < len; i++)
        assert(memory[start + i] == 0xaa);
    assert(memory[start + len] == 0);
}

static void check_memory(mem_readfunc_t read, mem_writefunc_t write, uint32_t addr,
                         uint32_t base, unsigned len)
{
    uint8_t source[len ? len : 1], dest[len ? len : 1];
    reset();
    base_addr = base;
    for (unsigned i = 0; i < len; i++)
        source[i] = (uint8_t)(i ^ (i >> 8));
    memset(ram + base + addr, 0x55, len + 1);

    write(addr, len ? source : NULL, len);
    assert(calls.mem_writes == len);
    assert(memcmp(ram + base + addr, source, len) == 0);
    assert(ram[base + addr + len] == 0x55);

    read(addr, len ? dest : NULL, len);
    assert(calls.mem_reads == len);
    assert(memcmp(dest, source, len) == 0);
    if (!len)
        assert(calls.bus == 0);
    assert(!memory_requested && !data_output);
}

static void check_memory16(uint16_t addr, uint16_t len)
{
    uint8_t source[len ? len : 1], dest[len ? len : 1];
    reset();
    for (unsigned i = 0; i < len; i++)
        source[i] = (uint8_t)(i ^ (i >> 8));

    mem_write16(addr, len ? source : NULL, len);
    assert(calls.mem_writes == len);
    for (unsigned i = 0; i < len; i++)
        assert(ram[(uint16_t)(addr + i)] == source[i]);

    mem_read16(addr, len ? dest : NULL, len);
    assert(calls.mem_reads == len);
    assert(memcmp(dest, source, len) == 0);
    if (!len)
        assert(calls.bus == 0);
    assert(!memory_requested && !data_output);
}

static void check_dma_read(unsigned requested, unsigned available)
{
    FIL file;
    uint8_t scratch[512];
    uint32_t transferred = 99;
    unsigned expected = available < requested ? available : requested;
    // At 512 bytes this crosses page boundaries and the guest address wraps.
    uint16_t addr = 0xfeff;
    reset();
    file_size = available;
    for (unsigned i = 0; i < available; i++)
        file_data[i] = (uint8_t)(i ^ (i >> 8));
    for (unsigned i = 0; i <= available; i++)
        ram[(uint16_t)(addr + i)] = 0x55;

    assert(mem_stream_from_file(&file, mem_write, addr, requested, scratch, sizeof scratch, false, false, &transferred) == FR_OK);
    assert(transferred == expected);
    assert(calls.mem_writes == expected);
    for (unsigned i = 0; i < expected; i++)
        assert(ram[(uint16_t)(addr + i)] == file_data[i]);
    assert(ram[(uint16_t)(addr + expected)] == 0x55);
    unsigned reads = (expected + 511) / 512;
    if (expected < requested && expected % 512 == 0)
        reads++; // A read after the last full block discovers EOF.
    assert(calls.file_reads == reads);
    if (!expected)
        assert(calls.bus == 0);
}

static void check_dma_write(unsigned len)
{
    FIL file;
    uint8_t scratch[512];
    uint32_t transferred = 99;
    uint16_t addr = 0xfeff;
    reset();
    for (unsigned i = 0; i < len; i++)
        ram[(uint16_t)(addr + i)] = (uint8_t)(i ^ (i >> 8));

    assert(mem_stream_to_file(&file, mem_read, addr, len, scratch, sizeof scratch, false, &transferred) == FR_OK);
    assert(transferred == len);
    assert(calls.mem_reads == len);
    assert(calls.file_writes == (len + 511) / 512);
    for (unsigned i = 0; i < len; i++)
        assert(file_data[i] == ram[(uint16_t)(addr + i)]);
    if (!len)
        assert(calls.bus == 0);
}

static void check_save_ranges(void)
{
    char* reversed_bin[] = { "savebin", "100", "ff", "test.bin" };
    char* reversed_hex[] = { "savehex", "100", "ff", "test.hex" };
    char* extended_hex[] = { "savehex", "ffff", "10000", "test.hex" };
    reset();
    cli_savebin(4, reversed_bin);
    cli_savehex(4, reversed_hex);
    cli_savehex(4, extended_hex);
    assert(calls.bus == 0 && calls.opens == 0 && calls.hex_saves == 0);

    char* valid_bin[] = { "savebin", "0", "100", "test.bin" };
    char* valid_hex[] = { "savehex", "ffff", "ffff", "test.hex" };
    memset(ram, 0x42, 257);
    cli_savebin(4, valid_bin);
    assert(calls.mem_reads == 257 && file_position == 257);
    assert(calls.opens == 1 && calls.closes == 1 && calls.file_writes == 2);
    assert(memcmp(file_data, ram, 257) == 0);
    cli_savehex(4, valid_hex);
    assert(calls.opens == 2 && calls.closes == 2 && calls.hex_saves == 1);

    write_result = FR_DISK_ERR;
    cli_savehex(4, valid_hex);
    assert(calls.hex_saves == 2 && calls.write_errors == 1 && calls.closes == 3);

    char* console_hex[] = { "savehex", "ffff", "ffff", NULL };
    cli_savehex(3, console_hex);
    assert(calls.hex_saves == 3 && !rx_hook && calls.opens == 3 && calls.closes == 3);
    assert(calls.write_errors == 1);
}

static void check_stdio(void)
{
    FIL file;
    reset();
    assert(ffw_open(&file, stdout, "data.bin", FA_READ | FA_WRITE) == FR_OK);
    assert(stream_get(stdout) == _FDEV_EOF);
    file_data[0] = 'x';
    file_data[1] = 0xff;
    file_size = 2;
    assert(stream_get(stdout) == 'x');
    assert(stream_get(stdout) == 255);
    assert(stream_get(stdout) == _FDEV_EOF);
    read_result = FR_DISK_ERR;
    assert(stream_get(stdout) == _FDEV_ERR);

    assert(stream_put((char)0xff, stdout) == 0);
    assert(file_position == 1 && file_data[0] == 0xff);
    write_limit = file_position;
    assert(stream_put('x', stdout) == _FDEV_ERR);
    write_result = FR_DISK_ERR;
    assert(stream_put('x', stdout) == _FDEV_ERR);
    assert(ffw_close(&file) == FR_OK);
}

static void check_type(void)
{
    char* single[] = { "type", "data.bin", NULL };
    char* two[] = { "type", "data.bin", "next.txt", NULL };
    reset();
    read_result = FR_DISK_ERR;
    cli_type(2, single);
    assert(calls.file_reads == 1 && calls.closes == 1 && calls.closed_modes == FA_READ);

    reset();
    file_size = sizeof file_data;
    memset(file_data, ' ', file_size);
    file_data[63] = '\n';
    cancel_on_read = true;
    cli_type(3, two);
    assert(calls.opens == 1 && calls.file_reads == 1 && calls.closes == 1);
    assert(term_cancelled && !rx_hook);
}

static void check_copy(FRESULT result, unsigned closed_modes, unsigned closes)
{
    assert(ffw_copy("source.bin", "dest.bin") == result);
    assert(calls.opens == 2 && calls.closes == closes);
    assert(calls.closed_modes == closed_modes);
}

static void check_copies(void)
{
    reset();
    check_copy(FR_OK, FA_READ | FA_WRITE, 2);
    assert(calls.file_writes == 0); // Empty source.

    reset();
    file_size = 513;
    check_copy(FR_OK, FA_READ | FA_WRITE, 2);
    assert(calls.file_writes == 2 && file_position == file_size);

    reset();
    open_write_result = FR_EXIST;
    close_read_result = FR_DISK_ERR;
    check_copy(FR_EXIST, FA_READ, 1);

    reset();
    file_size = 4;
    write_limit = 2;
    close_write_result = FR_DISK_ERR;
    check_copy(FR_DENIED, FA_READ | FA_WRITE, 2);
    assert(calls.file_writes == 1 && file_position == 2);

    reset();
    read_result = FR_INT_ERR;
    close_write_result = FR_DISK_ERR;
    check_copy(FR_INT_ERR, FA_READ | FA_WRITE, 2);
    assert(calls.file_writes == 0);

    reset();
    close_write_result = FR_DISK_ERR;
    check_copy(FR_DISK_ERR, FA_READ | FA_WRITE, 2);

    reset();
    close_read_result = FR_INVALID_OBJECT;
    check_copy(FR_INVALID_OBJECT, FA_READ | FA_WRITE, 2);
}

static void check_file_ops(void)
{
    /* ffw_copy preserves source timestamp after closing destination. */
    reset();
    stat_info.fdate = 0x5c8b;
    stat_info.ftime = 0x4aa1;
    assert(ffw_copy("src.bin", "dst.bin") == FR_OK);
    assert(calls.stats == 1 && calls.utimes == 1);
    assert(last_utime_info.fdate == 0x5c8b && last_utime_info.ftime == 0x4aa1);

    /* ffw_copy skips f_utime when source fdate is zero. */
    reset();
    assert(ffw_copy("src.bin", "dst.bin") == FR_OK);
    assert(calls.stats == 1 && calls.utimes == 0);

    /* ffw_copy_overwrite guards dst, rejects self-copy, uses FA_CREATE_ALWAYS, preserves time. */
    reset();
    guard_result = FR_DENIED;
    assert(ffw_copy_overwrite("src.bin", "dst.bin") == FR_DENIED);
    assert(calls.guards == 1 && calls.opens == 1 && calls.closes == 1);

    reset();
    same_file_open = true;
    assert(ffw_copy_overwrite("src.bin", "src.bin") == FR_DENIED);
    assert(calls.guards == 1 && calls.opens == 2 && calls.closes == 2 && calls.utimes == 0);

    reset();
    stat_info.fdate = 0x5c8c;
    stat_info.ftime = 0x5020;
    assert(ffw_copy_overwrite("src.bin", "dst.bin") == FR_OK);
    assert(calls.guards == 1 && calls.opens == 3 && (open_modes[2] & FA_CREATE_ALWAYS));
    assert(calls.utimes == 1 && last_utime_info.fdate == 0x5c8c && last_utime_info.ftime == 0x5020);

    /* Typed deletes reject wrong entry kinds. */
    reset();
    stat_info.fattrib = AM_DIR;
    assert(ffw_delete_file("dir", NULL) == FR_DENIED && calls.unlinks == 0);
    assert(ffw_delete_dir("dir", NULL) == FR_OK && calls.unlinks == 1);

    reset();
    stat_info.fattrib = AM_ARC;
    assert(ffw_delete_dir("file.txt", NULL) == FR_NO_PATH && calls.unlinks == 0);
    assert(ffw_delete_file("file.txt", NULL) == FR_OK && calls.unlinks == 1);

    /* ffw_chmod guards active users and forwards attr/mask. */
    reset();
    guard_result = FR_LOCKED;
    assert(ffw_chmod("a.txt", AM_RDO, AM_RDO) == FR_LOCKED && calls.chmods == 0);
    reset();
    assert(ffw_chmod("a.txt", AM_RDO | AM_HID, AM_RDO | AM_HID | AM_ARC) == FR_OK);
    assert(calls.guards == 1 && calls.chmods == 1);
    assert(last_chmod_attr == (AM_RDO | AM_HID) && last_chmod_mask == (AM_RDO | AM_HID | AM_ARC));

    /* ffw_touch creates missing file or stamps existing file. */
    reset();
    stat_result = FR_NO_FILE;
    assert(ffw_touch("new.txt") == FR_OK);
    assert(calls.opens == 1 && (open_modes[0] & FA_CREATE_NEW) && calls.closes == 1);
    assert(calls.utimes == 0);

    reset();
    assert(ffw_touch("old.txt") == FR_OK);
    assert(calls.guards == 1 && calls.utimes == 1);
    assert(last_utime_info.fdate == (WORD)(mock_fattime >> 16));
    assert(last_utime_info.ftime == (WORD)mock_fattime);
}

static void check_optional_monitor(void)
{
#if FEAT_VOL_LABEL
    label_gets = label_sets = 0;
    mock_label[0] = '\0';
    assert(ffw_setlabel("Z80CTRL") == FR_OK && label_sets == 1);
    char label[12];
    DWORD vsn = 0;
    assert(ffw_getlabel(label, &vsn) == FR_OK && label_gets == 1);
    assert(strcmp(label, "Z80CTRL") == 0 && vsn == 0x1234abcdUL);
    char* set_args[] = { "label", "MYCARD", NULL };
    cli_label(2, set_args);
    assert(strcmp(mock_label, "MYCARD") == 0);
    char* clr_args[] = { "label", "-", NULL };
    cli_label(2, clr_args);
    assert(mock_label[0] == '\0');
    char* vol_args[] = { "vol", NULL };
    cli_vol(1, vol_args);
    assert(label_gets == 2);
#endif
    char* echo_args[] = { "echo", "hello", "world", NULL };
    cli_echo(3, echo_args);
    char* echo_empty[] = { "echo", NULL };
    cli_echo(1, echo_empty);
    char* def_on[] = { "defecho", "on", NULL };
    char* def_q[] = { "defecho", NULL };
    char* def_off[] = { "defecho", "off", NULL };
    cli_defecho(2, def_on);
    cli_defecho(1, def_q);
    cli_defecho(2, def_off);
    char* rem_args[] = { "rem", "ignored", NULL };
    cli_rem(2, rem_args);
#if FEAT_RECURSIVE && FEAT_FORCE_DELETE
    reset();
    stat_info.fattrib = AM_ARC;
    char* dt_file_args[] = { "deltree", "/y", "single.txt", NULL };
    cli_deltree(3, dt_file_args);
    assert(calls.unlinks == 0);

    reset();
    stat_info.fattrib = AM_DIR;
    char* dt_dir_args[] = { "deltree", "/y", "subdir", NULL };
    cli_deltree(3, dt_dir_args);
    assert(calls.unlinks == 1);

    reset();
    stat_info.fattrib = AM_ARC;
    char* rm_args[] = { "rm", "-rf", "single.txt", NULL };
    cli_del(3, rm_args);
    assert(calls.unlinks == 1);
#endif
}

static void check_binary_load(void)
{
    /* A maximum length greater than the remaining file size permits EOF. */
    reset();
    file_size = 600;
    memset(file_data, 0x42, file_size);
    assert(mem_loadbin(mem_write, "TEST.BIN", 0x100, 100, 1024) == 0x100);
    assert(calls.mem_writes == 500 && calls.closes == 1);
    assert(!memcmp(ram + 0x100, file_data + 100, 500));

    reset();
    file_size = 600;
    assert(mem_loadbin(mem_write, "TEST.BIN", 0x100, 0, 100) == 0x100);
    assert(calls.mem_writes == 100 && calls.closes == 1);

    for (unsigned i = 0; i < 4; i++) {
        reset();
        file_size = 600;
        switch (i) {
        case 0: seek_result = FR_DISK_ERR; break;
        case 1: read_result = FR_DISK_ERR; break;
        case 2: short_read = true; break;
        case 3: close_read_result = FR_DISK_ERR; break;
        }
        assert(mem_loadbin(mem_write, "TEST.BIN", 0x100, 0, 0) == UINT32_MAX);
        assert(calls.closes == 1 && calls.mem_writes == (i == 3 ? 600 : 0));
    }
}

static void check_short_binary_save(void)
{
    char* args[] = { "savebin", "0", "100", "test.bin" };
    reset();
    write_limit = 127;
    cli_savebin(4, args);
    assert(calls.mem_reads == 256 && file_position == write_limit);
    assert(calls.file_writes == 1 && calls.write_errors == 1 && calls.closes == 1);
}

static void check_short_dma_write(void)
{
    FIL file;
    uint8_t scratch[512];
    uint32_t transferred;
    reset();
    write_limit = 600;
    assert(mem_stream_to_file(&file, mem_read, 0, 1024, scratch, sizeof scratch, false, &transferred) == FR_DENIED);
    assert(transferred == 600 && calls.file_writes == 2);

    reset();
    write_limit = 1;
    write_result = FR_DISK_ERR;
    assert(mem_stream_to_file(&file, mem_read, 0, 512, scratch, sizeof scratch, false, &transferred) == FR_DISK_ERR);
    assert(transferred == 1 && calls.file_writes == 1);

    reset();
    memcpy(ram + 0xfffc, "ABC", 4);
    char cbuf[8];
    assert(mem_read_cstr(0xfffc, cbuf, sizeof cbuf) && strcmp(cbuf, "ABC") == 0);
    memset(ram + 0xfffc, 'X', 4);
    assert(!mem_read_cstr(0xfffc, cbuf, sizeof cbuf));

    uint16_t out_len = 0;
    assert(mem_write_cstr(0x1000, 4, "ABC", &out_len) == FR_OK && out_len == 3);
    assert(memcmp(ram + 0x1000, "ABC", 4) == 0);
    assert(mem_write_cstr(0x1000, 3, "ABC", &out_len) == FR_INVALID_PARAMETER);
    assert(mem_write_cstr(0x1000, 0, "ABC", &out_len) == FR_INVALID_PARAMETER);
    assert(mem_write_cstr(0xfffc, 8, "ABC", &out_len) == FR_INVALID_PARAMETER);
}

static void check_short_disk_write(void)
{
    reset();
    file_size = SIMH_RAW137_77_BYTES;
    memset(file_data, 0, 3);
    assert(simh_floppy_mount(0, "disk.img"));
    simh_floppy_select(0);
    simh_floppy_control(0x04); // Load the head.
    assert(simh_floppy_sector() == 0);
    simh_floppy_control(0x80); // Start writing.
    for (unsigned i = 0; i < 137; i++)
        simh_floppy_write(i);

    write_limit = 80;
    simh_floppy_write(0xff); // The extra byte triggers the sector write.
    assert(calls.file_writes == 1 && calls.write_errors == 1);
    assert(simh_floppy_sector() == 0xff);

    write_limit = sizeof file_data;
    assert(simh_floppy_sector() == 2);
    assert(calls.file_writes == 3 && file_position == 137);
    for (unsigned i = 0; i < 137; i++)
        assert(file_data[i] == i);
    simh_floppy_unmount(0);
    simh_floppy_select(8);
}

static void check_short_xmodem_write(void)
{
    reset();
    write_limit = 64;
    char* args[] = { "recv.bin" };
    uart_packet_pos = uart_reply_size = 0;
    send_uart_packet = false;
    uart_packet[0] = 0x01; // SOH
    uart_packet[1] = 0x01;
    uart_packet[2] = 0xfe;
    memset(uart_packet + 3, 0x5a, 128);
    uart_packet[131] = 0xa5; // CRC-16/XMODEM of the payload is A541.
    uart_packet[132] = 0x41;
    assert(xm_receive(1, args) == -4);
    assert(calls.opens == 1 && calls.closes == 1);
    assert(calls.file_writes == 1 && file_position == write_limit);
    const uint8_t expected[] = { 'C', 0x18, 0x18, 0x18 };
    assert(uart_reply_size == sizeof expected);
    assert(memcmp(uart_reply, expected, sizeof expected) == 0);
}

int main(void)
{
    check_stdio();
    check_type();
    check_copies();
    check_file_ops();
    check_optional_monitor();
    check_binary_load();
    check_short_binary_save();
    check_short_dma_write();
    check_short_disk_write();
    check_short_xmodem_write();

    // Hexadecimal "fill 0 100 aa" requests 257 bytes.
    check_fill("fill", 0, 257);

    const unsigned lengths[] = { 0, 1, 255, 256, 257, 512 };
    for (unsigned i = 0; i < sizeof lengths / sizeof lengths[0]; i++) {
        unsigned len = lengths[i];
        check_memory16(0xf0, len);
        check_memory16(0xfff0, len);
        check_memory(mem_read, mem_write, 0xf0, 0, len);
        check_memory(mem_read, mem_write_P, 0xf0, 0, len);
        check_memory(mem_read_banked, mem_write_banked, 0xfff0, 0, len);
        check_memory(mem_read_banked, mem_write_banked_P, 0xfff0, 0x20000, len);
        check_dma_read(len, len);
        check_dma_write(len);
        if (len)
            check_fill("fill", 0xfff0, len);
    }
    check_memory16(0xfff4, 12);
    check_memory16(0xffff, UINT16_MAX);
    check_memory16(0x4064, 512);
    check_memory16(0x406c, 512);
    check_memory16(0x4000, 1);
    check_memory16(0x40ff, 1);
    check_memory(mem_read, mem_write, 0x4000, 0, 256);
    check_memory(mem_read, mem_write_P, 0x4000, 0, 256);
    check_memory(mem_read, mem_write, 0, 0, 0x10000);
    check_memory(mem_read_banked, mem_write_banked, 0xffff, 0x20000, 0x10002);
    reset();
    read_result = FR_DISK_ERR;
    memset(ram + 0x4064, 0xa5, 514);
    FIL err_file;
    uint8_t err_scratch[512];
    uint32_t err_xfer = 99;
    assert(mem_stream_from_file(&err_file, mem_write, 0x4064, 512, err_scratch, sizeof err_scratch, false, false, &err_xfer) == FR_DISK_ERR);
    assert(err_xfer == 0 && calls.mem_writes == 0);
    for (unsigned i = 0; i < 514; i++)
        assert(ram[0x4064 + i] == 0xa5);
    check_dma_read(1, 0);
    check_dma_read(512, 257);
    check_dma_read(513, 512);
    check_dma_read(1024, 1024);
    check_dma_write(1024);
    check_fill("tmsfill", 0, 257);

    char* reversed_fill[] = { "fill", "100", "ff", "aa" };
    char* reversed_video[] = { "tmsfill", "100", "ff", "aa" };
    reset();
    cli_fill(4, reversed_fill);
    cli_tmsfill(4, reversed_video);
    assert(calls.bus == 0 && calls.video_writes == 0);
    check_save_ranges();

    /* Behavioral memory detection: 512K banked, 64K unbanked, and no RAM. */
    reset();
    ram[0x0000] = 0x11;
    ram[0x8000] = 0x22;
    ram[0x10000] = 0x33;
    ram[0x18000] = 0x44;
    assert(mem_detect() == MEM_512K_RAM);
    assert(ram[0x0000] == 0x11 && ram[0x8000] == 0x22 &&
           ram[0x10000] == 0x33 && ram[0x18000] == 0x44);
    mem_bank_native(0x93);
    assert(mapper_port == MEM_BANK_BASE && mapper_value == 0x93);

    reset();
    ignore_bank = true;
    ram[0x0000] = 0x5a;
    ram[0x8000] = 0xa5;
    assert(mem_detect() == MEM_64K);
    assert(ram[0x0000] == 0x5a && ram[0x8000] == 0xa5);
    calls.bus = 0;
    mem_bank_addr(0x20000);
    mem_bank_native(0x10);
    assert(calls.bus == 0);

    reset();
    four_window_mode = true;
    ram[0x20UL * 0x4000] = 0x77;
    ram[0x21UL * 0x4000] = 0x88;
    assert(mem_detect() == MEM_512K_ROM_RAM);
    assert(ram[0x20UL * 0x4000] == 0x77 && ram[0x21UL * 0x4000] == 0x88);
    mem_bank_native(0xf2);
    const uint8_t expected_pages[] = {0x24, 0x25, 0x3e, 0x3f};
    assert(four_win_enable == 1 && !memcmp(four_win_pages, expected_pages, sizeof expected_pages));

    reset();
    read_only_mem = true;
    assert(mem_detect() == MEM_NONE);
    return 0;
}
