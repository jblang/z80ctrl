#include <assert.h>
#include <string.h>

#include "emulation_config.h"
#include "calendar.h"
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

#if FEAT_RTC
/** @brief Check both formats against every day the RTC can represent. */
static void test_dates(void)
{
    static const unsigned lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint16_t days = 8036; /* Saturday, January 1, 2000. */
    unsigned weekday = 7;
    for (unsigned year = 0; year < 100; year++) {
        for (unsigned month = 1; month <= 12; month++) {
            unsigned last = lengths[month - 1] + (month == 2 && year % 4 == 0);
            for (unsigned day = 1; day <= last; day++, days++) {
                uint8_t record[5] = { (uint8_t)days, days >> 8, 0x23, 0x59, 0x58 };
                assert(calendar_set_cpm3(record));
                assert(rtc_to_decimal(mock_clock.year) == year);
                assert(rtc_to_decimal(mock_clock.month) == month);
                assert(rtc_to_decimal(mock_clock.day) == day);
                assert(mock_clock.weekday == weekday);
                weekday = weekday % 7 + 1;

                uint8_t out[5];
                assert(calendar_get_cpm3(out) && !memcmp(out, record, sizeof out));
                uint8_t zsdos[6];
                assert(calendar_get_zsdos(zsdos) == (year <= 77));
                if (year <= 77)
                    assert(!memcmp(zsdos, &mock_clock, sizeof zsdos));
            }
        }
    }
    assert(days == 44561);
}

/** @brief Reject unrepresentable dates and invalid packed BCD before writing. */
static void test_invalid_cpm3(void)
{
    unsigned before = clock_writes;
    const uint16_t invalid[] = { 0, 1, 8035, 44561, UINT16_MAX };
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        uint16_t day = invalid[i];
        assert(!calendar_set_cpm3((uint8_t[]){ (uint8_t)day, day >> 8, 0, 0, 0 }));
    }
    assert(!calendar_set_cpm3((uint8_t[]){ 0x64, 0x1f, 0x24, 0, 0 }));
    assert(!calendar_set_cpm3((uint8_t[]){ 0x64, 0x1f, 0, 0x1a, 0 }));
    assert(!calendar_set_cpm3((uint8_t[]){ 0x64, 0x1f, 0, 0, 0x60 }));
    assert(clock_writes == before);
}
#endif

/** @brief Check guest clock results with and without an RTC. */
static void test_clock(void)
{
    const uint8_t leap[6] = { 0x24, 0x02, 0x29, 0x12, 0x34, 0x56 };
    uint8_t out[6];
    memcpy(out, leap, sizeof out);
    uint8_t cpm3[5] = { 0x55, 0x55, 0x55, 0x55, 0x55 };

    assert(!calendar_get_zsdos(out));
    assert(memcmp(out, leap, sizeof out) == 0);
    assert(!calendar_get_cpm3(cpm3));
    assert(memcmp(cpm3, "\x55\x55\x55\x55\x55", sizeof cpm3) == 0);
#if FEAT_RTC
    unsigned prior_reads = clock_reads;
    assert(calendar_set_zsdos(leap));
    assert(clock_writes == 1 && clock_reads == prior_reads);
    assert(mock_clock.weekday == 5 && mock_clock.day == 0x29 && mock_clock.second == 0x56);
    memset(out, 0, sizeof out);
    assert(calendar_get_zsdos(out));
    assert(memcmp(out, leap, sizeof out) == 0);

    assert(calendar_get_cpm3(cpm3));
    assert((cpm3[0] | cpm3[1] << 8) == 16861); /* 2024-02-29 */
    assert(cpm3[2] == 0x12 && cpm3[3] == 0x34 && cpm3[4] == 0x56);

    mock_clock.minute = 0x1a;
    assert(!calendar_get_zsdos(out) && !calendar_get_cpm3(cpm3));
    assert(memcmp(out, leap, sizeof out) == 0);
    mock_clock.minute = 0x34;
    mock_clock.year = 0x23;
    assert(!calendar_get_zsdos(out));
    mock_clock.day = 0x28;
    mock_clock.year = 0x77;
    assert(calendar_get_zsdos(out) && out[0] == 0x77);
    mock_clock.year = 0x78;
    assert(!calendar_get_zsdos(out) && out[0] == 0x77);
    assert(calendar_get_cpm3(cpm3));

    uint8_t invalid[6];
    memcpy(invalid, leap, sizeof invalid);
    invalid[0] = 0x78;
    assert(!calendar_set_zsdos(invalid));
    invalid[0] = 0x23;
    assert(!calendar_set_zsdos(invalid));
    memcpy(invalid, leap, sizeof invalid);
    invalid[5] = 0x1a;
    assert(!calendar_set_zsdos(invalid));
    assert(clock_writes == 1);

    mock_clock = (rtc_time_t){ .month = 1, .day = 1 };
    assert(calendar_get_cpm3(cpm3) && (cpm3[0] | cpm3[1] << 8) == 8036);
    mock_clock.month = 3;
    assert(calendar_get_cpm3(cpm3) && (cpm3[0] | cpm3[1] << 8) == 8096);
    mock_clock = (rtc_time_t){ .year = 0x99, .month = 0x12, .day = 0x31 };
    assert(calendar_get_cpm3(cpm3) && (cpm3[0] | cpm3[1] << 8) == 44560);
#else
    assert(!calendar_set_zsdos(leap));
    assert(!calendar_set_cpm3((uint8_t[]){ 0x64, 0x1f, 0, 0, 0 }));
#endif
}

int main(void)
{
    test_clock();
#if FEAT_RTC
    test_dates();
    test_invalid_cpm3();
#endif
    return 0;
}
