#include <assert.h>

#include "simh_irq.h"

static void acknowledge(uint8_t wanted)
{
    uint8_t vector;
    assert(simh_irq_pending());
    assert(simh_irq_ack(&vector) && vector == wanted);
}

int main(void)
{
    simh_irq_reset();
    assert(!simh_irq_timer_active() && !simh_irq_pending() && !simh_irq_busy);
    assert(simh_irq_handler() == 0xfc00);

    // Periodic deadlines use monotonic milliseconds, independently of native ticks.
    simh_irq_start(1000);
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

    // Change the interval while preserving the next already scheduled tick.
    simh_irq_set_interval(3);
    simh_irq_poll(1599);
    assert(!simh_irq_pending());
    simh_irq_poll(1600);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(1602);
    assert(!simh_irq_pending());
    simh_irq_poll(1603);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_set_handler(0xca00);
    assert(simh_irq_handler() == 0xca00);

    // Acknowledgement supplies the IM2 vector or IM0 opcode. IM1 ignores it.
    simh_irq_request(31, 0xfa);
    simh_irq_request(2, 0x42);
    simh_irq_request(2, 0x44); // Most recent byte wins for a pending source.
    simh_irq_request(0, 0x08);
    simh_irq_request(32, 0x80);
    simh_irq_poll(1606);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    acknowledge(0x08);
    acknowledge(0x44);
    acknowledge(0xfa);
    assert(!simh_irq_pending());

    // Disable the periodic timer without clearing unrelated software requests.
    simh_irq_request(1, 0x22);
    simh_irq_poll(1609);
    simh_irq_stop();
    assert(!simh_irq_timer_active());
    acknowledge(0x22);
    assert(simh_irq_busy); // Bus code must release /INT before clearing this flag.
    simh_irq_poll(1700);
    assert(!simh_irq_pending());

    // Restart, default interval on zero, and wrap of the millisecond counter.
    simh_irq_set_interval(0);
    simh_irq_start(UINT32_MAX - 49);
    simh_irq_poll(UINT32_MAX);
    assert(!simh_irq_pending());
    simh_irq_poll(49);
    assert(!simh_irq_pending());
    simh_irq_poll(50);
    acknowledge(SIMH_IRQ_TIMER_VECTOR);
    simh_irq_poll(149);
    assert(!simh_irq_pending());
    simh_irq_poll(150);
    simh_irq_request(17, 0x20);
    simh_irq_reset();
    assert(!simh_irq_timer_active() && !simh_irq_pending());
    assert(simh_irq_handler() == 0xfc00);
    uint8_t vector = 0xc0;
    assert(!simh_irq_ack(&vector) && vector == 0xc0);
    return 0;
}
