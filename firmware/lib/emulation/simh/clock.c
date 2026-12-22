/** @file
 * @ingroup guest
 * @brief Independent SIMH session clocks derived from the board RTC.
 */
#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <string.h>
#include "calendar.h"
#include "rtc.h"

/** @brief Offset between a guest clock and the board RTC.
 * Separate day and second offsets cover the full 16-bit CP/M day range
 * without overflowing a 32-bit epoch in seconds. */
typedef struct {
    int32_t days; /**< Difference between the two CP/M day numbers. */
    int32_t seconds; /**< Difference between the two times of day in seconds. */
} clock_offset_t;
static clock_offset_t offsets[2]; /**< ZSDOS at index 0, CP/M 3 at index 1. */

#if FEAT_RTC
/** @brief Convert the time fields shared by both guest clocks.
 * @param time Validated BCD hour, minute and second.
 * @return Seconds since midnight.
 */
static uint32_t decode_time(const uint8_t* time)
{
    return rtc_to_decimal(time[0]) * 3600UL + rtc_to_decimal(time[1]) * 60UL +
        rtc_to_decimal(time[2]);
}

/** @brief Pack the time of day for a guest clock reply.
 * @param seconds Seconds since midnight, 0–86399.
 * @param[out] out BCD hour, minute and second.
 */
static void encode_time(uint32_t seconds, uint8_t* out)
{
    out[0] = rtc_from_decimal(seconds / 3600);
    seconds %= 3600;
    out[1] = rtc_from_decimal(seconds / 60);
    out[2] = rtc_from_decimal(seconds % 60);
}

/** @brief Read the little-endian date field of a CP/M 3 clock record.
 * @param clock Five-byte clock record.
 * @return Day number as supplied, including zero for an invalid date.
 */
static uint16_t read_day_count(const uint8_t* clock)
{
    return clock[0] | ((uint16_t)clock[1] << 8);
}
#endif

bool clock_get(bool cpm3, uint8_t* out)
{
#if FEAT_RTC
    uint8_t clock[5];
    if (!calendar_get_cpm3(clock))
        return false;
    int32_t days = (int32_t)read_day_count(clock) + offsets[cpm3].days;
    int32_t seconds = (int32_t)decode_time(clock + 2) + offsets[cpm3].seconds;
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
    } else if (!calendar_encode_date((uint16_t)days, out)) {
        return false;
    }
    encode_time((uint32_t)seconds, out + (cpm3 ? 2 : 3));
    return true;
#else
    (void)cpm3;
    (void)out;
    return false;
#endif
}

bool clock_set(bool cpm3, const uint8_t* in)
{
#if FEAT_RTC
    uint8_t clock[5];
    if (!calendar_get_cpm3(clock))
        return false;
    rtc_time_t time = {0, 1, 1, 0, 0, 0, 1};
    uint16_t days;
    if (cpm3) {
        days = read_day_count(in);
        memcpy(&time.hour, in + 2, 3);
        if (!days || !rtc_valid_time(&time))
            return false;
    } else {
        memcpy(&time, in, 6);
        if (!rtc_valid_time(&time))
            return false;
        days = calendar_decode_date(in);
    }
    offsets[cpm3].days = (int32_t)days - read_day_count(clock);
    offsets[cpm3].seconds = (int32_t)decode_time(&time.hour) -
        (int32_t)decode_time(clock + 2);
    return true;
#else
    (void)cpm3;
    (void)in;
    return false;
#endif
}

void clock_reset(void)
{
    memset(offsets, 0, sizeof offsets);
}
#endif
