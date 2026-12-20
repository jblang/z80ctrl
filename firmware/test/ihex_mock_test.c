#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ihex.h"
#include "memory.h"
#include "console_mock.h"
#include "term.h"

uint32_t base_addr;
mem_type_t mem_type = MEM_512K_RAM;
static uint8_t ram[0x80000];
static unsigned writes;

void mem_read_banked(uint32_t addr, void* buf, uint32_t len)
{
    addr += base_addr;
    assert(addr + len <= sizeof ram);
    memcpy(buf, ram + addr, len);
}

void mem_write_banked(uint32_t addr, const void* buf, uint32_t len)
{
    addr += base_addr;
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
    ihex_res result;
    load_ihex(stream, &result);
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

    /* On the console discard the full oversized line and resume at the next one. */
    writes = 0;
    char paste[sizeof hex + sizeof ":0101000001FD\r\n:00000001FF\n"];
    strcpy(paste, hex);
    strcat(paste, ":0101000001FD\r\n:00000001FF\n");
    console = paste;
    load_ihex(stdin, &result);
    assert(result.errors == 1 && writes == 1 && result.total == 1 && !*console);
    assert(ram[0x100] == 1);

    char exact[96] = ":22000000";
    memset(exact + 9, '0', 68);
    strcpy(exact + 77, "DEX\r\r");
    console = exact;
    writes = 0;
    load_ihex(stdin, &result);
    assert(result.errors == 1 && !writes && !result.total);
    strcpy(exact + 79, "\r\r");
    console = exact;
    load_ihex(stdin, &result);
    assert(!result.errors && writes == 1 && result.total == 34);

    /* A discarded bank change must not direct the next record to the old bank. */
    char bad_base[100] = ":020000040001F9";
    memset(bad_base + 15, '0', 65);
    strcpy(bad_base + 80, "\r:0101000001FD\r\r");
    console = bad_base;
    writes = 0;
    load_ihex(stdin, &result);
    assert(result.errors == 2 && !writes && !result.total);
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
        ":020000040008F2\n",  // Above the classic mapper's 512 KiB.
        ":0200000280007C\n",
        ":02000004FFFFFC\n",
        ":020001020001FA\n",  // Nonzero record address.
        ":020001040001F8\n",
        ":0100000201FC\n",    // Wrong payload size.
        ":0100000401FA\n",
        ":0400010300000000F8\n", // Start records require address zero.
        ":0400010500000000F6\n",
        ":020000030001FA\n",  // Start records require four payload bytes.
        ":020000050001F8\n",
        ":040000032000123492\n", // Bad start record checksum.
        ":00000006FA\n",      // Unknown record type.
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

static void check_address_records(void)
{
    const char records[] =
        ":0101000001FD\n"      // Use the incoming base first.
        ":020000040007F3\n"
        ":0400000500021234AF\n" // Ignore the start address and keep the bank.
        ":01FFFF0012EF\n"      // Last physical byte.
        ":020000021234B6\n"    // Segment 1234h starts at 12340h.
        ":040000032000123493\n"
        ":0300100012ABCD63\n"
        ":020000040000FA\n"
        ":0101010002FB\n"
        ":00000001FF\n";
    base_addr = 0x30000;
    ihex_res result = load(records, sizeof records - 1);
    assert(base_addr == 0x30000 && !result.errors && writes == 4 && result.total == 6);
    assert(result.min == 0x101 && result.max == 0x7ffff);
    assert(ram[0x30100] == 1 && ram[0x7ffff] == 0x12 && ram[0x101] == 2);
    assert(!memcmp(ram + 0x12350, "\x12\xab\xcd", 3));

    const char invalid[] =
        ":020000040001F8\n"    // Bad checksum. Suppress writes at the stale base.
        ":0400000500021234AF\n" // A start address cannot unblock writes.
        ":0101000001FD\n"
        ":020000027FFF7E\n"
        ":02000F001234A9\n"    // Would wrap at the hardware limit.
        ":01000F0012DE";       // Physical EOF without an EOF record.
    result = load(invalid, sizeof invalid - 1);
    assert(base_addr == 0x30000 && result.errors == 3 && writes == 1);
    assert(result.total == 1 && result.min == 0x7ffff && result.max == 0x7ffff);
    assert(ram[0x30100] == 0xa5 && ram[0x7ffff] == 0x12);

    const char blocked[] = ":020000040008F2\n:0101000001FD\n:00000001FF\n";
    result = load(blocked, sizeof blocked - 1);
    assert(result.errors == 2 && !writes && !result.total && base_addr == 0x30000);

    /* A console load inside an interactive paste has its own restoration point. */
    ihex_remember_base();
    char segment[] = ":020000021234B6";
    load_ihex_line(segment);
    console = ":020000040002F8\r\n:0101000001FD\r\n\r";
    load_ihex(stdin, &result);
    assert(base_addr == 0x12340 && result.total == 1 && !result.errors && ram[0x20100] == 1);
    console = ":020000040001F9\r\003";
    load_ihex(stdin, &result);
    assert(base_addr == 0x12340 && !result.total && term_cancelled);
    term_cancelled = false;
    char eof[] = ":00000001FF";
    load_ihex_line(eof);
    assert(base_addr == 0x30000);
    base_addr = 0;
    ihex_remember_base();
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

    /* Include the full 64 KiB span and a short final record ending at FFFFh. */
    for (unsigned start = 0; start <= 1; start++) {
        for (unsigned i = 0; i < 65536; i++)
            ram[i] = (uint8_t)i;
        stream = tmpfile();
        assert(stream && save_ihex(start, 0xffff, stream) == 0);
        rewind(stream);
        memset(ram, 0xa5, 65536);
        ihex_res result;
        load_ihex(stream, &result);
        assert(fclose(stream) == 0);
        assert(!result.errors && result.total == 65536 - start);
        assert(result.min == start && result.max == 0xffff);
        for (unsigned i = start; i < 65536; i++)
            assert(ram[i] == (uint8_t)i);
    }
}

int main(void)
{
    check_max_record();
    check_invalid_records();
    check_address_records();
    check_end_of_file();
    check_save_ihex();
    return 0;
}
