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

/**
 * @file avr_atomic.h Portable AVR critical-section helper
 */

#ifndef AVR_ATOMIC_H
#define AVR_ATOMIC_H

#ifdef __AVR__
#include <util/atomic.h>
#define AVR_ATOMIC_BLOCK ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
#else
#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdint.h>

static inline uint8_t avr_atomic_enter(void)
{
    uint8_t saved = SREG;
    cli();
    return saved;
}

/* Do not exit early (return/break) from inside AVR_ATOMIC_BLOCK. */
#define AVR_ATOMIC_BLOCK                                              \
    for (uint8_t avr_saved_sreg_ = avr_atomic_enter(), avr_done_ = 0; \
         !avr_done_;                                                  \
         SREG = avr_saved_sreg_, avr_done_ = 1)
#endif

#endif
