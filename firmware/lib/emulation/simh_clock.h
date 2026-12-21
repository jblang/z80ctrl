/** @file
 * @ingroup guest
 * @brief Independent SIMH session clocks derived from the board RTC.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

#if FEAT_SIMH
/** @brief Read a ZSDOS (six bytes) or CP/M 3 (five bytes) clock snapshot. */
bool simh_clock_get(bool cpm3, uint8_t* out);
/** @brief Apply a validated guest clock value as a session offset. */
bool simh_clock_set(bool cpm3, const uint8_t* in);
/** @brief Discard session offsets without writing the board RTC. */
void simh_clock_reset(void);
#endif
