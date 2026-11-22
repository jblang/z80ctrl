#include <assert.h>
#include <inttypes.h>
#include <string.h>

#include "ffwrap.h"
#include "bus.h"
#include "ihex.h"
#include "io.h"
#include "memory.h"
#include "tms9918.h"
#include "z80ctrl.h"

FRESULT file_to_mem(FIL* fp, uint16_t base, UINT btr, UINT* br);
FRESULT mem_to_file(FIL* fp, uint16_t base, UINT btw, UINT* bw);

static uint8_t ram[0x100000];
static uint8_t vram[512];
static uint8_t file_data[1024];
static size_t file_size, file_position;
static uint32_t bank;
static uint8_t addr_hi, addr_lo, data_out;
static bool memory_requested;
uint32_t base_addr;

static struct {
    unsigned bus, mem_reads, mem_writes, video_writes;
    unsigned opens, closes, file_reads, file_writes, hex_saves;
} calls;

static void reset(void)
{
    memset(&calls, 0, sizeof calls);
    base_addr = 0;
    bank = 0;
    file_size = 0;
    file_position = 0;
    memory_requested = false;
}

void mock_gpio_direction(uint8_t port, uint8_t mask)
{
    assert(port == C && mask == GPIO_ALL);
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
    assert(port == C && memory_requested);
    calls.mem_reads++;
    return ram[bank + ((uint16_t)addr_hi << 8) + addr_lo];
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    assert(port == D && (mask == RD || mask == WR));
    calls.bus++;
    if (mask == WR && !high) {
        assert(memory_requested);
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

uint8_t io_out(uint8_t port, uint8_t value)
{
    assert(port == BANK_PORT);
    calls.bus++;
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
    *read = file_size - file_position < len ? file_size - file_position : len;
    memcpy(buf, file_data + file_position, *read);
    file_position += *read;
    return FR_OK;
}

FRESULT f_write(FIL* fp, const void* buf, UINT len, UINT* written)
{
    calls.file_writes++;
    assert(file_position + len <= sizeof file_data);
    memcpy(file_data + file_position, buf, len);
    *written = len;
    file_position += len;
    return FR_OK;
}

FRESULT ffw_open(FIL* fp, FILE* stream, const TCHAR* name, BYTE mode)
{
    calls.opens++;
    return FR_OK;
}

FRESULT ffw_write(FIL* fp, void* buf, UINT len, UINT* written)
{
    return f_write(fp, buf, len, written);
}

FRESULT ffw_close(FIL* fp)
{
    calls.closes++;
    return FR_OK;
}

int save_ihex(uint32_t start, uint16_t end, FILE* stream)
{
    assert(start == UINT16_MAX && end == UINT16_MAX);
    calls.hex_saves++;
    return 0;
}

int printf_P(const char* format, ...)
{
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
    cli_fill(4, args);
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
    assert(!memory_requested);
}

static void check_dma_read(unsigned requested, unsigned available)
{
    FIL file;
    UINT transferred = 99;
    unsigned expected = available < requested ? available : requested;
    // At 512 bytes this crosses page boundaries and the guest address wraps.
    uint16_t addr = 0xfeff;
    reset();
    file_size = available;
    for (unsigned i = 0; i < available; i++)
        file_data[i] = (uint8_t)(i ^ (i >> 8));
    for (unsigned i = 0; i <= available; i++)
        ram[(uint16_t)(addr + i)] = 0x55;

    assert(file_to_mem(&file, addr, requested, &transferred) == FR_OK);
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
    UINT transferred = 99;
    uint16_t addr = 0xfeff;
    reset();
    for (unsigned i = 0; i < len; i++)
        ram[(uint16_t)(addr + i)] = (uint8_t)(i ^ (i >> 8));

    assert(mem_to_file(&file, addr, len, &transferred) == FR_OK);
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
}

int main(void)
{
    // Hexadecimal "fill 0 100 aa" requests 257 bytes.
    check_fill("fill", 0, 257);

    const unsigned lengths[] = { 0, 1, 255, 256, 257, 512 };
    for (unsigned i = 0; i < sizeof lengths / sizeof lengths[0]; i++) {
        unsigned len = lengths[i];
        check_memory(mem_read, mem_write, 0xf0, 0, len);
        check_memory(mem_read, mem_write_P, 0xf0, 0, len);
        check_memory(mem_read_banked, mem_write_banked, 0xfff0, 0, len);
        check_memory(mem_read_banked, mem_write_banked_P, 0xfff0, 0x20000, len);
        check_dma_read(len, len);
        check_dma_write(len);
        if (len)
            check_fill("fill", 0xfff0, len);
    }
    check_memory(mem_read_banked, mem_write_banked, 0xffff, 0x20000, 0x10002);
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
    cli_fill(4, reversed_video);
    assert(calls.bus == 0 && calls.video_writes == 0);
    check_save_ranges();
    return 0;
}
