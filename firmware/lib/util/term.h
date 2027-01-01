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
 * The prompt, console HEX input and stdio all accept 79 characters per
 * line. An overlong line is discarded through its line ending.
 *
 * | Key | Effect during line entry |
 * | --- | --- |
 * | CR, LF or CRLF | Finish one line |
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

/** @brief Console line capacity including the final LF or NUL. */
#define TERM_LINE_SIZE 80
/** @brief The editor discarded an overlong line. */
#define TERM_OVERFLOW (-2)

/** @brief Set on Ctrl+C during a cancellable listing. Clear at the monitor prompt. */
extern volatile bool term_cancelled;
/** @brief Let the UART 0 receive interrupt consume Ctrl+C during long listings.
 * @param enable Install the Ctrl+C hook on entry or remove it on return.
 * Only use while the monitor owns the console and no transfer hook is active.
 */
void term_watch_ctrl_c(bool enable);
/** @brief Flush stdout and wait for a single console keypress.
 * @return Unsigned byte value, or -1 on Ctrl+C or host EOF.
 */
int term_wait_key(void);
/** @brief Advance a line counter and pause for a keypress at the screen limit.
 * Displays `-- more --` and clears it after the keypress. Enter advances one
 * line, `q`/`Q` or Ctrl+C stops paging, and any other key advances a page.
 * @param[in,out] lines Printed lines since the last pause.
 * @param height Configured terminal height in rows.
 * @return True to continue output, or false to stop.
 */
bool term_page(uint8_t* lines, uint8_t height);

/** @brief Write one byte to the UART 0 console, expanding LF to CRLF.
 * @param c Byte to write.
 * @param stream Stream supplied by avr-libc to the callback.
 * @return Zero after queuing the output. May wait for UART transmit space.
 */
int term_putchar(char c, FILE* stream);
/** @brief Edit a console line directly in the caller's buffer.
 * @param stream Stream used for local echo. Finish any pending stdio line first.
 * @param[out] b Edited text without the line ending. On overflow only the
 * prefix is available for diagnostics. Never execute it.
 * @return Text length, -1 on Ctrl-C, or TERM_OVERFLOW for a discarded line.
 */
int term_readline(FILE* stream, char b[TERM_LINE_SIZE]);
/** @brief Read one byte from the cooked UART 0 console.
 * Waits for a complete line when the shared input buffer is empty.
 * See the file overview for editing keys and interrupt requirements.
 * @param stream Stream used for local echo.
 * @return An unsigned byte as int, or -1 on Ctrl-C or an overlong line.
 */
int term_getchar(FILE* stream);
/** @brief Initialize both UARTs at DEFAULT_BAUD and connect stdin, stdout, and stderr to the cooked UART 0 stream.
 */
void term_init();
#endif
