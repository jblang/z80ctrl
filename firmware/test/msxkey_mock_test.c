#include <assert.h>
#include <stdint.h>

#include "avr_uart.h"
#include "msxkey.h"

static const uint8_t input[] = { 'a', 'A', 0x02, 0x01 };
static unsigned pos;

uint16_t uart_testrx(uint8_t uart)
{
    assert(uart == 0);
    return sizeof input - pos;
}

uint8_t uart_peek(uint8_t uart)
{
    assert(uart_testrx(uart));
    return input[pos];
}

uint8_t uart_getc(uint8_t uart)
{
    uint8_t c = uart_peek(uart);
    ++pos;
    return c;
}

/** @brief Select a matrix row and read its active-low columns. */
static uint8_t scan(uint8_t row)
{
    msxkey_setrow(row);
    return msxkey_scanrow();
}

int main(void)
{
    /* Only the low nibble selects a row. A different row leaves 'a' queued. */
    assert(scan(3) == 0xff && pos == 0);
    assert(scan(0xf2) == 0xbf && pos == 1);

    /* Uppercase A and Ctrl-C stay queued until the second modifier scan. */
    assert(scan(2) == 0xff);
    assert(scan(6) == 0xfe && scan(2) == 0xbf && pos == 1);
    assert(scan(6) == 0xfe && pos == 2);
    assert(scan(6) == 0xfd && scan(3) == 0xfe && pos == 2);
    assert(scan(6) == 0xfd && pos == 3);

    /* Discard an unmapped byte, then leave the empty queue alone. */
    assert(scan(0) == 0xff && pos == sizeof input);
    assert(scan(0) == 0xff);
    return 0;
}
