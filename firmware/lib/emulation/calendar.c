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
/** @brief CP/M day numbers that fit the board RTC. */
enum {
    RTC_FIRST_DAY = 8036, /**< January 1, 2000. */
    RTC_LAST_DAY = 44560 /**< December 31, 2099. */
};

/** @brief Days in a month within the RTC century.
 * @param year Binary year since 2000.
 * @param month Binary month (1–12).
 * @return Days including February 29 in leap years.
 */
static uint8_t month_length(uint8_t year, uint8_t month)
{
    static const uint8_t lengths[] PROGMEM = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return pgm_read_byte(lengths + month - 1) + (month == 2 && (year & 3) == 0);
}

/** @brief Convert the validated board RTC date to a CP/M day number.
 * @param time RTC calendar in the 2000–2099 range.
 * @return One-based CP/M day number.
 */
static uint16_t rtc_days(const rtc_time_t* time)
{
    uint8_t year = rtc_to_decimal(time->year);
    uint8_t month = rtc_to_decimal(time->month);
    /* The first year of each four-year cycle is a leap year. */
    uint16_t days = RTC_FIRST_DAY - 1 + year * 365u + (year + 3u) / 4u;
    for (uint8_t m = 1; m < month; m++)
        days += month_length(year, m);
    return days + rtc_to_decimal(time->day);
}

/** @brief Supply the weekday omitted by both guest formats and write the RTC.
 * @param time Validated BCD calendar fields.
 * @param days One-based CP/M day number. Day one was Sunday.
 */
static void set_rtc(rtc_time_t* time, uint16_t days)
{
    time->weekday = (days - 1) % 7 + 1;
    rtc_set(time);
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
    set_rtc(&time, rtc_days(&time));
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

bool calendar_set_cpm3(const uint8_t in[5])
{
#if FEAT_RTC
    uint16_t days = in[0] | ((uint16_t)in[1] << 8);
    if (days < RTC_FIRST_DAY || days > RTC_LAST_DAY)
        return false;

    uint16_t day = days - RTC_FIRST_DAY;
    uint8_t year = 0;
    while (day >= 365 + ((year & 3) == 0)) {
        day -= 365 + ((year & 3) == 0);
        year++;
    }
    uint8_t month = 1;
    while (day >= month_length(year, month)) {
        day -= month_length(year, month);
        month++;
    }
    rtc_time_t time = {
        .year = rtc_from_decimal(year),
        .month = rtc_from_decimal(month),
        .day = rtc_from_decimal(day + 1),
        .hour = in[2], .minute = in[3], .second = in[4],
    };
    if (!rtc_valid_time(&time))
        return false;
    set_rtc(&time, days);
    return true;
#else
    (void)in;
    return false;
#endif
}
