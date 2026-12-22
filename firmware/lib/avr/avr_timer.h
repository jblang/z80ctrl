/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */
/** @file avr_timer.h
 * @ingroup peripherals
 * @brief Periodic callbacks and PWM clock generation.
 *
 * | Interface | Execution and ownership |
 * | --- | --- |
 * | Periodic callback | Runs in an ISR. Keep work bounded and defer blocking I/O |
 * | PWM clock | Drives the Z80 clock pin. Stop PWM before driving it in software |
 *
 * On AVR128DB64, TCB0 waveform output defaults to PA2. To select another
 * route, override AVR_TIMER_CLOCK_PORT, AVR_TIMER_CLOCK_PIN_bm and
 * AVR_TIMER_CLOCK_ROUTE together.
 */
#ifndef AVR_TIMER_H
/** @brief Include guard for the periodic timer and PWM interfaces. */
#define AVR_TIMER_H

#include <stdint.h>
#include "../emulation/emulation_config.h"

/** @brief Short periodic callback running in an AVR interrupt handler.
 * Keep the work bounded. Use ISR-safe operations and leave blocking work,
 * including UART output that needs the TX interrupt, to the main loop.
 */
typedef void (*timer_callback_t)(void);

/** Configure a periodic interrupt while preserving the global interrupt state.
 * @param hz Requested callback frequency in hertz.
 * @param callback Function called in interrupt context.
 * @return 1 on success, or 0 for a null callback or unrepresentable rate.
 * A rejected request leaves the active timer running as configured. Accepted
 * rates use the first supported prescaler within two percent of the request.
 */
uint8_t timer_callback_start(uint32_t hz, timer_callback_t callback);
#if FEAT_SIMH_PSEUDO
/** @brief Include the fractional tick and any pending timer interrupt.
 * @return Milliseconds since the nominal 100 Hz timer started, modulo 2^32.
 */
uint32_t timer_millis(void);
#endif

/** Start the clock waveform.
 * @param period_ticks Period in peripheral-clock ticks, from 2 through 256.
 * @param high_ticks Ticks high per period, from 1 through period_ticks minus 1.
 * @return 1 on success. Invalid timing returns 0 and preserves the current PWM.
 */
uint8_t timer_pwm_start_ticks(uint16_t period_ticks, uint16_t high_ticks);
/** @brief Stop the PWM and return the clock pin to GPIO control with its latch low.
 */
void timer_pwm_stop(void);

/** Configure PWM using legacy Timer2 register values.
 * @param oca Period in ticks minus one.
 * @param ocb High time in ticks minus one.
 * @see timer_pwm_start_ticks()
 */
void timer_pwm_start(uint8_t oca, uint8_t ocb);

#endif
