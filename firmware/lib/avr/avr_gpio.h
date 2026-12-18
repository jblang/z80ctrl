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
 * @file avr_gpio.h
 * @ingroup peripherals
 * @brief GPIO access on the ATmega1284P and AVR128DB64.
 *
 * Pass the port letter (for example, B) and a bit mask for pin operations.
 * GPIO_READ samples the input pins. GPIO_LATCH_READ reads the output latch.
 * On classic AVR the latch also enables input pull-ups. Use GPIO_PULLUP_ON
 * and GPIO_PULLUP_OFF for portable pull-up control. The DB backend uses
 * per-pin pull-up configuration and VPORT for direct port access.
 */

#ifndef AVR_GPIO_H
/** @brief Include guard for GPIO operations. */
#define AVR_GPIO_H

#include <avr/io.h>

/** @brief Bit mask for pin 0 of a port. */
#define GPIO_PIN0 (1 << 0)
/** @brief Bit mask for pin 1 of a port. */
#define GPIO_PIN1 (1 << 1)
/** @brief Bit mask for pin 2 of a port. */
#define GPIO_PIN2 (1 << 2)
/** @brief Bit mask for pin 3 of a port. */
#define GPIO_PIN3 (1 << 3)
/** @brief Bit mask for pin 4 of a port. */
#define GPIO_PIN4 (1 << 4)
/** @brief Bit mask for pin 5 of a port. */
#define GPIO_PIN5 (1 << 5)
/** @brief Bit mask for pin 6 of a port. */
#define GPIO_PIN6 (1 << 6)
/** @brief Bit mask for pin 7 of a port. */
#define GPIO_PIN7 (1 << 7)
/** @brief Mask selecting every pin of a port. */
#define GPIO_ALL 0xFF
/** @brief Mask selecting zero pins. */
#define GPIO_NONE 0x00

/*
Register concatenation macros with workaround for lack of argument prescan:
https://gcc.gnu.org/onlinedocs/gcc-13.2.0/cpp/Concatenation.html
https://gcc.gnu.org/onlinedocs/gcc-13.2.0/cpp/Argument-Prescan.html#Argument-Prescan
*/
/** @brief Form the classic direction-register name for port letter P. */
#define GPIO_DDR_P(P) DDR##P
/** @brief Form the classic input-register name for port letter P. */
#define GPIO_PIN_P(P) PIN##P
/** @brief Form the classic output-register or DB port-peripheral name for P. */
#define GPIO_PORT_P(P) PORT##P
/** @brief Form the DB virtual-port register block name for P. */
#define GPIO_VPORT_P(P) VPORT##P

#if defined(__AVR_ATmega1284P__)

/* The output latch also controls input pull-ups. */

/** @brief Configure the pins in mask V on port P as outputs. */
#define GPIO_OUTPUT(P, V)                                                                                      \
    ((__builtin_constant_p(V) && (uint8_t)(V) == GPIO_ALL) ? (GPIO_DDR_P(P) = GPIO_ALL) : (GPIO_DDR_P(P) |= (V)))
/** @brief Configure the pins in mask V on port P as inputs. */
#define GPIO_INPUT(P, V)                                                                                       \
    ((__builtin_constant_p(V) && (uint8_t)(V) == GPIO_ALL) ? (GPIO_DDR_P(P) = 0) : (GPIO_DDR_P(P) &= ~(V)))
/** @brief Replace the entire output latch on port P with byte V. */
#define GPIO_WRITE(P, V) GPIO_PORT_P(P) = (V)
/** @brief Set the latch bits selected by V on port P. */
#define GPIO_SET(P, V) GPIO_PORT_P(P) |= (V)
/** @brief Clear the latch bits selected by V on port P. */
#define GPIO_CLEAR(P, V) GPIO_PORT_P(P) &= ~(V)
/** @brief Toggle the latch bits selected by V on port P. */
#define GPIO_TOGGLE(P, V) GPIO_PIN_P(P) = (V)
/** @brief Sample the eight input pin levels on port P. */
#define GPIO_READ(P) GPIO_PIN_P(P)
/** @brief Read the eight output latch bits on port P. */
#define GPIO_LATCH_READ(P) GPIO_PORT_P(P)
/** @brief Enable pull-ups for the pins in mask V on port P. */
#define GPIO_PULLUP_ON(P, V) GPIO_PORT_P(P) |= (V)
/** @brief Disable pull-ups for the pins in mask V on port P. */
#define GPIO_PULLUP_OFF(P, V) GPIO_PORT_P(P) &= ~(V)

#elif defined(__AVR_AVR128DB64__)

/* AVR128DB has atomic port writes and a low-I/O VPORT mirror. */

/** @brief Configure the pins in mask V on port P as outputs. */
#define GPIO_OUTPUT(P, V) GPIO_PORT_P(P).DIRSET = (V)
/** @brief Configure the pins in mask V on port P as inputs. */
#define GPIO_INPUT(P, V) GPIO_PORT_P(P).DIRCLR = (V)
/** @brief Replace the entire output latch on port P with byte V. */
#define GPIO_WRITE(P, V) GPIO_VPORT_P(P).OUT = (V)
/** @brief Set the latch bits selected by V on port P. */
#define GPIO_SET(P, V) GPIO_PORT_P(P).OUTSET = (V)
/** @brief Clear the latch bits selected by V on port P. */
#define GPIO_CLEAR(P, V) GPIO_PORT_P(P).OUTCLR = (V)
/** @brief Toggle the latch bits selected by V on port P. */
#define GPIO_TOGGLE(P, V) GPIO_PORT_P(P).OUTTGL = (V)
/** @brief Sample the eight input pin levels on port P. */
#define GPIO_READ(P) (GPIO_VPORT_P(P).IN)
/** @brief Read the eight output latch bits on port P. */
#define GPIO_LATCH_READ(P) (GPIO_VPORT_P(P).OUT)

/** @brief Enable pull-ups for the pins in mask V on port P. */
#define GPIO_PULLUP_ON(P, V)                         \
    do {                                             \
        GPIO_PORT_P(P).PINCONFIG = PORT_PULLUPEN_bm; \
        GPIO_PORT_P(P).PINCTRLSET = (V);             \
    } while (0)
/** @brief Disable pull-ups for the pins in mask V on port P. */
#define GPIO_PULLUP_OFF(P, V)                        \
    do {                                             \
        GPIO_PORT_P(P).PINCONFIG = PORT_PULLUPEN_bm; \
        GPIO_PORT_P(P).PINCTRLCLR = (V);             \
    } while (0)

#else
#error "GPIO supports ATmega1284P and AVR128DB64 only"

#endif

#endif
