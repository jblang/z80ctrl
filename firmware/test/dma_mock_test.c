#include <assert.h>
#include <string.h>
#include "dma.h"
#include "memory.h"
#include "ffwrap.h"

uint32_t base_addr;
mem_type_t mem_type = MEM_512K_RAM;
static uint8_t guest[0x100000];
static uint8_t image[1024];
static uint32_t image_size, short_at;
static bool opened, close_fail;
static unsigned writes;

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

FRESULT f_open(FIL* file, const TCHAR* name, BYTE mode)
{
    assert(!opened && mode == FA_READ && !strcmp(name, "COPY.PRG"));
    *file = (FIL){.obj.objsize = image_size};
    opened = true;
    return FR_OK;
}

FRESULT ffw_close(FIL* file)
{
    (void)file;
    assert(opened);
    opened = false;
    return close_fail ? FR_DISK_ERR : FR_OK;
}

FRESULT f_read(FIL* file, void* dst, UINT len, UINT* got)
{
    assert(opened && f_tell(file) + len <= image_size);
    *got = f_tell(file) == short_at ? len - 1 : len;
    memcpy(dst, image + f_tell(file), *got);
    file->fptr += *got;
    return FR_OK;
}

FRESULT ffw_read(FIL* file, void* dst, UINT len, UINT* got)
{
    return f_read(file, dst, len, got);
}

static uint8_t mapped_banks;
static unsigned selections;

void mem_bank_native(uint8_t banks)
{
    mapped_banks = banks;
    selections++;
}

static uint32_t physical(uint16_t address)
{
    uint8_t page = address < 0x8000 ? mapped_banks & 15 : mapped_banks >> 4;
    uint32_t offset = mem_type == MEM_512K_ROM_RAM ? 0x80000UL : 0;
    return offset + (uint32_t)page * 0x8000 + (address & 0x7fff);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= 0x10000);
    const uint8_t* data = buf;
    for (uint32_t i = 0; i < len; i++)
        guest[physical(addr + i)] = data[i];
    writes += len;
}

static void fixture(uint16_t entry, uint16_t dst)
{
    base_addr = 0x20000; /* Header mapping must be independent of monitor base. */
    mem_type = MEM_512K_RAM;
    writes = selections = 0;
    mapped_banks = 0x54;
    close_fail = false;
    short_at = UINT32_MAX;
    image_size = sizeof image;
    memset(image, 0x42, sizeof image);
    memset(guest, 0xa5, sizeof guest);
    image[0] = PRG_MAGIC;
    image[1] = 0x10;
    image[2] = entry;
    image[3] = entry >> 8;
    image[4] = dst;
    image[5] = dst >> 8;
}

static uint32_t load(void)
{
    char name[] = "copy.prg";
    char* argv[] = {name, "/src/a.bin", "/dst/b.bin"};
    uint8_t banks = 0xff;
    uint32_t result = dma_load_prg("COPY.PRG", 3, argv, &banks);
    name[0] = 'X';
    assert(!opened && base_addr == 0x20000);
    assert(banks == (result == UINT32_MAX ? 0xff : image[1]));
    return result;
}

static void rejected(void)
{
    assert(load() == UINT32_MAX && !writes && !selections);
    for (size_t i = 0; i < sizeof guest; ++i)
        assert(guest[i] == 0xa5);
}

int main(void)
{
    fixture(0x100, 0x9000);
    image[1] = 0x93;
    assert(load() == 0x100 && selections == 1);
    assert(!memcmp(guest + 0x18100, image + PRG_HEADER_SIZE, sizeof image - PRG_HEADER_SIZE));
    assert(guest[0x49000] == 3);
    assert(!memcmp(guest + 0x49001, "copy.prg\0/src/a.bin\0/dst/b.bin", 31));
    assert(guest[0x180ff] == 0xa5 && guest[0x49020] == 0xa5);
    assert(guest[0x100] == 0xa5 && guest[0x2100] == 0xa5 && guest[0x29000] == 0xa5);

    /* A reserved argument area inside the payload is filled after loading. */
    fixture(0x7e00, 0x7ff0);
    image[1] = 0x93;
    assert(load() == 0x7e00);
    assert(guest[0x1fff0] == 3);
    assert(!memcmp(guest + 0x1fff1, "copy.prg\0/src/a", 15));
    assert(!memcmp(guest + 0x48000, ".bin\0/dst/b.bin", 16));
    assert(guest[0x1ffef] == 0x42 && guest[0x48010] == 0x42);

    fixture(0x100, 0xfeff);
    char full[256];
    memset(full, 'X', sizeof full - 1);
    full[255] = 0;
    char* argv[] = {full};
    uint8_t banks;
    assert(dma_load_prg("COPY.PRG", 1, argv, &banks) == 0x100);
    assert(guest[0xfeff] == 1 && !memcmp(guest + 0xff00, full, sizeof full));
    assert(guest[0x10000] == 0xa5);

    fixture(0, 0x9000);
    mem_type = MEM_512K_ROM_RAM;
    image[1] = 0xf2;
    assert(load() == 0);
    assert(!memcmp(guest + 0x90000, image + PRG_HEADER_SIZE, image_size - PRG_HEADER_SIZE));
    assert(guest[0xf9000] == 3 && !memcmp(guest + 0xf9001, "copy.prg", 9));
    assert(guest[0x10000] == 0xa5);

    fixture(0x100, 0x1000);
    char* too_many[] = {full, "X"};
    assert(dma_load_prg("COPY.PRG", 2, too_many, &banks) == UINT32_MAX && !writes);
    assert(dma_load_prg("COPY.PRG", 0, argv, &banks) == UINT32_MAX && !writes);

    fixture(0x100, 0xff00);
    rejected();
    fixture(0x100, 2);
    rejected();
    fixture(1, 0x1000);
    rejected();
    fixture(0x100, 0x1000);
    image_size = PRG_HEADER_SIZE;
    rejected();
    fixture(0x100, 0x1000);
    image[0] = 0;
    rejected();
    fixture(0xfe00, 0x1000);
    rejected();
    fixture(0x100, 0x1000);
    mem_type = MEM_NONE;
    rejected();
    fixture(0x100, 0x1000);
    mem_type = MEM_64K;
    image[1] = 0x32;
    rejected();
    fixture(0x100, 0x1000);
    mem_type = MEM_64K;
    assert(load() == 0x100 && guest[0x1000] == 3);
    fixture(0x100, 0x1000);
    image_size = 1;
    rejected();
    fixture(0x100, 0x1000);
    short_at = 0;
    rejected();
    fixture(0x100, 0x1000);
    short_at = 512;
    assert(load() == UINT32_MAX && guest[0x1000] == 0xa5);
    fixture(0x100, 0x1000);
    close_fail = true;
    assert(load() == UINT32_MAX && guest[0x1000] == 0xa5);

    fixture(0x100, 0);
    assert(load() == 0x100);
    assert(!memcmp(guest + 0x100, image + PRG_HEADER_SIZE, image_size - PRG_HEADER_SIZE));
    assert(guest[0] == 0xa5 && writes == image_size - PRG_HEADER_SIZE);
    return 0;
}
