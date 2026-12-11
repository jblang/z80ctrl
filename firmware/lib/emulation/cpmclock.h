/** @file
 * @ingroup guest
 * @brief RTC clock services for ZSDOS and CP/M 3.
 */
#ifndef EMULATION_CPMCLOCK_H
/** @brief Include guard for guest clock services. */
#define EMULATION_CPMCLOCK_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Packed BCD calendar fields in the ZSDOS clock buffer. */
typedef struct {
    uint8_t year;   /**< Two-digit year. The RTC and ZSDOS overlap in 2000–2077. */
    uint8_t month;  /**< Calendar month (01h–12h). */
    uint8_t day;    /**< Day of the month (01h–31h). */
    uint8_t hour;   /**< Hour of the day (00h–23h). */
    uint8_t minute; /**< Minute (00h–59h). */
    uint8_t second; /**< Second (00h–59h). */
} zsdos_clock_t;

/** @brief Read the clock within the ZSDOS date window.
 * @param[out] out Six BCD bytes in ZSDOS order.
 * @return True when available. The output stays unchanged on failure.
 */
bool cpm_get_clock(zsdos_clock_t* out);

/** @brief Set the RTC within both its own and the ZSDOS date windows.
 * @param[in] in Six BCD bytes from the guest.
 * @return True if a valid clock value was written.
 */
bool cpm_set_clock(const zsdos_clock_t* in);

/** @brief Read the RTC as a CP/M day count, BCD hours, minutes and seconds.
 * @param[out] out Five bytes in CP/M 3 server clock order.
 * @return True when available. The output stays unchanged on failure.
 */
bool cpm3_get_clock(uint8_t out[5]);

#endif
