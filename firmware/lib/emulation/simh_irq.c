/**
 * @file
 * @ingroup guest
 * @brief SIMH interrupt state. Bus driving and acknowledge detection live in io.c.
 */
#include "simh_irq.h"

#if FEAT_SIMH
enum { DEFAULT_INTERVAL = 100, DEFAULT_HANDLER = 0xfc00 };

static uint32_t next_interrupt;
static uint16_t interval = DEFAULT_INTERVAL;
static uint16_t handler = DEFAULT_HANDLER;
bool simh_irq_busy;
static bool timer_active, timer_pending;
static uint32_t requests;
static uint8_t vectors[SIMH_IRQ_COUNT];

void simh_irq_reset(void)
{
    simh_irq_stop();
    requests = 0;
    simh_irq_busy = false;
    interval = DEFAULT_INTERVAL;
    handler = DEFAULT_HANDLER;
}

void simh_irq_start(uint32_t now_ms)
{
    next_interrupt = now_ms + interval;
    timer_pending = false;
    timer_active = true;
    simh_irq_busy = true;
}

void simh_irq_stop(void)
{
    timer_active = false;
    timer_pending = false;
}

void simh_irq_set_interval(uint16_t interval_ms)
{
    // Like SIMH, retain the scheduled deadline and use the new interval thereafter.
    interval = interval_ms ? interval_ms : DEFAULT_INTERVAL;
}

void simh_irq_set_handler(uint16_t address)
{
    /* A real Z80 cannot jump directly to an arbitrary interrupt handler
     * like the simulator does. The guest must provide a vector/trampoline
     * to this address using its own interrupt mode. */
    handler = address;
}

uint16_t simh_irq_handler(void)
{
    return handler;
}

void simh_irq_request(uint8_t source, uint8_t vector)
{
    if (source < SIMH_IRQ_COUNT) {
        vectors[source] = vector;
        requests |= UINT32_C(1) << source;
        simh_irq_busy = true;
    }
}

bool simh_irq_timer_active(void)
{
    return timer_active;
}

void simh_irq_poll(uint32_t now_ms)
{
    if (!timer_active)
        return;
    uint32_t late = now_ms - next_interrupt;
    // Modular deadline comparison works across the 32-bit timer wrap.
    if (late < UINT32_C(0x80000000)) {
        timer_pending = true;
        // Coalesce missed requests while keeping the timer's original phase.
        // The ordinary on-time poll requires no division.
        if (late < interval)
            next_interrupt += interval;
        else
            next_interrupt = now_ms + interval - late % interval;
    }
}

bool simh_irq_pending(void)
{
    return timer_pending || requests != 0;
}

bool simh_irq_ack(uint8_t* vector)
{
    // SIMH services the periodic timer first, then the lowest request index.
    if (timer_pending) {
        timer_pending = false;
        *vector = SIMH_IRQ_TIMER_VECTOR;
        return true;
    }
    if (requests == 0)
        return false;
    uint8_t source = 0;
    uint32_t mask = 1;
    while (!(requests & mask)) {
        source++;
        mask <<= 1;
    }
    *vector = vectors[source];
    requests &= ~mask;
    return true;
}
#endif
