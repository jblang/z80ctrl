/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation argvs (the "Software"),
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
 * @file
 * @ingroup peripherals
 * @brief Periodic interrupt and PWM timer backends for the supported AVR chips.
 */

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdint.h>

#ifdef __AVR__
#include <avr/pgmspace.h>
/** @brief Place constant prescaler tables in flash on AVR targets. */
#define TIMER_PROGMEM PROGMEM
/** @brief Read a 16-bit prescaler divisor from flash. @param p Table entry address. */
#define timer_read_u16(p) pgm_read_word(p)
/** @brief Read an 8-bit clock-select encoding from flash. @param p Table entry address. */
#define timer_read_u8(p) pgm_read_byte(p)
#else
/** @brief Empty storage qualifier for host mock builds. */
#define TIMER_PROGMEM
/** @brief Read a 16-bit prescaler divisor directly on the host. @param p Table entry address. */
#define timer_read_u16(p) (*(p))
/** @brief Read an 8-bit clock-select encoding directly on the host. @param p Table entry address. */
#define timer_read_u8(p) (*(p))
#endif

#include "avr_atomic.h"
#include "avr_timer.h"

/** @brief Function invoked by the periodic Timer0 or TCA0 interrupt. */
static timer_callback_t timer_callback;
#if FEAT_SIMH
/* The SD driver selects 100 Hz. Include the current fractional tick and
 * any compare match that occurred before its ISR could run. */
static volatile uint32_t elapsed_ms;
#endif

_Static_assert(F_CPU <= UINT32_MAX / 3, "timer setup requires a 32-bit clock calculation");

/** @brief Check that integer timer timing stays within two percent.
 * @param denominator Requested frequency multiplied by the candidate prescaler.
 * @param ticks Timer ticks per callback.
 * @return One when the candidate meets the tolerance.
 */
static uint8_t timer_rate_close(uint32_t denominator, uint32_t ticks)
{
    /* Clock frequency implied by the requested rate with this prescaler and tick count. */
    uint32_t requested_clock = denominator * ticks;
    /* Absolute error in the implied clock frequency. */
    uint32_t difference = requested_clock > F_CPU ? requested_clock - F_CPU
                                                   : F_CPU - requested_clock;
    return difference <= requested_clock / 50; /* Within two percent. */
}

/** @brief Choose the first table entry that can generate a representable interval.
 * @param hz Requested callback frequency.
 * @param prescalers Supported timer clock divisors in preference order.
 * @param selects Register encodings in the same order.
 * @param count Number of entries in each array.
 * @param max_ticks Largest period in timer ticks.
 * @param out_select Clock select encoding returned on success.
 * @param out_top Period register value, one less than the tick count.
 * @return One on success, or zero if no prescaler meets the tolerance.
 */
static uint8_t select_prescaler(uint32_t hz, const uint16_t* prescalers,
                                const uint8_t* selects, uint8_t count,
                                uint32_t max_ticks, uint8_t* out_select,
                                uint16_t* out_top)
{
    /* i selects a prescaler and its paired hardware encoding. */
    for (uint8_t i = 0; i < count; ++i) {
        /* Candidate timer clock divisor read from program memory on AVR. */
        uint16_t prescaler = timer_read_u16(&prescalers[i]);
        if (hz > 2UL * F_CPU / prescaler)
            continue;
        /* Ratio denominator, combining the prescaler and requested frequency. */
        uint32_t denominator = prescaler * hz;
        /* Nearest integral period for the selected divisor. */
        uint32_t ticks = (F_CPU + denominator / 2) / denominator;
        if (ticks >= 1 && ticks <= max_ticks && timer_rate_close(denominator, ticks)) {
            *out_select = timer_read_u8(&selects[i]);
            *out_top = (uint16_t)(ticks - 1);
            return 1;
        }
    }
    return 0;
}

#if defined(__AVR_ATmega1284P__)

uint8_t timer_callback_start(uint32_t hz, timer_callback_t callback)
{
    if (!hz || !callback)
        return 0;

    /* Available clock divisors ordered from smallest to largest. */
    static const uint16_t prescalers[] TIMER_PROGMEM = {1, 8, 64, 256, 1024};
    /* Hardware clock-select values in matching prescaler order. */
    static const uint8_t selects[] TIMER_PROGMEM = {1, 2, 3, 4, 5};
    /* Clock select encoding from the search. top is the chosen period minus one. */
    uint8_t chosen = 0;
    uint16_t top = 0;
    if (!select_prescaler(hz, prescalers, selects, 5, 256, &chosen, &top))
        return 0;

    AVR_ATOMIC_BLOCK {
        TIMSK0 &= (uint8_t)~(1 << OCIE0A);
        TCCR0B = 0;
        timer_callback = callback;
#if FEAT_SIMH
        elapsed_ms = 0;
#endif
        TCNT0 = 0;
        OCR0A = (uint8_t)top;
        TCCR0A = (1 << WGM01);
        TIFR0 = (1 << OCF0A);
        TIMSK0 |= (1 << OCIE0A);
        TCCR0B = chosen;
    }
    return 1;
}

/** @brief Service the classic Timer0 compare match and invoke the callback. */
ISR(TIMER0_COMPA_vect)
{
#if FEAT_SIMH
    elapsed_ms += 10;
#endif
    timer_callback();
}

#if FEAT_SIMH
uint32_t timer_millis(void)
{
    uint32_t ms;
    uint8_t count;
    uint16_t period;
    AVR_ATOMIC_BLOCK {
        ms = elapsed_ms;
        count = TCNT0;
        if (TIFR0 & (1 << OCF0A)) {
            ms += 10;
            count = TCNT0;
        }
        period = (uint16_t)OCR0A + 1;
    }
    return ms + (uint16_t)count * 10 / period;
}
#endif

uint8_t timer_pwm_start_ticks(uint16_t period_ticks, uint16_t high_ticks)
{
    if (period_ticks < 2 || period_ticks > 256 ||
        high_ticks == 0 || high_ticks >= period_ticks)
        return 0;

    PORTD &= (uint8_t)~(1 << PD6);
    TCCR2B = 0;
    TCCR2A = 0;
    OCR2A = (uint8_t)(period_ticks - 1);
    OCR2B = (uint8_t)(high_ticks - 1);
    TCNT2 = 0;
    TCCR2A = (1 << COM2B1) | (1 << WGM21) | (1 << WGM20);
    TCCR2B = (1 << WGM22) | (1 << CS20);
    return 1;
}

void timer_pwm_stop(void)
{
    PORTD &= (uint8_t)~(1 << PD6);
    TCCR2B = 0;
    TCCR2A = 0;
    OCR2A = 0;
    OCR2B = 0;
}

#elif defined(__AVR_AVR128DB64__)

/* Default TCB0 WO routing is PA2; a board may override all three together. */
#ifndef AVR_TIMER_CLOCK_PORT
/** @brief AVR128DB64 GPIO port peripheral for the selected TCB0 waveform route. */
#define AVR_TIMER_CLOCK_PORT PORTA
#endif
#ifndef AVR_TIMER_CLOCK_PIN_bm
/** @brief Pin mask within the selected AVR128DB64 waveform port. */
#define AVR_TIMER_CLOCK_PIN_bm PIN2_bm
#endif
#ifndef AVR_TIMER_CLOCK_ROUTE
/** @brief PORTMUX selection for the TCB0 waveform pin. */
#define AVR_TIMER_CLOCK_ROUTE PORTMUX_TCB0_DEFAULT_gc
#endif

uint8_t timer_callback_start(uint32_t hz, timer_callback_t callback)
{
    if (!hz || !callback)
        return 0;

    /* Available clock divisors ordered from smallest to largest. */
    static const uint16_t prescalers[] TIMER_PROGMEM = {1, 2, 4, 8, 16, 64, 256, 1024};
    /* Hardware clock-select values in matching prescaler order. */
    static const uint8_t selects[] TIMER_PROGMEM = {
        TCA_SINGLE_CLKSEL_DIV1_gc, TCA_SINGLE_CLKSEL_DIV2_gc,
        TCA_SINGLE_CLKSEL_DIV4_gc, TCA_SINGLE_CLKSEL_DIV8_gc,
        TCA_SINGLE_CLKSEL_DIV16_gc, TCA_SINGLE_CLKSEL_DIV64_gc,
        TCA_SINGLE_CLKSEL_DIV256_gc, TCA_SINGLE_CLKSEL_DIV1024_gc
    };
    /* Clock select encoding from the search. top is the chosen period minus one. */
    uint8_t chosen = 0;
    uint16_t top = 0;
    if (!select_prescaler(hz, prescalers, selects, 8, 65536, &chosen, &top))
        return 0;

    AVR_ATOMIC_BLOCK {
        TCA0.SINGLE.INTCTRL &= (uint8_t)~TCA_SINGLE_OVF_bm;
        TCA0.SINGLE.CTRLA = 0;
        timer_callback = callback;
#if FEAT_SIMH
        elapsed_ms = 0;
#endif
        TCA0.SINGLE.CTRLD = 0;
        TCA0.SINGLE.CTRLB = TCA_SINGLE_WGMODE_NORMAL_gc;
        TCA0.SINGLE.CNT = 0;
        TCA0.SINGLE.PER = top;
        TCA0.SINGLE.INTFLAGS = TCA_SINGLE_OVF_bm;
        TCA0.SINGLE.INTCTRL = TCA_SINGLE_OVF_bm;
        TCA0.SINGLE.CTRLA = chosen | TCA_SINGLE_ENABLE_bm;
    }
    return 1;
}

/** @brief Acknowledge the DB TCA0 overflow before invoking the callback. */
ISR(TCA0_OVF_vect)
{
    TCA0.SINGLE.INTFLAGS = TCA_SINGLE_OVF_bm;
#if FEAT_SIMH
    elapsed_ms += 10;
#endif
    timer_callback();
}

#if FEAT_SIMH
uint32_t timer_millis(void)
{
    uint32_t ms, period;
    uint16_t count;
    AVR_ATOMIC_BLOCK {
        ms = elapsed_ms;
        count = TCA0.SINGLE.CNT;
        if (TCA0.SINGLE.INTFLAGS & TCA_SINGLE_OVF_bm) {
            ms += 10;
            count = TCA0.SINGLE.CNT;
        }
        period = (uint32_t)TCA0.SINGLE.PER + 1;
    }
    return ms + (uint32_t)count * 10 / period;
}
#endif

uint8_t timer_pwm_start_ticks(uint16_t period_ticks, uint16_t high_ticks)
{
    if (period_ticks < 2 || period_ticks > 256 ||
        high_ticks == 0 || high_ticks >= period_ticks || high_ticks > 255)
        return 0;

    AVR_TIMER_CLOCK_PORT.OUTCLR = AVR_TIMER_CLOCK_PIN_bm;
    TCB0.CTRLA = 0;
    TCB0.CTRLB = 0;
    PORTMUX.TCBROUTEA = (PORTMUX.TCBROUTEA & (uint8_t)~PORTMUX_TCB0_bm) |
                        AVR_TIMER_CLOCK_ROUTE;
    AVR_TIMER_CLOCK_PORT.DIRSET = AVR_TIMER_CLOCK_PIN_bm;
    TCB0.CCMPL = (uint8_t)(period_ticks - 1);
    TCB0.CCMPH = (uint8_t)high_ticks;
    TCB0.CNT = 0;
    TCB0.CTRLB = TCB_CNTMODE_PWM8_gc | TCB_CCMPEN_bm;
    TCB0.CTRLA = TCB_CLKSEL_DIV1_gc | TCB_ENABLE_bm;
    return 1;
}

void timer_pwm_stop(void)
{
    AVR_TIMER_CLOCK_PORT.OUTCLR = AVR_TIMER_CLOCK_PIN_bm;
    TCB0.CTRLA = 0;
    TCB0.CTRLB = 0;
    TCB0.CNT = 0;
}

#else
#error "Timer backend supports ATmega1284P and AVR128DB64 only"
#endif

void timer_pwm_start(uint8_t oca, uint8_t ocb)
{
    (void)timer_pwm_start_ticks((uint16_t)oca + 1, (uint16_t)ocb + 1);
}
