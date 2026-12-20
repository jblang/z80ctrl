#include <assert.h>
#include <string.h>

#include "emulation_config.h"
#include "cpmclock.h"
#include "rtc.h"

#if FEAT_RTC
static rtc_time_t mock_clock;
static unsigned clock_reads, clock_writes;

void rtc_get(rtc_time_t* time)
{
    ++clock_reads;
    *time = mock_clock;
}

void rtc_set(const rtc_time_t* time)
{
    ++clock_writes;
    mock_clock = *time;
}
#endif

static void test_clock(void)
{
    const zsdos_clock_t leap = { 0x24, 0x02, 0x29, 0x12, 0x34, 0x56 };
    zsdos_clock_t out = leap;
    uint8_t cpm3[5] = { 0x55, 0x55, 0x55, 0x55, 0x55 };

    assert(!cpm_get_clock(&out));
    assert(memcmp(&out, &leap, sizeof out) == 0);
    assert(!cpm3_get_clock(cpm3));
    assert(memcmp(cpm3, "\x55\x55\x55\x55\x55", sizeof cpm3) == 0);
#if FEAT_RTC
    unsigned prior_reads = clock_reads;
    assert(cpm_set_clock(&leap));
    assert(clock_writes == 1 && clock_reads == prior_reads);
    assert(mock_clock.weekday == 5 && mock_clock.day == 0x29 && mock_clock.second == 0x56);
    memset(&out, 0, sizeof out);
    assert(cpm_get_clock(&out));
    assert(memcmp(&out, &leap, sizeof out) == 0);

    assert(cpm3_get_clock(cpm3));
    assert((cpm3[0] | cpm3[1] << 8) == 16861); /* 2024-02-29 */
    assert(cpm3[2] == 0x12 && cpm3[3] == 0x34 && cpm3[4] == 0x56);

    mock_clock.minute = 0x1a;
    assert(!cpm_get_clock(&out) && !cpm3_get_clock(cpm3));
    assert(memcmp(&out, &leap, sizeof out) == 0);
    mock_clock.minute = 0x34;
    mock_clock.year = 0x23;
    assert(!cpm_get_clock(&out));
    mock_clock.day = 0x28;
    mock_clock.year = 0x77;
    assert(cpm_get_clock(&out) && out.year == 0x77);
    mock_clock.year = 0x78;
    assert(!cpm_get_clock(&out) && out.year == 0x77);
    assert(cpm3_get_clock(cpm3));

    zsdos_clock_t invalid = leap;
    invalid.year = 0x78;
    assert(!cpm_set_clock(&invalid));
    invalid.year = 0x23;
    assert(!cpm_set_clock(&invalid));
    invalid = leap;
    invalid.second = 0x1a;
    assert(!cpm_set_clock(&invalid));
    assert(clock_writes == 1);

    mock_clock = (rtc_time_t){ .month = 1, .day = 1 };
    assert(cpm3_get_clock(cpm3) && (cpm3[0] | cpm3[1] << 8) == 8036);
    mock_clock.month = 3;
    assert(cpm3_get_clock(cpm3) && (cpm3[0] | cpm3[1] << 8) == 8096);
    mock_clock = (rtc_time_t){ .year = 0x99, .month = 0x12, .day = 0x31 };
    assert(cpm3_get_clock(cpm3) && (cpm3[0] | cpm3[1] << 8) == 44560);
#else
    assert(!cpm_set_clock(&leap));
#endif
}

int main(void)
{
    test_clock();
    return 0;
}
