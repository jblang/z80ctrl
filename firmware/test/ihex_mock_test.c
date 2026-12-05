#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ihex.h"
#include "memory.h"

static uint8_t ram[0x10000];
static unsigned writes;

void mem_read_banked(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof ram);
    memcpy(buf, ram + addr, len);
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof ram);
    memcpy(ram + addr, buf, len);
    writes++;
}

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

static ihex_res load(const char* content, size_t len)
{
    memset(ram, 0xa5, sizeof ram);
    writes = 0;
    FILE* stream = tmpfile();
    assert(stream != NULL);
    assert(fwrite(content, 1, len, stream) == len);
    rewind(stream);
    ihex_res result = load_ihex(stream);
    assert(fclose(stream) == 0);
    return result;
}

static void check_max_record(void)
{
    char hex[524];
    size_t used = snprintf(hex, sizeof hex, ":FFff0100");
    uint8_t sum = (uint8_t)(0xff + 0xff + 1);
    for (unsigned i = 0; i < 255; i++) {
        used += snprintf(hex + used, sizeof hex - used, "%02x", i);
        sum += i;
    }
    used += snprintf(hex + used, sizeof hex - used, "%02X\r\n", (unsigned)(uint8_t)-sum);
    assert(used == sizeof hex - 1);
    ihex_res result = load(hex, used);
    assert(result.errors == 0 && writes == 1 && result.total == 255);
    assert(result.min == 0xff01 && result.max == 0xffff && ram[0xff00] == 0xa5);
    for (unsigned i = 0; i < 255; i++)
        assert(ram[0xff01 + i] == i);
}

static void check_invalid_records(void)
{
    const char* invalid[] = {
        ":0101000001FE\n",    // Wrong checksum.
        ":0401000000FFA5\n",  // Missing data bytes and checksum.
        ":0101000001F\r\n",  // Incomplete checksum.
        ":01010000G1FD\n",    // Non-hexadecimal data.
        ":0101000001FX\n",    // Non-hexadecimal checksum.
        ":0G01000001FD\n",    // Non-hexadecimal length.
        ":010100000\r1FD\n", // Embedded carriage return.
        ":0101000001FD \n",   // Extra character after checksum.
        ":0101000001FD00\n",  // Extra digits after checksum.
        ":02FFFF00ABCD88\n",  // Record exceeds this loader's 16-bit address range.
        ":020000040001F9\n",  // Unsupported extended linear address.
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        ihex_res result = load(invalid[i], strlen(invalid[i]));
        assert(result.errors == 1 && writes == 0 && result.total == 0);
    }

    const char embedded_nul[] = ":0101000001FD\0extra\n";
    assert(load(embedded_nul, sizeof embedded_nul - 1).errors == 1 && writes == 0);

    const char records[] = ":0101000001FD\n:0101010002FB\n";
    char overlong[523 + sizeof records];
    memset(overlong, '0', 523);
    memcpy(overlong + 523, records, sizeof records);
    ihex_res result = load(overlong, sizeof overlong - 1);
    assert(result.errors == 1 && writes == 1 && result.total == 1);
    assert(ram[0x100] == 0xa5 && ram[0x101] == 2);
}

static void check_end_of_file(void)
{
    const char records[] =
        ":01000001AA54\n"   // EOF with data.
        ":00010001FE\n"     // EOF with a nonzero address.
        ":00000100FF\n"     // Empty data record.
        ":0101000001fd\n"   // Valid LF-terminated record.
        ":00000001FF\r\n"  // Valid EOF.
        ":0101010002FB\n";
    ihex_res result = load(records, sizeof records - 1);
    assert(result.errors == 2 && writes == 1 && result.total == 1);
    assert(result.min == 0x100 && result.max == 0x100 && ram[0x100] == 1 && ram[0x101] == 0xa5);
    const char no_line_ending[] = ":0101000001FD";
    assert(load(no_line_ending, sizeof no_line_ending - 1).errors == 0 && writes == 1);
}

static void check_save_ihex(void)
{
    static const uint8_t data[] = { 0x12, 0xab, 0xcd };
    memcpy(ram + 0x1234, data, sizeof data);
    FILE* stream = tmpfile();
    assert(stream != NULL);
    assert(save_ihex(0x1234, 0x1236, stream) == 0);
    rewind(stream);
    char out[64] = { 0 };
    size_t n = fread(out, 1, sizeof out - 1, stream);
    assert(fclose(stream) == 0);
    assert(n == strlen(":0312340012ABCD2D\n:00000001FF\n"));
    assert(strcmp(out, ":0312340012ABCD2D\n:00000001FF\n") == 0);
}

int main(void)
{
    check_max_record();
    check_invalid_records();
    check_end_of_file();
    check_save_ihex();
    return 0;
}
