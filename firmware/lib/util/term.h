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
 * @ingroup utilities
 * @brief Line-edited console input and CRLF output on UART 0.
 *
 * term_init() connects the standard streams to this console. Use its
 * callbacks from foreground code with UART interrupts enabled.
 *
 * Input is echoed and collected until CR or LF. The shared 80-byte buffer
 * holds 79 characters and a final LF. Later reads consume that buffered line.
 *
 * | Key | Effect during line entry |
 * | --- | --- |
 * | CR or LF | Finish the line with LF |
 * | Backspace or Delete | Erase the previous character |
 * | Ctrl-U | Erase the entire line |
 * | Ctrl-W | Erase back to the preceding space |
 * | Ctrl-R | Reprint the current line |
 * | Tab | Insert one space |
 * | Ctrl-C | Abort with an error |
 *
 * Output expands LF to CRLF and may wait for UART transmit space.
 */

#ifndef HARDWARE_TERM_H
/** @brief Include guard for the cooked terminal interface. */
#define HARDWARE_TERM_H
#include <stdbool.h>
#include <stdio.h>

/** @brief Set on Ctrl+C during a cancellable listing. Clear at the monitor prompt. */
extern volatile bool term_cancelled;
/** @brief Let the UART 0 receive interrupt consume Ctrl+C during long listings.
 * @param enable Install the Ctrl+C hook on entry or remove it on return.
 * Only use while the monitor owns the console and no transfer hook is active.
 */
void term_watch_ctrl_c(bool enable);

/** @brief Write one byte to the UART 0 console, expanding LF to CRLF.
 * @param c Byte to write.
 * @param stream Stream supplied by avr-libc to the callback.
 * @return Zero after queuing the output. May wait for UART transmit space.
 */
int term_putchar(char c, FILE* stream);
/** @brief Read one byte from the cooked UART 0 console.
 * Waits for a complete line when the shared input buffer is empty.
 * See the file overview for editing keys and interrupt requirements.
 * @param stream Stream used for local echo.
 * @return An unsigned byte as int, or -1 when Ctrl-C aborts line entry.
 */
int term_getchar(FILE* stream);
/** @brief Initialize both UARTs at DEFAULT_BAUD and connect stdin, stdout, and stderr to the cooked UART 0 stream.
 */
void term_init();
#endif
