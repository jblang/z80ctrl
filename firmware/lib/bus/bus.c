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
 * @file
 * @ingroup bus
 * @brief Low-level control of the Z80 bus.
 */

#include <avr/cpufunc.h>
#include <avr/interrupt.h>
#include <stdio.h>
#include <util/delay.h>

#include "avr_timer.h"
#include "harvard.h"
#include "strutil.h"

#include "bus.h"
#include "control.h"

void clk_cycle(uint8_t cycles)
{
    uint8_t i; /* Completed software clock pulses. */
    for (i = 0; i < cycles; i++) {
        CLK_HI;
        CLK_LO;
    }
}

/** @brief Clock period in AVR ticks for the next PWM start. */
uint8_t clkdiv = 2;

void set_clkdiv(uint8_t div)
{
    clkdiv = div;
}

uint8_t get_clkdiv(void)
{
    return clkdiv;
}

void clk_run(void)
{
    (void)timer_pwm_start_ticks(clkdiv, (clkdiv + 1) / 2);
}

void clk_stop()
{
    timer_pwm_stop();
}

uint8_t bus_request(void)
{
    uint8_t i = 255; /* Countdown limiting the wait for /BUSACK low. */

    BUSRQ_LO; // request bus
    // Clock the Z80 until it releases control of the bus
    while (GET_BUSACK) {
        CLK_TOGGLE;
        if (i-- == 0) {
            BUSRQ_HI;
            return 0;
        }
    }
    IOMR_HI;
    RDWR_HI;
    RDWR_OUTPUT;
    ADDRLO_OUTPUT;
    IOMR_ADDRHI_OUTPUT;
    DATA_INPUT;
    return 1;
}

uint8_t bus_release(void)
{
    uint8_t i = 255; /* Countdown limiting the wait for /BUSACK high. */

    IOMR_ADDRHI_INPUT;
    RDWR_INPUT;
    ADDRLO_INPUT;
    DATA_INPUT;
    DATA_WRITE(0); // Disable pullups on data and address lines
    ADDRLO_WRITE(0);
    BUSRQ_HI;

    // Clock the Z80 until it takes back control of the bus
    while (!GET_BUSACK) {
        CLK_TOGGLE;
        if (i-- == 0) {
            return 0;
        }
    }
    return 1;
}

bus_stat bus_status(void)
{
    bus_stat status; /* Full snapshot assembled for the caller. */
    /* The expander read supplies the high address byte in its low byte
     * and the expander control byte in its high byte. */
    uint16_t iox = iox0_read16(IOX_GPIO(ADDRHI_PORT));
    status.flags = (CTRL1_READ & CTRL1_MASK) | (CTRL2_READ & CTRL2_MASK);
    status.xflags = iox >> 8;
    status.data = DATA_READ;
    status.addr = ADDRLO_READ | ((iox & 0xFF) << 8);
    return status;
}

bus_stat bus_status_fast(void)
{
    bus_stat status; /* AVR-only snapshot, with expander fields synthesized. */
    status.flags = (CTRL1_READ & CTRL1_MASK) | (CTRL2_READ & CTRL2_MASK);
    status.xflags = 0xFF;
    status.data = DATA_READ;
    status.addr = ADDRLO_READ;
    return status;
}

void bus_log(bus_stat status)
{
    /* Packed flash names in bit order of active, the displayed assertion mask. */
    static const char sig_names[] PROGMEM =
        "m1\0busrq\0busack\0wait\0halt\0int\0nmi\0reset\0";
    uint8_t active = 0;
    if (!M1_STATUS)
        active |= 1 << 0;
    if (!BUSRQ_STATUS)
        active |= 1 << 1;
    if (!BUSACK_STATUS)
        active |= 1 << 2;
    if (!WAIT_STATUS)
        active |= 1 << 3;
    if (!HALT_STATUS)
        active |= 1 << 4;
    if (!INT_STATUS)
        active |= 1 << 5;
    if (!NMI_STATUS)
        active |= 1 << 6;
    if (!RESET_STATUS)
        active |= 1 << 7;

    printf_P(
        PSTR("\t%04x %02x %c    %S %S   "),
        status.addr,
        status.data,
        printable_char(status.data, ' '),
        !MREQ_STATUS ? PSTR("mreq") : !IORQ_STATUS ? PSTR("iorq ")
                                                   : PSTR("    "),
        !RD_STATUS ? PSTR("rd  ") : !WR_STATUS ? PSTR("wr  ")
            : !RFSH_STATUS                     ? PSTR("rfsh")
                                               : PSTR("    "));
    PGM_P name = sig_names; /* Cursor through the packed names. */
    /* bit selects the current signal and s counts spaces for an inactive label. */
    for (uint8_t bit = 1; bit != 0; bit <<= 1) {
        putchar(' ');
        if (active & bit) {
            printf_P(PSTR("%S"), name);
        } else {
            for (uint8_t s = strlen_P(name); s > 0; s--)
                putchar(' ');
        }
        name += strlen_P(name) + 1;
    }
    putchar('\n');
}

void bus_reset_pulse(void)
{
    RESET_OUTPUT;
    /* bus_release() can leave CLK high. Start low so all three pulses
     * have a rising and falling edge while /RESET is asserted. */
    CLK_LO;
    clk_cycle(3);
    RESET_INPUT;
}

void bus_reset(void)
{
    bus_reset_pulse();
    if (!bus_request())
        printf_P(PSTR("bus request timed out"));
}

void bus_init(void)
{
    // Initialize I/O expander
    iox_init();

    // Initialize control signals
    CTRL1_OUTPUT_INIT;
    CTRL2_OUTPUT_INIT;
    CTRLX_OUTPUT_INIT;
    CTRLX_PULLUP_INIT;
#if (BOARD_REV == 5 || BOARD_REV == 6)
    iox0_write(IOX_INTCON(CTRLX_PORT), 0xff);
    iox0_write(IOX_DEFVAL(CTRLX_PORT), 0xff);
#endif

    // Reset the processor
    BUSRQ_HI;
    bus_reset();
}
