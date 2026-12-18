#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "bus.h"
#include "mcp23s17.h"

static bool clock_high, reset_active, bus_requested;
static bool rose_during_reset;
static unsigned reset_pulses;

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    if (port == B && mask == BUSRQ) {
        bus_requested = !high;
    } else if (port == D && mask == CLK && clock_high != high) {
        clock_high = high;
        if (reset_active) {
            if (!high && rose_during_reset)
                reset_pulses++;
            rose_during_reset = high;
        }
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask)
{
    assert(port == D && mask == CLK);
    mock_gpio_control(port, mask, !clock_high);
}

uint8_t mock_gpio_read(uint8_t port)
{
    assert(port == D);
    return (clock_high ? CLK : 0) | (bus_requested ? 0 : BUSACK);
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    (void)port;
    (void)mask;
    (void)output;
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    if (reg == IOX_IODIR(CTRLX_PORT) && (mask & RESET))
        reset_active = false;
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    if (reg == IOX_IODIR(CTRLX_PORT) && (mask & RESET)) {
        reset_active = true;
        rose_during_reset = false;
    }
}

void iox0_write(uint8_t reg, uint8_t value)
{
    (void)reg;
    (void)value;
}

void iox0_write_clear16(uint8_t reg, uint8_t first, uint8_t second_mask)
{
    iox0_write(reg, first);
    iox0_clear(reg ^ 1, second_mask);
}

void iox0_set_write16(uint8_t reg, uint8_t first_mask, uint8_t second)
{
    iox0_set(reg, first_mask);
    iox0_write(reg ^ 1, second);
}

int printf_P(const char* format, ...)
{
    fputs(format, stderr);
    abort();
}

static unsigned pulses_for_reset(bool initially_high)
{
    clock_high = initially_high;
    reset_active = bus_requested = false;
    reset_pulses = 0;
    bus_reset_pulse();
    assert(reset_pulses == 3 && !clock_high && !reset_active && !bus_requested);

    clock_high = initially_high;
    reset_pulses = 0;
    bus_reset();
    assert(!reset_active && bus_requested);
    return reset_pulses;
}

int main(void)
{
    unsigned from_low = pulses_for_reset(false);
    unsigned from_high = pulses_for_reset(true);
    if (from_low < 3 || from_high < 3) {
        fprintf(stderr, "Expected at least 3 complete reset pulses, got %u from CLK low and %u from CLK high\n",
                from_low, from_high);
        return 1;
    }
    return 0;
}
