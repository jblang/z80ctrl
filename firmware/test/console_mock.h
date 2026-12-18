#pragma once

/* Feed pasted lines through the actual console editor, discarding local echo. */
#include <assert.h>
#include "avr_uart.h"

static const char* console;

uint16_t uart_testrx(uint8_t uart)
{
    assert(uart == 0 && console && *console);
    return 1;
}

uint8_t uart_getc(uint8_t uart)
{
    assert(uart == 0);
    return *console++;
}

void uart_putc(uint8_t uart, uint8_t byte)
{
    assert(uart == 0);
    (void)byte;
}
