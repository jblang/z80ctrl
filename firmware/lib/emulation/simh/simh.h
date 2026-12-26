/**
 * @file
 * @ingroup guest
 * @brief Optional AltairZ80 SIMH pseudo-device.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "emulation_config.h"

/** @brief Convert the active clock divider to a frequency in kHz.
 * @return Z80 clock frequency in whole kilohertz.
 */
uint16_t timing_speed(void);
/** @brief Apply the requested kilohertz and save the original divider for cleanup.
 * @param requested Desired frequency in kHz. Zero selects the default divider of two.
 * @param hardware_clock True if PWM must restart after the change.
 */
void timing_set_speed(uint16_t requested, bool hardware_clock);
/** @brief Apply the requested kilohertz using the active execution mode.
 * @param requested Desired frequency in kHz. Zero selects the default divider of two.
 */
void timing_set_speed_current(uint16_t requested);
/** @brief Mark hardware-clock execution so speed changes restart PWM. */
void timing_run_start(void);
/** @brief Prevent PWM restarts while completing outstanding hardware-clock I/O. */
void timing_run_drain(void);
/** @brief Leave hardware-clock execution while retaining the guest session. */
void timing_run_stop(void);
/** @brief Restore the monitor clock divider and clear the session stopwatch. */
void timing_end(void);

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
/** @brief Clear the parser and release SIMH session resources. */
void simh_end(void);
#endif
