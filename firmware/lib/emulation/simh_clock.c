/** @file
 * @ingroup guest
 * @brief Independent SIMH session clocks derived from the board RTC.
 */
#include "simh_clock.h"

#if FEAT_SIMH
#include <string.h>
#include "cpmclock.h"
#include "rtc.h"
#include "harvard.h"

/* Separate day and second offsets cover the full 16-bit CP/M day range
 * without overflowing a 32-bit epoch in seconds. */
typedef struct {
    int32_t days;
    int32_t seconds;
} clock_offset_t;
static clock_offset_t offsets[2];

#if FEAT_RTC
static uint8_t month_length(uint16_t year, uint8_t month)
{
    static const uint8_t lengths[] PROGMEM = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return pgm_read_byte(lengths + month - 1) + (month == 2 && (year & 3) == 0);
}

static uint16_t zsdos_days(const rtc_time_t* time)
{
    uint8_t y = rtc_to_decimal(time->year);
    uint16_t year = y >= 78 ? 1900 + y : 2000 + y;
    uint16_t days = 1;
    for (uint16_t n = 1978; n < year; n++)
        days += 365 + ((n & 3) == 0);
    uint8_t month = rtc_to_decimal(time->month);
    for (uint8_t n = 1; n < month; n++)
        days += month_length(year, n);
    return days + rtc_to_decimal(time->day) - 1;
}

static bool zsdos_date(uint16_t days, uint8_t* out)
{
    uint16_t year = 1978;
    while (days > 365 + ((year & 3) == 0)) {
        days -= 365 + ((year & 3) == 0);
        if (++year == 2078)
            return false;
    }
    uint8_t month = 1;
    while (days > month_length(year, month)) {
        days -= month_length(year, month);
        month++;
    }
    out[0] = rtc_from_decimal(year % 100);
    out[1] = rtc_from_decimal(month);
    out[2] = rtc_from_decimal(days);
    return true;
}

static uint32_t seconds_of_day(const uint8_t* time)
{
    return rtc_to_decimal(time[0]) * 3600UL + rtc_to_decimal(time[1]) * 60UL +
        rtc_to_decimal(time[2]);
}

static void time_of_day(uint32_t seconds, uint8_t* out)
{
    out[0] = rtc_from_decimal(seconds / 3600);
    seconds %= 3600;
    out[1] = rtc_from_decimal(seconds / 60);
    out[2] = rtc_from_decimal(seconds % 60);
}

static uint16_t days_from_bytes(const uint8_t* clock)
{
    return clock[0] | ((uint16_t)clock[1] << 8);
}
#endif

bool simh_clock_get(bool cpm3, uint8_t* out)
{
#if FEAT_RTC
    uint8_t clock[5];
    if (!cpm3_get_clock(clock))
        return false;
    int32_t days = (int32_t)days_from_bytes(clock) + offsets[cpm3].days;
    int32_t seconds = (int32_t)seconds_of_day(clock + 2) + offsets[cpm3].seconds;
    if (seconds < 0) {
        seconds += 86400;
        days--;
    } else if (seconds >= 86400) {
        seconds -= 86400;
        days++;
    }
    if (days < 1 || days > UINT16_MAX)
        return false;
    if (cpm3) {
        out[0] = (uint8_t)days;
        out[1] = (uint16_t)days >> 8;
    } else if (!zsdos_date((uint16_t)days, out)) {
        return false;
    }
    time_of_day((uint32_t)seconds, out + (cpm3 ? 2 : 3));
    return true;
#else
    (void)cpm3;
    (void)out;
    return false;
#endif
}

bool simh_clock_set(bool cpm3, const uint8_t* in)
{
#if FEAT_RTC
    uint8_t clock[5];
    if (!cpm3_get_clock(clock))
        return false;
    rtc_time_t time = {0, 1, 1, 0, 0, 0, 1};
    uint16_t days;
    if (cpm3) {
        days = days_from_bytes(in);
        memcpy(&time.hour, in + 2, 3);
        if (!days || !rtc_valid_time(&time))
            return false;
    } else {
        memcpy(&time, in, 6);
        if (!rtc_valid_time(&time))
            return false;
        days = zsdos_days(&time);
    }
    offsets[cpm3].days = (int32_t)days - days_from_bytes(clock);
    offsets[cpm3].seconds = (int32_t)seconds_of_day(&time.hour) -
        (int32_t)seconds_of_day(clock + 2);
    return true;
#else
    (void)cpm3;
    (void)in;
    return false;
#endif
}

void simh_clock_reset(void)
{
    memset(offsets, 0, sizeof offsets);
}
#endif
