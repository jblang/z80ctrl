#include <assert.h>

#include "simh/irq.h"
#include "simh/internal.h"

static void acknowledge(uint8_t wanted)
{
    uint8_t vector;
    assert(simh_irq_pending());
    assert(simh_irq_ack(&vector) && vector == wanted);
}

int main(void)
{
    irq_reset();
    assert(!simh_irq_timer_active() && !simh_irq_pending() && !simh_irq_busy);

    // Periodic deadlines use monotonic milliseconds, independently of native ticks.
    irq_start(1000);
    assert(simh_irq_timer_active() && simh_irq_busy);
    simh_irq_poll(1099);
    assert(!simh_irq_pending());
    simh_irq_poll(1100);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    assert(!simh_irq_pending());
    simh_irq_poll(1450); // Missed periods coalesce into one request.
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(1499);
    assert(!simh_irq_pending());
    simh_irq_poll(1500);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);

    // Reschedule from the time of the change, even with a distant deadline.
    irq_set_interval(60000, 1500);
    irq_set_interval(3, 1501);
    simh_irq_poll(1503);
    assert(!simh_irq_pending());
    simh_irq_poll(1504);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(1506);
    assert(!simh_irq_pending());
    simh_irq_poll(1507);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);

    // Acknowledgement supplies the IM2 vector or IM0 opcode. IM1 ignores it.
    irq_request(31, 0xfa);
    irq_request(2, 0x42);
    irq_request(2, 0x44); // Most recent byte wins for a pending source.
    irq_request(0, 0x08);
    irq_request(32, 0x80);
    simh_irq_poll(1510);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    acknowledge(0x08);
    acknowledge(0x44);
    acknowledge(0xfa);
    assert(!simh_irq_pending());

    // Disable the periodic timer without clearing unrelated software requests.
    irq_request(1, 0x22);
    simh_irq_poll(1513);
    irq_stop();
    assert(!simh_irq_timer_active());
    acknowledge(0x22);
    assert(simh_irq_busy); // Bus code must release /INT before clearing this flag.
    simh_irq_poll(1700);
    assert(!simh_irq_pending());

    // Restart, default interval on zero, and wrap of the millisecond counter.
    irq_set_interval(0, 1700);
    irq_start(UINT32_MAX - 49);
    simh_irq_poll(UINT32_MAX);
    assert(!simh_irq_pending());
    simh_irq_poll(49);
    assert(!simh_irq_pending());
    simh_irq_poll(50);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(149);
    assert(!simh_irq_pending());
    simh_irq_poll(150);
    // A pending interrupt survives rescheduling; the next tick uses the new period.
    simh_irq_poll(250);
    irq_set_interval(20, 251);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(270);
    assert(!simh_irq_pending());
    simh_irq_poll(271);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    irq_request(17, 0x20);
    irq_reset();
    assert(!simh_irq_timer_active() && !simh_irq_pending());
    uint8_t vector = 0xc0;
    assert(!simh_irq_ack(&vector) && vector == 0xc0);
    return 0;
}
