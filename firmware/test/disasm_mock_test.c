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
    char output[DISASM_TEXT_SIZE + 1];
    memset(output, 'X', sizeof output);
    cursor = bytes;
    remaining = count;
    uint8_t written = disasm(output, next_byte);
    assert(remaining == 0);
    assert(written < DISASM_TEXT_SIZE && written == strlen(text));
    assert(memcmp(output, text, written + 1) == 0 && output[written + 1] == 'X');
}

#define CHECK(text, ...) check((uint8_t[]){ __VA_ARGS__ }, sizeof (uint8_t[]){ __VA_ARGS__ }, text)

static void check_conditions(void)
{
    /* RET, JP and CALL share the same condition choices. */
    static const char* const cond[] = { "nz", "z", "nc", "c", "po", "pe", "p", "m" };
    for (unsigned y = 0; y < 8; y++) {
        char text[DISASM_TEXT_SIZE];
        sprintf(text, "ret %s", cond[y]);
        CHECK(text, 0xc0 + 8 * y);
        sprintf(text, "jp %s, 1234h", cond[y]);
        CHECK(text, 0xc2 + 8 * y, 0x34, 0x12);
        sprintf(text, "call %s, 1234h", cond[y]);
        CHECK(text, 0xc4 + 8 * y, 0x34, 0x12);
    }

    CHECK("ret po", 0xe0);
    CHECK("jp c, 0a000h", 0xda, 0, 0xa0);
    CHECK("call m, 9fffh", 0xfc, 0xff, 0x9f);
}

static void check_base_and_cb_opcodes(void)
{
    CHECK("nop", 0);
    CHECK("ret", 0xc9);
    CHECK("dec (hl)", 0x35);
    CHECK("ccf", 0x3f);
    CHECK("rst 38h", 0xff);
    CHECK("set 5, e", 0xcb, 0xeb);

    /* LD uses the same table twice, once by y and once by z. */
    static const char* const reg[] = { "b", "c", "d", "e", "h", "l", "(hl)", "a" };
    for (unsigned y = 0; y < 8; y++) {
        for (unsigned z = 0; z < 8; z++) {
            char text[DISASM_TEXT_SIZE];
            sprintf(text, "ld %s, %s", reg[y], reg[z]);
            CHECK(y == 6 && z == 6 ? "halt" : text, 0x40 + 8 * y + z);
        }
    }

    /* Register and immediate ALU forms share the explicit accumulator rule. */
    CHECK("sbc a, l", 0x9d);
    CHECK("sbc a, 05h", 0xde, 5);
    CHECK("xor l", 0xad);
    CHECK("xor 05h", 0xee, 5);
    CHECK("adc a, 9fh", 0xce, 0x9f);
    CHECK("sub 00h", 0xd6, 0);
}

static void check_register_pairs(void)
{
    CHECK("inc de", 0x13);
    CHECK("adc hl, de", 0xed, 0x5a);

    /* The upper half of each list repeats the alternating operations. */
    CHECK("ld sp, 1234h", 0x31, 0x34, 0x12);
    CHECK("add hl, sp", 0x39);
    CHECK("inc sp", 0x33);
    CHECK("dec sp", 0x3b);
    CHECK("sbc hl, sp", 0xed, 0x72);
    CHECK("adc hl, sp", 0xed, 0x7a);
}

static void check_symmetric_loads(void)
{
    /* Each store and its matching load use the same operands in reverse order. */
    CHECK("ld (bc), a", 0x02);
    CHECK("ld a, (bc)", 0x0a);
    CHECK("ld (de), a", 0x12);
    CHECK("ld a, (de)", 0x1a);
    CHECK("ld (1234h), hl", 0x22, 0x34, 0x12);
    CHECK("ld hl, (1234h)", 0x2a, 0x34, 0x12);
    CHECK("ld (1234h), ix", 0xdd, 0x22, 0x34, 0x12);
    CHECK("ld ix, (1234h)", 0xdd, 0x2a, 0x34, 0x12);
    CHECK("ld (1234h), a", 0x32, 0x34, 0x12);
    CHECK("ld a, (1234h)", 0x3a, 0x34, 0x12);
    static const char* const pair[] = { "bc", "de", "hl", "sp" };
    for (unsigned i = 0; i < 4; i++) {
        char text[DISASM_TEXT_SIZE];
        sprintf(text, "ld (1234h), %s", pair[i]);
        CHECK(text, 0xed, 0x43 + 16 * i, 0x34, 0x12);
        sprintf(text, "ld %s, (1234h)", pair[i]);
        CHECK(text, 0xed, 0x4b + 16 * i, 0x34, 0x12);
    }
}

static void check_ed_opcodes(void)
{
    CHECK("nop8", 0xed, 0xdd);
    CHECK("nop8", 0xed, 0x77);
    CHECK("nop8", 0xed, 0x7f);
    CHECK("im 0", 0xed, 0x4e);
    CHECK("im 0", 0xed, 0x6e);
    CHECK("im 1", 0xed, 0x76);
    CHECK("im 2", 0xed, 0x7e);
    CHECK("in (c)", 0xed, 0x70);
    CHECK("out (c), 0", 0xed, 0x71);
    CHECK("ldir", 0xed, 0xb0);

    /* Only y = 4..7 select block instructions. ED 80h–9Fh must stay NOP8. */
    static const char* const block[][4] = {
        { "ldi", "cpi", "ini", "outi" },
        { "ldd", "cpd", "ind", "outd" },
        { "ldir", "cpir", "inir", "otir" },
        { "lddr", "cpdr", "indr", "otdr" },
    };
    for (unsigned op = 0x80; op < 0xa0; op++)
        CHECK("nop8", 0xed, op);
    for (unsigned y = 4; y < 8; y++)
        for (unsigned z = 0; z < 8; z++)
            CHECK(z < 4 ? block[y - 4][z] : "nop8", 0xed, 0x80 + 8 * y + z);
}

static void check_immediates(void)
{
    CHECK("ld bc, 0af34h", 0x01, 0x34, 0xaf);
    CHECK("ld a, 0a0h", 0x3e, 0xa0);

    /* Compare the AVR formatter with host printf for every immediate.
     * Only the first printed digit determines whether a leading 0 is needed. */
    char text[DISASM_TEXT_SIZE];
    for (unsigned value = 0; value <= 0xff; value++) {
        const char* prefix = value >= 0xa0 ? "0" : "";
        sprintf(text, "ld a, %s%02xh", prefix, value);
        CHECK(text, 0x3e, value);
        sprintf(text, "out (%s%02xh), a", prefix, value);
        CHECK(text, 0xd3, value);
    }
    for (unsigned value = 0; value <= 0xffff; value++) {
        const char* prefix = value >= 0xa000 ? "0" : "";
        sprintf(text, "ld bc, %s%04xh", prefix, value);
        CHECK(text, 0x01, value & 0xff, value >> 8);
        sprintf(text, "ld (%s%04xh), hl", prefix, value);
        CHECK(text, 0x22, value & 0xff, value >> 8);
    }
}

static void check_displacements(void)
{
    for (int d = -128; d <= 127; d++) {
        /* Only indexed operands print a plus sign for zero and positive offsets. */
        char text[64];
        sprintf(text, "jr %d", d);
        CHECK(text, 0x18, d);
        sprintf(text, "jr nz, %d", d);
        CHECK(text, 0x20, d);
        sprintf(text, "djnz %d", d);
        CHECK(text, 0x10, d);
        for (unsigned i = 0; i < 2; i++) {
            uint8_t prefix = i ? 0xfd : 0xdd;
            char index = i ? 'y' : 'x';
            sprintf(text, "ld a, (i%c%+d)", index, d);
            CHECK(text, prefix, 0x7e, d);
            sprintf(text, "bit 0, (i%c%+d)", index, d);
            CHECK(text, prefix, 0xcb, d, 0x46);
        }
    }
}

static void check_indexed(void)
{
    CHECK("jp (ix)", 0xdd, 0xe9);
    CHECK("jp (iy)", 0xfd, 0xe9);
    CHECK("ld (ix-128), 0ffh", 0xdd, 0x36, 0x80, 0xff);
    CHECK("ld h, (iy-1)", 0xfd, 0x66, 0xff);
    CHECK("ld (ix+0), l", 0xdd, 0x75, 0);
    CHECK("ld ixh, ixl", 0xdd, 0x65);
    CHECK("ld iyh, iyl", 0xfd, 0x65);
    CHECK("add ix, ix", 0xdd, 0x29);
    CHECK("add iy, iy", 0xfd, 0x29);
    CHECK("ex de, hl", 0xfd, 0xeb);
    CHECK("ex (sp), iy", 0xfd, 0xe3);
    CHECK("halt", 0xdd, 0x76);

    /* The last index prefix wins in BASE and CB. ED ignores both. */
    CHECK("inc iy", 0xdd, 0xfd, 0x23);
    CHECK("ld (0ffffh), hl", 0xfd, 0xdd, 0xfd, 0xed, 0x63, 0xff, 0xff);
    CHECK("rlc (iy-1)", 0xdd, 0xfd, 0xcb, 0xff, 0x06);
    CHECK("adc hl, hl", 0xdd, 0xfd, 0xed, 0x6a);

    /* BIT ignores z. A write also copies to the register unless z = 6. */
    CHECK("bit 0, (ix+5)", 0xdd, 0xcb, 5, 0x46);
    CHECK("ld b, rlc (ix-1)", 0xdd, 0xcb, 0xff, 0x00);
    CHECK("bit 0, (iy-128)", 0xfd, 0xcb, 0x80, 0x44);
    CHECK("ld h, res 7, (iy-128)", 0xfd, 0xcb, 0x80, 0xbc);
    CHECK("res 7, (iy-128)", 0xfd, 0xcb, 0x80, 0xbe);
    CHECK("ld l, set 0, (ix+127)", 0xdd, 0xcb, 0x7f, 0xc5);
    CHECK("set 0, (ix+127)", 0xdd, 0xcb, 0x7f, 0xc6);
    CHECK("srl (iy+0)", 0xfd, 0xcb, 0, 0x3e);
}

/* Three index prefixes leave room for a four-byte ED instruction.
 * The fourth consecutive index prefix ends the decode as NOP. The
 * callback traps any read beyond the seven-byte input contract. */
static void check_bounds(void)
{
    CHECK("nop", 0xdd, 0xdd, 0xdd, 0xdd);
    CHECK("nop", 0xdd, 0xfd, 0xdd, 0xfd);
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
            char output[DISASM_TEXT_SIZE];
            cursor = cases[i];
            remaining = sizeof cases[i];
            memset(output, 'X', sizeof output);
            uint8_t n = disasm(output, next_byte);
            assert(n && n < sizeof output && output[n] == '\0');
            assert(strlen(output) == n);
        }
    }
}

/* Capture a listing across a buffer refill and the 16-bit address wrap. */
static char listing[1024];
static size_t used;
static unsigned refills;
static uint16_t expected_start;

#undef fputs
int fputs(const char* s, FILE* stream)
{
    assert(stream == stdout);
    size_t n = strlen(s);
    assert(used + n < sizeof listing);
    memcpy(listing + used, s, n);
    used += n;
    listing[used] = '\0';
    return 0;
}

#undef putc
#undef putchar
int putc(int c, FILE* stream)
{
    assert(stream == stdout && used + 1 < sizeof listing);
    listing[used++] = (char)c;
    listing[used] = '\0';
    return c;
}

int putchar(int c)
{
    return putc(c, stdout);
}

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

void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    static const uint8_t program[] = {
        0xdd, 0xcb, 0xff, 0x06,
        [0xfffb - 0xffee] = 0xfd, 0xcb, 0x80, 0xbc,
        0xdd, 0xfd, 0xdd, 0xed, 0x43, 0xff, 0xaf
    };
    assert(len == 4 && addr == (uint16_t)(expected_start + 4 * refills));
    refills++;
    uint8_t* dest = buf;
    while (len--) {
        uint16_t i = addr++ - 0xffee;
        *dest++ = i < sizeof program ? program[i] : 0;
    }
}

static void check_listing(void)
{
    expected_start = 0xffe0;
    disasm_mem(0xffe0, 0xffff);
    assert(refills == 10);
    assert(strstr(listing, "0ffe0 00          .    nop\n") == listing);
    assert(strstr(listing, "0ffee dd cb ff 06 .... rlc (ix-1)\n0fff2 00"));
    const char* tail = strstr(listing, "0fffb ");
    assert(tail && !strcmp(tail,
        "0fffb fd cb 80 bc .... ld h, res 7, (iy-128)\n"
        "0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"));

    /* The seven-byte instruction spans FFFFh through 0005h. Include
     * the next instruction in the range and check its displayed address. */
    used = refills = 0;
    expected_start = 0xffe0;
    disasm_mem(0xffe0, 0x10006);
    assert(refills == 10);
    tail = strstr(listing, "0ffff ");
    assert(tail && !strcmp(tail,
        "0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"
        "10006 00          .    nop\n"));

    /* The same instruction can cross the 32-bit listing limit. Finish
     * printing it without starting another instruction at address 6. */
    used = refills = 0;
    expected_start = 0xffe0;
    disasm_mem(0xffffffe0, UINT32_MAX);
    assert(refills == 10);
    tail = strstr(listing, "ffffffff ");
    assert(tail && !strcmp(tail,
        "ffffffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"));

    /* Disassembly uses a fixed four-byte refill window: 1-4 byte instructions
     * take one read, while 5-7 byte repeated-prefix sequences refill mid-op. */
    used = refills = 0;
    expected_start = 0xffe0;
    disasm_mem(0xffe0, 0xffe0);
    assert(refills == 1 && !strcmp(listing, "0ffe0 00          .    nop\n"));

    used = refills = 0;
    expected_start = 0xffff;
    disasm_mem(0xffff, 0xffff);
    assert(refills == 2 && !strcmp(listing,
        "0ffff dd fd dd ed 43 ff af ....C.. ld (0afffh), bc\n"));

    used = refills = 0;
    expected_start = 0xfffc;
    disasm_mem(0xfffc, 0xfffc);
    assert(refills == 1 && !strcmp(listing, "0fffc cb 80       ..   res 0, b\n"));

    used = refills = 0;
    expected_start = 0x10fc;
    disasm_mem(0x10fc, 0x10fc);
    assert(refills == 1 && !strcmp(listing, "010fc 00          .    nop\n"));

    used = refills = 0;
    disasm_mem(1, 0);
    assert(!used && !refills);
}

int main(void)
{
    check_conditions();
    check_base_and_cb_opcodes();
    check_register_pairs();
    check_symmetric_loads();
    check_ed_opcodes();
    check_immediates();
    check_displacements();
    check_indexed();
    check_bounds();
    check_listing();
    return 0;
}
