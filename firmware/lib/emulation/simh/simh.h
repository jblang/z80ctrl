/**
 * @file
 * @ingroup guest
 * @brief Optional AltairZ80 SIMH pseudo-device.
 */
#pragma once

#include <stdint.h>
#include "emulation_config.h"

#if FEAT_SIMH_PSEUDO
/** @brief SIMH pseudo-device commands, parameters and replies. */
#define SIMH_PORT 0xfe

/** @brief Read the next byte of the current FEh reply.
 * @return Next reply byte, or zero when no reply remains.
 */
uint8_t simh_read(void);
/** @brief Interpret a guest command or parameter.
 * @param data Byte written by the guest to FEh.
 */
void simh_write(uint8_t data);
/** @brief Mark hardware-clock execution so speed changes restart PWM. */
void simh_run_start(void);
/** @brief Prevent PWM restarts while completing outstanding hardware-clock I/O. */
void simh_run_drain(void);
/** @brief Leave hardware-clock execution while retaining the guest session. */
void simh_run_stop(void);
/** @brief Clear the parser and release SIMH session resources. */
void simh_end(void);
#endif
