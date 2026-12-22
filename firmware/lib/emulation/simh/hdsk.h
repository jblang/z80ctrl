/** @file
 * @ingroup guest
 * @brief Optional SIMH hard disk controller on FDh.
 */
#pragma once
#include <stdint.h>
#include "emulation_config.h"

/** @brief Maximum HDSK capacity in 512-byte blocks. */
#define SIMH_HDSK_MAX_BLOCKS (8192UL * 256)

#if FEAT_SIMH_HDSK
/** @brief HDSK commands, parameters and replies. */
#define SIMH_HDSK_PORT 0xfd

/** @brief Read the disk parameter block or complete a pending transfer.
 * @return Next parameter byte or controller status.
 */
uint8_t simh_hdsk_read(void);
/** @brief Accept a command or parameter. The final transfer byte schedules DMA.
 * @param data Byte written to the controller port.
 */
void simh_hdsk_write(uint8_t data);
/** @brief Discard incomplete commands and staged writes. */
void simh_hdsk_reset(void);
/** @brief Invalidate a transfer when its monitor image slot closes.
 * @param slot Zero-based image unit that was closed.
 */
void simh_hdsk_closed(uint8_t slot);
#endif
