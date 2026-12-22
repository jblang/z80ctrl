#include <assert.h>
#include <string.h>

#include "calendar.h"
#include "memory.h"
#include "rtc.h"
#include "simh/internal.h"

static rtc_time_t clock;
static unsigned writes, reads, diagnostics;
static uint8_t ram[65536];
mem_type_t mem_type = MEM_64K;

void rtc_get(rtc_time_t* out) { *out = clock; }
void rtc_set(const rtc_time_t* in) { clock = *in; writes++; }

int printf_P(const char* format, ...)
{
    (void)format;
    diagnostics++;
    return 0;
}

void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    assert((uint32_t)addr + len <= sizeof ram);
    memcpy(buf, ram + addr, len);
    reads++;
}

int main(void)
{
    uint8_t out[6];
    assert(!clock_get(false, out) && !clock_get(true, out));

    /* The ZSDOS setter can initialize an invalid RTC on leap day. */
    memcpy(ram + 0xfffa, "\x24\x02\x29\x23\x59\x58", 6);
    clock_set(false, 0xfffa);
    assert(writes == 1 && clock.weekday == 5);
    assert(clock_get(false, out) && !memcmp(out, ram + 0xfffa, 6));
    assert(clock_get(true, out) && !memcmp(out, "\xdd\x41\x23\x59\x58", 5));

    /* A CP/M 3 write changes the same clock seen by standalone BDOS. */
    memcpy(ram + 0xfffb, "\x64\x1f\x01\x02\x03", 5);
    clock_set(true, 0xfffb);
    assert(writes == 2 && clock.weekday == 7);
    zsdos_clock_t bdos;
    assert(calendar_get_zsdos(&bdos) && !memcmp(&bdos, "\x00\x01\x01\x01\x02\x03", 6));
    assert(clock_get(false, out) && !memcmp(out, &bdos, 6));
    assert(clock_get(true, out) && !memcmp(out, ram + 0xfffb, 5));

    clock_set(false, 0xfffb);
    clock_set(true, 0xfffc);
    mem_type = MEM_NONE;
    clock_set(false, 0x100);
    assert(reads == 2 && writes == 2 && !diagnostics);
    mem_type = MEM_64K;
    memcpy(ram, "\x78\x01\x01\x00\x00\x00", 6);
    clock_set(false, 0);
    memset(ram, 0, 5);
    clock_set(true, 0);
    assert(diagnostics == 2 && writes == 2 && clock_get(false, out) && !memcmp(out, &bdos, 6));

    bdos.year = 0x77;
    assert(calendar_set_zsdos(&bdos));
    assert(clock_get(false, out) && !memcmp(out, &bdos, 6));
    return 0;
}
