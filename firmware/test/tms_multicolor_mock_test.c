#include <assert.h>
#include <stdbool.h>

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

int main(void)
{
    tms_base = TMS_BASE;
    tms_init(TMS_MULTICOLOR);
    assert(name_table_bytes == 768);
    for (unsigned row = 0; row < 24; row++)
        for (unsigned column = 0; column < 32; column++)
            assert(vram[NAME_TABLE + 32 * row + column] == 32 * (row / 4) + column);
    return 0;
}
