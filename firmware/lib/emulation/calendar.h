/** @file
 * @ingroup guest
 * @brief RTC clock services for ZSDOS and CP/M 3.
 */
#ifndef EMULATION_CALENDAR_H
/** @brief Include guard for guest clock services. */
#define EMULATION_CALENDAR_H

#include <stdbool.h>
#include <stdint.h>

#include "emulation_config.h"

/** @brief Read the clock within the ZSDOS date window.
 * @param[out] out Six packed BCD bytes in ZSDOS order (year, month, day, hour, minute, second).
 * @return True when available. The output stays unchanged on failure.
 */
bool calendar_get_zsdos(uint8_t out[6]);

/** @brief Set the RTC within both its own and the ZSDOS date windows.
 * @param[in] in Six packed BCD bytes from the guest.
 * @return True if a valid clock value was written.
 */
bool calendar_set_zsdos(const uint8_t in[6]);

/** @brief Read the RTC as a CP/M day count, BCD hours, minutes and seconds.
 * @param[out] out Five bytes in CP/M 3 server clock order.
 * @return True when available. The output stays unchanged on failure.
 */
bool calendar_get_cpm3(uint8_t out[5]);

/** @brief Set the board RTC from a CP/M 3 clock record.
 * @param[in] in Little-endian day number followed by BCD hours, minutes and seconds.
 * @return True if the date fits 2000–2099 and the time is valid.
 */
bool calendar_set_cpm3(const uint8_t in[5]);

#endif
