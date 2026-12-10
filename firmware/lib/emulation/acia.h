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
 * @ingroup guest
 * @brief ACIA status and control and direct UART adapters.
 */

#ifndef EMULATION_ACIA_H
/** @brief Include guard for the virtual serial interfaces. */
#define EMULATION_ACIA_H

#include <stdint.h>

/** @brief Attach the endpoint to AVR UART0. */
#define ACIA_UART0      0
/** @brief Attach the endpoint to AVR UART1. */
#define ACIA_UART1      1
/** @brief Attach the endpoint to a FAT file. */
#define ACIA_FILE       0xfe
/** @brief Disable the endpoint. */
#define ACIA_UNATTACHED 0xff

/** @brief Select the guest transmit endpoint. */
#define ACIA_OUTPUT     0
/** @brief Select the guest receive endpoint. */
#define ACIA_INPUT      1

/** @brief Clear both 6850 control bytes while keeping the serial attachments. */
void acia_reset(void);
/** @brief Route one direction of a virtual serial interface.
 * Closes the old file attachment before switching. A failed open leaves
 * the selected direction unattached.
 * @param port Virtual unit 0 or 1.
 * @param dir ACIA_INPUT or ACIA_OUTPUT.
 * @param mode ACIA_UART0, ACIA_UART1, ACIA_FILE, or ACIA_UNATTACHED.
 * @param filename FAT path used when mode is ACIA_FILE.
 */
void acia_attach(uint8_t port, uint8_t dir, uint8_t mode, char* filename);
/** @brief Read from the selected virtual unit's input endpoint.
 * UART input returns immediately. Poll the matching status to distinguish
 * an empty receive queue from a received zero byte.
 * @param port Virtual unit 0 or 1.
 * @return Input byte, 1Ah at file EOF, or zero for an empty UART queue,
 * a file read error, an invalid unit, or an unattached input.
 */
uint8_t acia_read(uint8_t port);
/** @brief Send a byte to the selected virtual unit's output endpoint.
 * UART output can block for FIFO space. File write errors are logged.
 * @param port Virtual unit 0 or 1.
 * @param data Byte to send. An unattached output discards it.
 */
void acia_write(uint8_t port, uint8_t data);
/** @brief Read emulated 6850 status.
 *
 * - TDRE reports transmit FIFO space.
 * - Deasserting RTS suppresses RX-ready.
 * - RomWBW probes with master reset (0x03), then control 0x02, and expects
 *   (status & 0x0E) == 0x02 on a ready UART.
 * @param port Emulated ACIA 0 or 1.
 * @return Zero in master reset or for an invalid port. Otherwise bit 0
 * indicates RX-ready, bit 1 TX-ready, and bit 7 an enabled RX interrupt.
 * @ingroup guest
 */
uint8_t acia_status(uint8_t port);
/** @brief Store a 6850 control byte for subsequent status reads.
 * @param port Virtual unit 0 or 1. Other units are ignored.
 * @param data Control byte, including the master reset, RTS, and RX IRQ bits.
 */
void acia_control(uint8_t port, uint8_t data);
/** @brief Read the latched 6850 control register.
 * @param port Virtual unit 0 or 1.
 * @return Stored control byte, or zero for an invalid unit.
 */
uint8_t acia_get_control(uint8_t port);
/** @brief Report raw buffered UART status for the attached endpoints.
 * @param port Virtual unit 0 or 1.
 * @return Bit 0 for RX ready, bit 1 for TX FIFO space, and bit 2 for an
 * empty TX queue. File endpoints report input ready or output ready and idle.
 */
uint8_t acia_uart_status(uint8_t port);
/** @brief Apply raw UART control to the unit's input.
 * @param port Virtual unit 0 or 1.
 * @param data Bit 0 discards queued UART RX bytes. File input is preserved.
 */
void acia_uart_control(uint8_t port, uint8_t data);

#endif
