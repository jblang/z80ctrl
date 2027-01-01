#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "bus.h"
#include "ff.h"
#include "z80.h"

#if BOARD_REV != 4
#error "z80_rev34_mock_test.c must be compiled with BOARD_REV=4"
#endif

typedef struct {
    uint8_t portb;
    uint8_t portd;
    uint8_t gpiob;
    bool set_watch;
} rev34_step_t;

static const rev34_step_t* steps;
static size_t step_count, step_pos;
static uint8_t cur_portb, cur_portd, cur_gpiob;
static uint8_t mock_intcap;
static unsigned iox_reads, iox_writes;
static unsigned iorq_dispatch_calls;
static unsigned bdos_closes, bdos_finishes, fat_closes, acia_resets;
static unsigned simh_image_syncs, simh_image_flushes, simh_image_locks;
static unsigned simh_ends, simh_hdsk_resets, ctrl_resets;
static unsigned timing_starts, timing_drains, timing_stops, timing_ends;
static unsigned clk_runs, clk_stops, bus_releases, bus_requests;
static bool simh_running;

volatile uint8_t watch_flag;

static void begin_steps(const rev34_step_t* script, size_t count)
{
    steps = script;
    step_count = count;
    step_pos = 0;
    cur_portb = IORQ | BUSRQ;
    cur_portd = 0;
    cur_gpiob = 0xff;
    mock_intcap = 0x00; /* Stale low INTCAPB must never trigger a false RESET on Rev 3/4. */
    watch_flag = 0;

    iox_reads = iox_writes = 0;
    iorq_dispatch_calls = 0;
    bdos_closes = bdos_finishes = fat_closes = acia_resets = 0;
    simh_image_syncs = simh_image_flushes = simh_image_locks = 0;
    simh_ends = simh_hdsk_resets = ctrl_resets = 0;
    timing_starts = timing_drains = timing_stops = timing_ends = 0;
    clk_runs = clk_stops = bus_releases = bus_requests = 0;
    simh_running = false;
}

static void advance_step(void)
{
    if (step_pos < step_count) {
        const rev34_step_t* s = &steps[step_pos++];
        cur_portb = s->portb;
        cur_portd = s->portd;
        cur_gpiob = s->gpiob;
        if (s->set_watch)
            watch_flag = 1;
    }
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    (void)port;
    (void)mask;
    (void)output;
    assert(0);
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    (void)port;
    (void)value;
    assert(0);
}

uint8_t mock_gpio_read(uint8_t port)
{
    if (port == B) {
        advance_step();
        return cur_portb;
    }
    if (port == D)
        return cur_portd;
    assert(0);
    return 0;
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    assert(port == D && mask == CLK && !high);
}

void mock_gpio_toggle(uint8_t port, uint8_t mask)
{
    (void)port;
    (void)mask;
    assert(0);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    (void)reg;
    (void)mask;
    assert(0);
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    (void)reg;
    (void)mask;
    assert(0);
}

void iox0_write(uint8_t reg, uint8_t data)
{
    (void)reg;
    (void)data;
    iox_writes++;
    assert(0);
}

uint8_t iox0_read(uint8_t reg)
{
    /* Rev 3/4 must poll live GPIOB and never read INTCAPB. */
    assert(reg == IOX_GPIO(CTRLX_PORT));
    iox_reads++;
    return cur_gpiob;
}

void iorq_dispatch(void)
{
    iorq_dispatch_calls++;
}

void clk_run(void)
{
    clk_runs++;
}

void clk_stop(void)
{
    clk_stops++;
}

uint8_t bus_request(void)
{
    bus_requests++;
    return 1;
}

uint8_t bus_release(void)
{
    bus_releases++;
    return 1;
}

void uart_flush(void)
{
}

void timing_run_start(void)
{
    assert(!simh_running);
    simh_running = true;
    timing_starts++;
}

void timing_run_drain(void)
{
    timing_drains++;
}

void timing_run_stop(void)
{
    simh_running = false;
    timing_stops++;
}

void timing_end(void)
{
    timing_ends++;
}

void acia_reset(void)
{
    acia_resets++;
}

FRESULT bdos_close_all(bool flush)
{
    (void)flush;
    bdos_closes++;
    return FR_OK;
}

void bdos_finish(void)
{
    bdos_finishes++;
}

FRESULT fat_close_all(void)
{
    fat_closes++;
    return FR_OK;
}

void control_reset(void)
{
    ctrl_resets++;
}

void simh_image_sync_all(bool flush_floppy)
{
    simh_image_syncs++;
    if (flush_floppy)
        simh_image_flushes++;
}

void simh_image_lock(bool locked)
{
    (void)locked;
    simh_image_locks++;
}

void simh_end(void)
{
    simh_ends++;
}

void simh_hdsk_reset(void)
{
    simh_hdsk_resets++;
}

int printf_P(const char* format, ...)
{
    (void)format;
    return 0;
}

static void check_stale_intcap_and_wait_polling(void)
{
    /* Wait is inferred as (GET_IORQ || !GET_BUSRQ) on Rev 3/4.
     * GET_WAIT evaluates GET_IORQ first and short-circuits if nonzero,
     * so each step below corresponds to one mock_gpio_read(B). */
    static const rev34_step_t script[] = {
        /* Iter 1: GET_IORQ=1 (short-circuit) */
        { IORQ | BUSRQ, 0, 0xff, false },
        /* Iter 2: GET_IORQ=0, GET_BUSRQ=0 -> GET_WAIT=1 (no dispatch) */
        { 0, 0, 0xff, false },
        { 0, 0, 0xff, false },
        /* Iter 3: GET_IORQ=0, GET_BUSRQ=1 -> GET_WAIT=0 (dispatch #1) */
        { 0, 0, 0xff, false },
        { BUSRQ, 0, 0xff, false },
        /* Iter 4: GET_IORQ=1 -> watch_flag exits loop */
        { IORQ | BUSRQ, 0, 0xff, true },
        /* stop_guest(): GET_BUSACK=0, so no dispatch */
    };

    begin_steps(script, sizeof script / sizeof script[0]);
    set_haltmask(RESET | HALT);
    watch_mask = 0;
    z80_run();

    assert(mock_intcap == 0x00);
    assert(iox_writes == 0);
    assert(iox_reads == 3);
    assert(iorq_dispatch_calls == 1);
    assert(simh_image_syncs == 1);
    assert(simh_image_flushes == 0);
    assert(bdos_closes == 0);
    assert(clk_runs == 1 && clk_stops == 1);
    assert(bus_releases == 1 && bus_requests == 1);
    assert(timing_starts == 1 && timing_drains == 1 && timing_stops == 1);
}

static void check_live_halt_drains_io_and_ends_session(void)
{
    static const rev34_step_t script[] = {
        /* Iter 1: GET_IORQ=1, GPIOB=0xff (no stop) */
        { IORQ | BUSRQ, 0, 0xff, false },
        /* Iter 2: GET_IORQ=1, GPIOB=~HALT (exits loop) */
        { IORQ | BUSRQ, BUSACK, (uint8_t)~HALT, false },
        /* stop_guest(): GET_BUSACK=1, GET_IORQ=0, GET_BUSRQ=1 -> drains I/O */
        { 0, BUSACK, (uint8_t)~HALT, false },
        { BUSRQ, BUSACK, (uint8_t)~HALT, false },
    };

    begin_steps(script, sizeof script / sizeof script[0]);
    set_haltmask(RESET | HALT);
    watch_mask = 0;
    z80_run();

    assert(iox_writes == 0);
    assert(iox_reads == 2);
    assert(iorq_dispatch_calls == 1);
    assert(bdos_closes == 1);
    assert(bdos_finishes == 1);
    assert(fat_closes == 1);
    assert(acia_resets == 1);
    assert(simh_image_syncs == 1 && simh_image_flushes == 1);
    assert(simh_image_locks == 1);
    assert(simh_ends == 1);
    assert(simh_hdsk_resets == 1);
    assert(ctrl_resets == 1);
    assert(timing_ends == 1);
}

static void check_live_reset_skips_dispatch_and_ends_session(void)
{
    static const rev34_step_t script[] = {
        /* Iter 1: GET_IORQ=1, GPIOB=~RESET (exits loop) */
        { IORQ | BUSRQ, BUSACK, (uint8_t)~RESET, false },
        /* stop_guest(): GET_BUSACK=1, GET_IORQ=0, GET_BUSRQ=1, but RESET skips dispatch */
        { 0, BUSACK, (uint8_t)~RESET, false },
        { BUSRQ, BUSACK, (uint8_t)~RESET, false },
    };

    begin_steps(script, sizeof script / sizeof script[0]);
    set_haltmask(RESET | HALT);
    watch_mask = 0;
    z80_run();

    assert(iox_writes == 0);
    assert(iox_reads == 1);
    assert(iorq_dispatch_calls == 0);
    assert(bdos_closes == 1);
    assert(fat_closes == 1);
    assert(ctrl_resets == 1);
    assert(simh_image_syncs == 1 && simh_image_flushes == 1);
    assert(timing_ends == 1);
}

static void check_zero_halt_mask_fast_loop(void)
{
    static const rev34_step_t script[] = {
        /* Iter 1: GET_IORQ=1 */
        { IORQ | BUSRQ, 0, 0x00, false },
        /* Iter 2: GET_IORQ=0, GET_BUSRQ=1 -> dispatch #1 */
        { 0, 0, 0x00, false },
        { BUSRQ, 0, 0x00, false },
        /* Iter 3: GET_IORQ=1, watch_flag exits */
        { IORQ | BUSRQ, 0, 0x00, true },
    };

    begin_steps(script, sizeof script / sizeof script[0]);
    set_haltmask(0);
    watch_mask = 0;
    z80_run();

    assert(iox_writes == 0);
    assert(iox_reads == 0);
    assert(iorq_dispatch_calls == 1);
    assert(simh_image_syncs == 1);
    assert(simh_image_flushes == 0);
    assert(bdos_closes == 0);
}

int main(void)
{
    check_stale_intcap_and_wait_polling();
    check_live_halt_drains_io_and_ends_session();
    check_live_reset_skips_dispatch_and_ends_session();
    check_zero_halt_mask_fast_loop();
    return 0;
}
