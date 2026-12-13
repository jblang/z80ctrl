#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "disasm.h"
#include "memory.h"

static const uint8_t* cursor;
static size_t remaining;

static uint8_t next_byte(void)
{
    assert(remaining);
    remaining--;
    return *cursor++;
}

static void check(const uint8_t* bytes, size_t count, const char* text)
{
    char output[64 + 1];
    memset(output, 'X', sizeof output);
    cursor = bytes;
    remaining = count;
    uint8_t written = disasm(next_byte, output);
    assert(remaining == 0);
    assert(written < 64 && written == strlen(text));
    assert(memcmp(output, text, written + 1) == 0 && output[written + 1] == 'X');
}

#define CHECK(text, ...) check((uint8_t[]){ __VA_ARGS__ }, sizeof (uint8_t[]){ __VA_ARGS__ }, text)

static void check_indexed(void)
{
    for (int d = -128; d <= 127; d++) {
        for (unsigned i = 0; i < 2; i++) {
            uint8_t prefix = i ? 0xfd : 0xdd;
            char index = i ? 'y' : 'x';
            char text[64];
            sprintf(text, "ld a, (i%c%+d)", index, d);
            CHECK(text, prefix, 0x7e, d);
            sprintf(text, "bit 0, (i%c%+d)", index, d);
            CHECK(text, prefix, 0xcb, d, 0x46);
        }
    }

    CHECK("jp (ix)", 0xdd, 0xe9);
    CHECK("jp (iy)", 0xfd, 0xe9);
    CHECK("ld (ix-128), 0ffh", 0xdd, 0x36, 0x80, 0xff);
    CHECK("ld h, (iy-1)", 0xfd, 0x66, 0xff);
    CHECK("ld (ix+0), l", 0xdd, 0x75, 0);
    CHECK("ld iyh, iyl", 0xfd, 0x65);
    CHECK("add ix, ix", 0xdd, 0x29);
    CHECK("ex de, hl", 0xfd, 0xeb);
    CHECK("halt", 0xdd, 0x76);

    /* Only operations that write memory also copy the result to a register. */
    CHECK("ld b, rlc (ix-1)", 0xdd, 0xcb, 0xff, 0x00);
    CHECK("bit 0, (iy-128)", 0xfd, 0xcb, 0x80, 0x44);
    CHECK("ld h, res 7, (iy-128)", 0xfd, 0xcb, 0x80, 0xbc);
    CHECK("ld l, set 0, (ix+127)", 0xdd, 0xcb, 0x7f, 0xc5);
    CHECK("srl (iy+0)", 0xfd, 0xcb, 0, 0x3e);
}

/* Exercise every opcode slot with the longest legal prefix chain.
 * The callback traps any read beyond the seven-byte input contract. */
static void check_bounds(void)
{
    for (unsigned op = 0; op < 256; op++) {
        const uint8_t cases[][7] = {
            { op, 0xff, 0xff },
            { 0xed, op, 0xff, 0xff },
            { 0xcb, op },
            { 0xfd, 0xdd, 0xfd, op, 0x80, 0xff, 0xff },
            { 0xdd, 0xfd, 0xdd, 0xcb, 0x80, op },
            { 0xdd, 0xfd, 0xdd, 0xed, op, 0xff, 0xff },
        };
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            char output[64];
            cursor = cases[i];
            remaining = sizeof cases[i];
            memset(output, 'X', sizeof output);
            uint8_t n = disasm(next_byte, output);
            assert(n && n < sizeof output && output[n] == '\0');
            assert(strlen(output) == n);
        }
    }
}

/* Capture a listing across the 16-bit address wrap. */
static char listing[1024];
static size_t used;

int printf_P(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    int n = vsnprintf(listing + used, sizeof listing - used, format, args);
    va_end(args);
    assert(n >= 0 && (size_t)n < sizeof listing - used);
    used += n;
    return n;
}

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    static const uint8_t program[] = {
        0xfd, 0xcb, 0x80, 0xbc, 0xdd, 0xfd, 0xdd, 0xed, 0x43, 0xff, 0xaf
    };
    uint8_t* dest = buf;
    while (len--) {
        uint16_t i = addr++ - 0xfffb;
        *dest++ = i < sizeof program ? program[i] : 0;
    }
}

static void check_listing(void)
{
    disasm_mem(0xffe0, 0xffff);
    assert(strstr(listing, "0ffe0 00          .    nop\n") == listing);
    const char* tail = strstr(listing, "0fffb ");
    assert(tail && !strcmp(tail,
        "0fffb fd cb 80 bc .... ld h, res 7, (iy-128)\n"
        "0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"));

    /* The same instruction can cross the 32-bit listing limit. Finish
     * printing it without starting another instruction at address 6. */
    used = 0;
    disasm_mem(0xffffffe0, UINT32_MAX);
    tail = strstr(listing, "ffffffff ");
    assert(tail && !strcmp(tail,
        "ffffffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"));
}

int main(void)
{
    CHECK("nop", 0);
    CHECK("ld bc, 0af34h", 0x01, 0x34, 0xaf);
    CHECK("ld a, 0a0h", 0x3e, 0xa0);
    CHECK("jr nz, -128", 0x20, 0x80);
    CHECK("ldir", 0xed, 0xb0);
    CHECK("bit 0, (ix+5)", 0xdd, 0xcb, 5, 0x46);
    CHECK("nop", 0xdd, 0xdd, 0xdd, 0xdd);
    CHECK("ret", 0xc9);
    CHECK("dec (hl)", 0x35);
    CHECK("ccf", 0x3f);
    CHECK("ret po", 0xe0);
    CHECK("jp c, 0a000h", 0xda, 0, 0xa0);
    CHECK("call m, 9fffh", 0xfc, 0xff, 0x9f);
    CHECK("adc a, 9fh", 0xce, 0x9f);
    CHECK("sub 00h", 0xd6, 0);
    CHECK("rst 38h", 0xff);
    check_indexed();
    check_bounds();
    check_listing();
    CHECK("inc iy", 0xdd, 0xfd, 0x23);
    CHECK("ld (0ffffh), hl", 0xfd, 0xdd, 0xfd, 0xed, 0x63, 0xff, 0xff);
    CHECK("set 5, e", 0xcb, 0xeb);
    CHECK("nop8", 0xed, 0xdd);
    CHECK("nop8", 0xed, 0x77);
    CHECK("nop8", 0xed, 0x7f);
    CHECK("im 0", 0xed, 0x4e);
    CHECK("im 0", 0xed, 0x6e);
    CHECK("in (c)", 0xed, 0x70);
    CHECK("out (c), 0", 0xed, 0x71);
    return 0;
}
