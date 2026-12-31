/** @file
 * @ingroup guest
 * @brief Optional SIMH hard disk controller on FDh.
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include "control.h"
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

#if FEAT_BLOCK_DISK
/** @brief Fill a five-byte disk record (little-endian block count and flags).
 * @param unit Physical disk unit (0–7, corresponding to slots A–H).
 * @param[out] record Five-byte destination buffer.
 */
void block_control_info(uint8_t unit, uint8_t record[5]);
/** @brief Execute a native CTRL/DATA raw 512-byte block transfer.
 * @param cmd Opcode 20h–27h (read) or 28h–2Fh (write) for units 0–7.
 * @param operands Four-byte little-endian LBA (bit 31 masked) followed by 16-bit DMA address.
 * @return HBIOS status: CTRL_ERR_NONE, CTRL_ERR_RANGE, CTRL_ERR_IO, or CTRL_ERR_READONLY.
 */
uint8_t block_control_execute(uint8_t cmd, const uint8_t *operands);
#else
/** @brief Stub returning an empty disk record when block disks are disabled.
 * @param unit Ignored disk unit.
 * @param[out] record Five-byte buffer cleared to zero.
 */
static inline void block_control_info(uint8_t unit, uint8_t record[5])
{
    (void)unit;
    memset(record, 0, 5);
}
/** @brief Stub returning CTRL_ERR_IO when block disks are disabled.
 * @param cmd Ignored opcode.
 * @param operands Ignored operands.
 * @return CTRL_ERR_IO.
 */
static inline uint8_t block_control_execute(uint8_t cmd, const uint8_t *operands)
{
    (void)cmd;
    (void)operands;
    return CTRL_ERR_IO;
}
#endif
