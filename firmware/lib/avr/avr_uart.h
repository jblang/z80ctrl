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
 * @file avr_uart.h
 * @ingroup peripherals
 * @brief Interrupt-driven buffered serial ports.
 *
 * Channel 0 uses USART0 on the ATmega1284P and USART2 on the AVR128DB64.
 * Channel 1 uses USART1 on both. DB defaults are TX/RX on PF0/PF1 and
 * PC0/PC1 respectively. For another route, set AVR_UARTn_ROUTE,
 * AVR_UARTn_TX_PORT and AVR_UARTn_TX_PIN together for that channel.
 */
#ifndef AVR_UART_H
/** @brief Include guard for buffered USART operations. */
#define AVR_UART_H

#include <stdint.h>
#include <stdio.h>

#include "avr_flags.h"

#ifndef DEFAULT_BAUD
/** @brief Initial console and auxiliary serial bit rate unless overridden at build time. */
#define DEFAULT_BAUD 115200
#endif

#ifndef __AVR__
/** @brief RX ISR latch set when a UART0 byte matches watch_key. */
extern volatile uint8_t watch_flag;
#endif
/** @brief UART0 control code (0x01-0x1F or 0x7F), initially Ctrl+] (0x1D). Zero disables matching. */
extern volatile uint8_t watch_key;

/** Configure a channel and discard its queued RX and TX bytes on success.
 * @param uart Logical channel (0 or 1).
 * @param baud Requested bit rate. The backend accepts up to two percent error.
 * @return 1 on success, or 0 if the rate is invalid or unrepresentable.
 * On failure the channel continues at its previous rate with its queues intact.
 */
uint8_t uart_init(uint8_t uart, uint32_t baud);
/** @brief Read the requested baud rate last accepted by uart_init().
 * @param uart Logical channel 0 or 1.
 * @return Configured rate in bits per second, or zero before initialization.
 */
uint32_t uart_get_baud(uint8_t uart);
/** @brief Optional UART 0 interrupt consumer. Return nonzero to consume a byte
 * or zero to queue it normally. Keep work bounded and never block in the ISR.
 */
typedef uint8_t (*uart_rx_hook_t)(void* context, uint8_t byte);

/** @brief Atomically redirect incoming console bytes during foreground I/O.
 * @param hook Interrupt consumer, or NULL to restore normal buffering.
 * @param context Borrowed state, valid until the hook is removed. Access it
 * only from the hook while installed. Previously queued bytes stay queued.
 */
void uart_set_rx_hook(uart_rx_hook_t hook, void* context);

/** @brief Check the receive queue without consuming a byte.
 * @param uart Logical channel 0 or 1.
 * @return Number of queued receive bytes at the time of the read.
 */
uint16_t uart_testrx(uint8_t uart);
/** @brief Check the software transmit queue.
 * @param uart Logical channel 0 or 1.
 * @return Number of queued bytes excluding those already submitted to the USART.
 */
uint16_t uart_testtx(uint8_t uart);
/** @brief Check the space available in the software transmit queue.
 * @param uart Logical channel 0 or 1.
 * @return Number of additional bytes the queue can hold at the time of the read.
 */
uint16_t uart_txfree(uint8_t uart);
/** @brief Read the next queued byte without consuming it or waiting.
 * @param uart Logical channel 0 or 1.
 * @return Next byte, or zero if the receive queue is empty.
 */
uint8_t uart_peek(uint8_t uart);
/** @brief Consume one queued byte if available and return immediately.
 * @param uart Logical channel 0 or 1.
 * @return Next byte, or zero if the queue is empty. Test the queue first when a literal
 * zero matters.
 */
uint8_t uart_getc(uint8_t uart);
/** Queue one byte, blocking only while the software transmit queue is full.
 * Keep global interrupts enabled so a full queue can drain.
 * @param uart Logical channel (0 or 1).
 * @param d Byte to transmit.
 */
void uart_putc(uint8_t uart, uint8_t d);
/** Wait for both TX queues and the final stop bits on both channels.
 * Global interrupts must be enabled while queued bytes need servicing.
 */
void uart_flush(void);

#endif
