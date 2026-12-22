/**
 * @file
 * @ingroup guest
 * @brief SIMH CPU speed, nested elapsed timers and stopwatch.
 */

#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <stdio.h>
#include "avr_timer.h"
#include "harvard.h"
#include "io.h"

static uint8_t saved_divider; /**< Original CPU clock divider, or zero until changed. */
static uint32_t timer_stack[10]; /**< Nested timer start times in milliseconds. */
static uint8_t timer_depth; /**< Number of active timers. */
static uint32_t stopwatch_start; /**< Millisecond counter at the last stopwatch reset. */

uint16_t timing_speed(void)
{
    return (uint16_t)(F_CPU / 1000UL) / get_clkdiv();
}

void timing_set_speed(uint16_t requested, bool hardware_clock)
{
    /* At the supported 20 MHz AVR clock, the rounded numerator fits in
     * 16 bits even for the largest guest request. */
    uint16_t divider = requested ? ((uint16_t)(F_CPU / 1000UL) + requested / 2u) / requested : 2;
    if (divider < 2)
        divider = 2;
    if (divider > UINT8_MAX)
        divider = UINT8_MAX;
    if (!saved_divider)
        saved_divider = get_clkdiv();
    set_clkdiv((uint8_t)divider);
    if (hardware_clock)
        clk_run();
}

void timing_start(void)
{
    if (timer_depth < sizeof timer_stack / sizeof timer_stack[0])
        timer_stack[timer_depth++] = timer_millis();
    else
        puts_P(PSTR("SIMH: Timer stack overflow."));
}

void timing_elapsed(bool pop)
{
    if (!timer_depth) {
        puts_P(PSTR("SIMH: No timer active."));
        return;
    }
    uint32_t elapsed = timer_millis() - timer_stack[timer_depth - 1];
    if (pop)
        timer_depth--;
    printf_P(PSTR("SIMH: Elapsed time in milliseconds = %lu.\n"), (unsigned long)elapsed);
}

void timing_restart(void)
{
    stopwatch_start = timer_millis();
}

uint16_t timing_stopwatch(void)
{
    return (uint16_t)(timer_millis() - stopwatch_start);
}

void timing_reset(void)
{
    timer_depth = 0;
}

void timing_end(void)
{
    stopwatch_start = 0;
    if (saved_divider) {
        set_clkdiv(saved_divider);
        saved_divider = 0;
    }
}
#endif
