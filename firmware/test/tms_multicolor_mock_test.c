#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "fat.h"
#include "ffwrap.h"

#include "io.h"
#include "tms9918.h"

#define NAME_TABLE 0x3800

extern uint8_t tms_base;
static uint8_t vram[0x4000];
static uint16_t vram_addr;
static bool second_control_byte, name_table_write;
static uint8_t control_byte;
static unsigned name_table_bytes;

uint8_t io_out(uint8_t port, uint8_t value)
{
    if (port == TMS_BASE + 1) {
        if (!second_control_byte) {
            control_byte = value;
        } else if (!(value & 0x80)) {
            assert(value & 0x40);
            vram_addr = ((value & 0x3f) << 8) | control_byte;
            name_table_write = vram_addr == NAME_TABLE;
        }
        second_control_byte = !second_control_byte;
    } else {
        assert(port == TMS_BASE && !second_control_byte && vram_addr < sizeof vram);
        vram[vram_addr++] = value;
        if (name_table_write)
            name_table_bytes++;
    }
    return 1;
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    assert(port == C && mask == GPIO_ALL && output);
}

static uint8_t font[2048];
static unsigned font_size;
static bool missing;
static unsigned reports, opens;

FRESULT fat_guard_mutation(const char* path, bool close_cpmfs)
{
    assert(0); // The font loader only opens files for reading.
    return FR_DENIED;
}

FRESULT f_open(FIL* file, const char* name, BYTE mode)
{
    opens++;
    assert(!strcmp(name, "/FONT.BIN") && mode == FA_READ);
    *file = (FIL){ .obj.objsize = font_size };
    return missing ? FR_NO_FILE : FR_OK;
}

FRESULT f_read(FIL* file, void* dst, UINT len, UINT* got)
{
    assert(file->fptr + len <= font_size);
    memcpy(dst, font + file->fptr, len);
    file->fptr += len;
    *got = len;
    return FR_OK;
}

FRESULT f_close(FIL* file) { (void)file; return FR_OK; }
int printf_P(const char* fmt, ...) { (void)fmt; reports++; return 0; }

int main(int argc, char** argv)
{
    tms_base = TMS_BASE;
    assert(argc == 2);
    FILE* input = fopen(argv[1], "rb");
    assert(input && fread(font, 1, sizeof font, input) == sizeof font && fgetc(input) == EOF);
    fclose(input);
    missing = true;
    tms_init(TMS_TEXT);
    assert(reports == 1);
    missing = false;
    font_size = sizeof font - 1;
    tms_init(TMS_TEXT);
    assert(reports == 2);
    font_size = sizeof font;
    tms_init(TMS_TEXT);
    assert(reports == 2 && !memcmp(vram, font, sizeof font));
    const uint16_t modes[] = { TMS_TEXT, TMS_TILE, TMS_TILE };
    for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; i++) {
        font[i] ^= 0xff;
        tms_init(modes[i]);
        assert(opens == 4 + i && !memcmp(vram, font, sizeof font));
    }
    missing = true;
    tms_init(TMS_BITMAP);
    tms_init(TMS_BLANK);
    name_table_bytes = 0;
    tms_init(TMS_MULTICOLOR);
    assert(name_table_bytes == 768);
    for (unsigned row = 0; row < 24; row++)
        for (unsigned column = 0; column < 32; column++)
            assert(vram[NAME_TABLE + 32 * row + column] == 32 * (row / 4) + column);
    assert(opens == 6 && reports == 2);
    return 0;
}
