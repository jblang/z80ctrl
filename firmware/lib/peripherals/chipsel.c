/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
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
 * @brief Classic decoder and AVR128DB64 GPIO backends for SPI chip selects.
 */
#include "chipsel.h"
#include "avr_gpio.h"

#if defined(__AVR_ATmega1284P__)

/** @brief Starting AVR PORTB bit for the two classic device-select address lines. */
#define CS_ADDRPOS 3
/** @brief Mask of both decoder address lines in the PORTB output latch. */
#define CS_ADDRMASK (0x03 << CS_ADDRPOS)

void cs_activate(chipsel_t device)
{
    GPIO_WRITE(B, (GPIO_LATCH_READ(B) & ~CS_ADDRMASK) |
                  (device << CS_ADDRPOS));
}

void cs_init(void)
{
    cs_activate(CS_IDLE);
    GPIO_OUTPUT(B, CS_ADDRMASK);
}

#elif defined(__AVR_AVR128DB64__)

void cs_activate(chipsel_t device)
{
    /* Release the previous device before asserting another select line. */
    GPIO_SET(D, GPIO_PIN7 | GPIO_PIN6);
    GPIO_SET(A, GPIO_PIN7);
    switch (device) {
    case CS_IOX:
        GPIO_CLEAR(D, GPIO_PIN7);
        break;
    case CS_MMC:
        GPIO_CLEAR(A, GPIO_PIN7);
        break;
    case CS_RTC:
        GPIO_CLEAR(D, GPIO_PIN6);
        break;
    case CS_IDLE:
    default:
        break;
    }
}

void cs_init(void)
{
    cs_activate(CS_IDLE);
    GPIO_OUTPUT(D, GPIO_PIN7 | GPIO_PIN6);
    GPIO_OUTPUT(A, GPIO_PIN7);
}

#else
#error "z80ctrl chip select wiring supports ATmega1284P and AVR128DB64 only"
#endif
