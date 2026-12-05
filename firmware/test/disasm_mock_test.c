#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "disasm.h"

static const uint8_t bytes[] = { 0x00, 0x01, 0x34, 0xaf, 0x3e, 0xa0, 0xed, 0xb0,
    0xdd, 0xcb, 0x05, 0x46, 0xdd, 0xdd, 0xdd, 0xdd, 0x00, 0xc9 };
static size_t position;

static uint8_t next_byte(void)
{
    assert(position < sizeof bytes);
    return bytes[position++];
}

static void check_instruction(const char* text, size_t byte_count)
{
    char output[64];
    size_t start = position;
    memset(output, 'X', sizeof output);
    uint8_t written = disasm(next_byte, output);
    assert(written == strlen(text));
    assert(strcmp(output, text) == 0 && output[written + 1] == 'X');
    assert(position - start == byte_count);
}

int main(void)
{
    check_instruction("nop", 1);
    check_instruction("ld bc, 0af34h", 3);
    check_instruction("ld a, 0a0h", 2);
    check_instruction("ldir", 2);
    check_instruction("bit 0, (ix+5)", 4);
    check_instruction("nop", 4);
    check_instruction("nop", 1);
    check_instruction("ret", 1);
    assert(position == sizeof bytes);
    return 0;
}
