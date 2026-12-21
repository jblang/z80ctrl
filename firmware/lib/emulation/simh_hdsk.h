/** @file
 * @ingroup guest
 * @brief Optional SIMH hard disk controller on FDh.
 */
#pragma once
#include <stdint.h>
#include "emulation_config.h"

#if FEAT_SIMH_HDSK
#define SIMH_HDSK_PORT 0xfd

/** Read a DPB byte or complete the pending disk operation and return status. */
uint8_t simh_hdsk_read(void);
/** Accept a command or parameter. The final transfer byte schedules DMA. */
void simh_hdsk_write(uint8_t data);
/** Discard incomplete commands and staged writes. */
void simh_hdsk_reset(void);
/** Invalidate a transfer when its monitor image slot closes. */
void simh_hdsk_closed(uint8_t slot);
#endif
