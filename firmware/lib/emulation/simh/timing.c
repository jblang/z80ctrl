/**
 * @file
 * @ingroup guest
 * @brief Guest CPU speed control, execution clock mode, and SIMH stopwatch.
 */

#include "simh.h"
#include "internal.h"
#include "avr_timer.h"
#include "io.h"

/** @brief Execution mode, including completion of I/O after stopping PWM. */
static uint8_t clock_mode;
enum {
    SOFTWARE_CLOCK, /**< Debugger or monitor. */
    HARDWARE_CLOCK, /**< Running PWM. */
    DRAIN_CLOCK     /**< Finishing hardware-clock I/O with PWM stopped. */
};

static uint8_t saved_divider; /**< Original CPU clock divider, or zero until changed. */
#if FEAT_SIMH_PSEUDO
static uint32_t stopwatch_start; /**< Millisecond counter at the last stopwatch reset. */
#endif

void timing_run_start(void)
{
    clock_mode = HARDWARE_CLOCK;
}

void timing_run_drain(void)
{
    if (clock_mode == HARDWARE_CLOCK)
        clock_mode = DRAIN_CLOCK;
}

void timing_run_stop(void)
{
    clock_mode = SOFTWARE_CLOCK;
}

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

void timing_set_speed_current(uint16_t requested)
{
    timing_set_speed(requested, clock_mode == HARDWARE_CLOCK);
}

#if FEAT_SIMH_PSEUDO
void timing_restart(void)
{
    stopwatch_start = timer_millis();
}

uint16_t timing_stopwatch(void)
{
    return (uint16_t)(timer_millis() - stopwatch_start);
}
#endif

void timing_end(void)
{
#if FEAT_SIMH_PSEUDO
    stopwatch_start = 0;
#endif
    if (saved_divider) {
        set_clkdiv(saved_divider);
        saved_divider = 0;
    }
}
