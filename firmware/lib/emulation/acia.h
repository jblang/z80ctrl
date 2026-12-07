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
 * @file acia.h 6850 ACIA / Serial I/O emulation
 */

#ifndef EMULATION_ACIA_H
#define EMULATION_ACIA_H

#include <stdint.h>

#define ACIA_UART0      0
#define ACIA_UART1      1
#define ACIA_FILE       0xfe
#define ACIA_UNATTACHED 0xff

#define ACIA_OUTPUT     0
#define ACIA_INPUT      1

void acia_reset(void);
void acia_attach(uint8_t port, uint8_t dir, uint8_t mode, char* filename);
uint8_t acia_read(uint8_t port);
void acia_write(uint8_t port, uint8_t data);
uint8_t acia_status(uint8_t port);
void acia_control(uint8_t port, uint8_t data);
uint8_t acia_get_control(uint8_t port);
uint8_t acia_uart_status(uint8_t port);
void acia_uart_control(uint8_t port, uint8_t data);

#endif