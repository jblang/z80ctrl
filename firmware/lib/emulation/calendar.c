/** @file
 * @ingroup guest
 * @brief RTC clock services for ZSDOS and CP/M 3.
 */
#include <stddef.h>
#include <string.h>

#include "emulation_config.h"
#include "calendar.h"
#include "rtc.h"
#include "harvard.h"

/* ZSDOS uses the same six calendar bytes as the RTC. It omits weekday. */
_Static_assert(offsetof(rtc_time_t, weekday) == sizeof(zsdos_clock_t), "clock prefix");

#if FEAT_RTC
/** @brief Days in a month for a year in 1978–2099.
 * @param year Four-digit year.
 * @param month Binary month (1–12).
 * @return Days in the selected month.
 */
static uint8_t month_length(uint16_t year, uint8_t month)
{
    static const uint8_t lengths[] PROGMEM = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return pgm_read_byte(lengths + month - 1) + (month == 2 && (year & 3) == 0);
}

/** @brief Convert a validated date in 1978–2099 to a CP/M day number.
 * @param year Four-digit year.
 * @param month Binary month (1–12).
 * @param day Binary day of the month.
 * @return Days since 1978-01-01, starting at one.
 */
static uint16_t day_number(uint16_t year, uint8_t month, uint8_t day)
{
    /* CP/M day one is 1978-01-01, and 1980 is the first leap year. */
    uint16_t years = year - 1978;
    uint16_t days = years * 365u + (years + 1u) / 4u + day;
    for (uint8_t m = 1; m < month; m++)
        days += month_length(year, m);
    return days;
}

uint16_t calendar_decode_date(const uint8_t date[3])
{
    uint8_t y = rtc_to_decimal(date[0]);
    uint16_t year = y >= 78 ? 1900 + y : 2000 + y;
    return day_number(year, rtc_to_decimal(date[1]), rtc_to_decimal(date[2]));
}

bool calendar_encode_date(uint16_t days, uint8_t out[3])
{
    if (!days)
        return false;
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

/** @brief Convert the validated board RTC date to a CP/M day number.
 * @param time RTC calendar in the 2000–2099 range.
 * @return One-based CP/M day number.
 */
static uint16_t rtc_days(const rtc_time_t* time)
{
    return day_number(2000 + rtc_to_decimal(time->year),
                      rtc_to_decimal(time->month), rtc_to_decimal(time->day));
}
#endif

bool calendar_get_zsdos(zsdos_clock_t* out)
{
#if FEAT_RTC
    rtc_time_t time;
    rtc_get(&time);
    if (time.year > 0x77 || !rtc_valid_time(&time))
        return false;
    memcpy(out, &time, sizeof *out);
    return true;
#else
    (void)out;
    return false;
#endif
}

bool calendar_set_zsdos(const zsdos_clock_t* in)
{
#if FEAT_RTC
    rtc_time_t time;
    memcpy(&time, in, sizeof *in);
    if (time.year > 0x77 || !rtc_valid_time(&time))
        return false;
    /* CP/M day one was Sunday, weekday 1 on both chips. */
    time.weekday = (rtc_days(&time) - 1) % 7 + 1;
    rtc_set(&time);
    return true;
#else
    (void)in;
    return false;
#endif
}

bool calendar_get_cpm3(uint8_t out[5])
{
#if FEAT_RTC
    rtc_time_t time;
    rtc_get(&time);
    if (!rtc_valid_time(&time))
        return false;
    uint16_t days = rtc_days(&time);
    out[0] = (uint8_t)days;
    out[1] = days >> 8;
    memcpy(out + 2, &time.hour, 3);
    return true;
#else
    (void)out;
    return false;
#endif
}
