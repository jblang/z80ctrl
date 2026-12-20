/** @file
 * @ingroup guest
 * @brief RTC clock services for ZSDOS and CP/M 3.
 */
#include <stddef.h>
#include <string.h>

#include "emulation_config.h"
#include "cpmclock.h"
#include "rtc.h"
#include "harvard.h"

/* ZSDOS uses the same six calendar bytes as the RTC. It omits weekday. */
_Static_assert(offsetof(rtc_time_t, weekday) == sizeof(zsdos_clock_t), "clock prefix");

#if FEAT_RTC
/** @brief Calculate the one-based CP/M day number for a validated RTC date.
 * @param time A date in the RTC's 2000–2099 range.
 * @return Day number since the CP/M epoch.
 */
static uint16_t rtc_days(const rtc_time_t* time)
{
    /* The RTC has already been validated and covers 2000–2099. CP/M day
     * one is 1978-01-01, so 2000-01-01 is day 8036. */
    static const uint16_t month_start[] PROGMEM = {
        0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
    };
    uint8_t year = rtc_to_decimal(time->year);
    uint8_t month = rtc_to_decimal(time->month);
    return 8035u + year * 365u + (year + 3u) / 4u + pgm_read_word(&month_start[month - 1])
        + rtc_to_decimal(time->day) + ((year % 4u == 0) && month > 2);
}
#endif

bool cpm_get_clock(zsdos_clock_t* out)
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

bool cpm_set_clock(const zsdos_clock_t* in)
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

bool cpm3_get_clock(uint8_t out[5])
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
