#include <assert.h>
#include <string.h>
#include "simh/internal.h"
#include "rtc.h"

static rtc_time_t clock = {0x24, 2, 0x29, 0x23, 0x59, 0x59, 5};
void rtc_get(rtc_time_t* out) { *out = clock; }
void rtc_set(const rtc_time_t* in) { (void)in; assert(0); }

int main(void)
{
    uint8_t out[6];
    assert(clock_get(false, out) && !memcmp(out, &clock, 6));
    uint8_t cpm3[5];
    assert(clock_get(true, cpm3));
    assert((cpm3[0] | cpm3[1] << 8) == 16861);
    const uint8_t old[] = {0x78, 1, 1, 0, 0, 0};
    assert(clock_set(false, old));
    assert(clock_get(false, out) && !memcmp(out, old, 6));
    assert(clock_get(true, out) && !memcmp(out, cpm3, 5));
    const uint8_t midnight[] = {1, 0, 0x23, 0x59, 0x59};
    assert(clock_set(true, midnight));
    assert(clock_get(true, out) && !memcmp(out, midnight, 5));
    clock = (rtc_time_t){0x24, 3, 1, 0, 0, 0, 6};
    assert(clock_get(false, out) && !memcmp(out, "\x78\x01\x01\x00\x00\x01", 6));
    assert(clock_get(true, out) && !memcmp(out, "\x02\x00\x00\x00\x00", 5));
    assert(!clock_set(false, (uint8_t[]){0x23, 2, 0x29, 0, 0, 0}));
    assert(!clock_set(true, (uint8_t[]){0, 0, 0, 0, 0}));
    clock_reset();
    assert(clock_get(false, out) && !memcmp(out, &clock, 6));
    const uint8_t leap_1980[] = {0x80, 2, 0x29, 0, 0, 0};
    const uint8_t leap_2000[] = {0, 2, 0x29, 0, 0, 0};
    const uint8_t last[] = {0x77, 0x12, 0x31, 0x23, 0x59, 0x59};
    assert(clock_set(false, leap_1980));
    assert(clock_get(false, out) && !memcmp(out, leap_1980, 6));
    assert(clock_set(false, leap_2000));
    assert(clock_get(false, out) && !memcmp(out, leap_2000, 6));
    assert(clock_set(false, last));
    assert(clock_get(false, out) && !memcmp(out, last, 6));
    clock.second = 1;
    assert(!clock_get(false, out)); // ZSDOS date would roll into 2078.
    clock.month = 0;
    assert(!clock_get(false, out));
    assert(!clock_set(true, midnight));
    return 0;
}
