/*
 * "Cooked" terminal mode functions are from libc-avr stdio demo
 * ----------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <joerg@FreeBSD.ORG> wrote this file.  As long as you retain this notice you
 * can do whatever you want with this stuff. If we meet some day, and you think
 * this stuff is worth it, you can buy me a beer in return.        Joerg Wunsch
 * ----------------------------------------------------------------------------
 */

/**
 * @file
 * @ingroup utilities
 * @brief Cooked terminal mode functions.
 */

#include <stdint.h>
#include <stdio.h>

#include "avr_uart.h"
#include "harvard.h"
#include "term.h"
#ifdef Z80CTRL_HOST
#include "console.h"
#endif

volatile bool term_cancelled;

/** @brief Consume Ctrl+C and leave other keystrokes in the console queue.
 * @param context Unused.
 * @param byte Newly received UART 0 byte.
 * @return One if the byte was Ctrl+C.
 */
static uint8_t cancel_output(void* context, uint8_t byte)
{
    (void)context;
    if (byte != ('C' & 0x1f))
        return 0;
    term_cancelled = true;
    return 1;
}

void term_watch_ctrl_c(bool enable)
{
    uart_set_rx_hook(enable ? cancel_output : NULL, NULL);
}

int term_wait_key(void)
{
    fflush(stdout);
#ifdef Z80CTRL_HOST
    if (!console_active) {
        int c = fgetc(stdin);
        if (c == EOF)
            return -1;
        if (c == ('c' & 0x1f)) {
            term_cancelled = true;
            return -1;
        }
        return c;
    }
#endif
    while (!term_cancelled && uart_testrx(0) == 0)
        ;
    if (term_cancelled)
        return -1;
    uint8_t c = uart_getc(0);
    if (c == ('c' & 0x1f)) {
        term_cancelled = true;
        return -1;
    }
    return c;
}

bool term_page(uint8_t* lines, uint8_t height)
{
    uint8_t limit = height > 1 ? height - 1 : 1;
    if (++(*lines) < limit)
        return true;
#ifdef __AVR__
    fputs_P(PSTR("-- more --"), stdout);
#else
    fputs("-- more --", stdout);
#endif
    int c = term_wait_key();
#ifdef __AVR__
    fputs_P(PSTR("\r          \r"), stdout);
#else
    fputs("\r          \r", stdout);
#endif
    if (c < 0 || c == 'q' || c == 'Q')
        return false;
    *lines = (c == '\r' || c == '\n') ? limit - 1 : 0;
    return true;
}

int term_putchar(char c, FILE* stream)
{

    if (c == '\n')
        term_putchar('\r', stream);
    uart_putc(0, c);

    return 0;
}

/** @brief Erase the last echoed character and move the edit cursor back.
 * @param stream Cooked stream for echo.
 * @param cp Cursor in a nonempty input line.
 */
static void term_erase_char(FILE* stream, char** cp)
{
    term_putchar('\b', stream);
    term_putchar(' ', stream);
    term_putchar('\b', stream);
    (*cp)--;
}

int term_readline(FILE* stream, char b[TERM_LINE_SIZE])
{
    /* A CRLF paste must not turn the LF into a blank line that cancels loadhex. */
    static bool after_cr;
    bool overflow = false;
    /* Current UART byte, edit cursor and Ctrl-R replay cursor. */
    uint8_t c;
    char *cp, *cp2;
    for (cp = b;;) {
        // block for character
        while (uart_testrx(0) == 0)
            ;
        c = uart_getc(0);
        if (after_cr && c == '\n') {
            after_cr = false;
            continue;
        }
        after_cr = c == '\r';
        if (after_cr)
            c = '\n';
        if (c == '\n') {
            term_putchar(c, stream);
            *cp = '\0';
            return overflow ? TERM_OVERFLOW : cp - b;
        }
        if (c == ('c' & 0x1f)) {
            term_cancelled = true;
            return -1;
        }
        if (overflow)
            continue;
        if (c == '\t')
            c = ' ';

        if ((c >= (uint8_t)' ' && c <= (uint8_t)'\x7e') || c >= (uint8_t)'\xa0') {
            if (cp == b + TERM_LINE_SIZE - 1) {
                overflow = true;
                term_putchar('\a', stream);
            } else {
                *cp++ = c;
                term_putchar(c, stream);
            }
            continue;
        }

        switch (c) {
        case '\b':
        case '\x7f':
            if (cp > b)
                term_erase_char(stream, &cp);
            break;

        case 'r' & 0x1f:
            term_putchar('\r', stream);
            for (cp2 = b; cp2 < cp; cp2++)
                term_putchar(*cp2, stream);
            break;

        case 'u' & 0x1f:
            while (cp > b)
                term_erase_char(stream, &cp);
            break;

        case 'w' & 0x1f:
            while (cp > b && cp[-1] != ' ')
                term_erase_char(stream, &cp);
            break;
        }
    }
}

int term_getchar(FILE* stream)
{
    /* Edited line with final LF and no NUL terminator. */
    static char b[TERM_LINE_SIZE];
    /* Next cooked character to return, or NULL while waiting for a new line. */
    static char* rxp;

    if (rxp == NULL) {
        int len = term_readline(stream, b);
        if (len < 0)
            return -1;
        b[len] = '\n';
        rxp = b;
    }
    uint8_t c = *rxp++;
    if (c == '\n')
        rxp = 0;

    return c;
}

#ifdef __AVR__
/** @brief AVR stdio stream shared by the three standard streams after term_init(). */
FILE term_stream = FDEV_SETUP_STREAM(term_putchar, term_getchar, _FDEV_SETUP_RW);

void term_init()
{
    uart_init(0, DEFAULT_BAUD);
    uart_init(1, DEFAULT_BAUD);
    stderr = stdout = stdin = &term_stream;
}
#endif
