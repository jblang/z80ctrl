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
#ifndef AVR_TIMER_H
#define AVR_TIMER_H

#include <stdint.h>

typedef void (*timer_callback_t)(void);

/* Returns zero for an unrepresentable frequency or null callback, without
 * modifying the active timer. Preserves the global interrupt-enable state. */
uint8_t timer_callback_start(uint32_t hz, timer_callback_t callback);

/* Period and high time are peripheral clock ticks. Valid periods are 2..256
 * and high times 1..period-1. Returns zero without changing the current PWM
 * for an invalid waveform. */
uint8_t timer_pwm_start_ticks(uint16_t period_ticks, uint16_t high_ticks);
void timer_pwm_stop(void);

/* Compatibility with the former Timer2 register-value arguments. */
void timer_pwm_start(uint8_t oca, uint8_t ocb);

#endif
