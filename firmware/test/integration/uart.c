#include <avr/io.h>
#include <stdlib.h>

#include "avr_uart.h"
#include "uart.h"

volatile uint8_t SREG;
volatile uint8_t UCSR0A, UCSR0B, UBRR0L, UBRR0H, UDR0;
volatile uint8_t UCSR1A, UCSR1B, UBRR1L, UBRR1H, UDR1;

/* Wrap the production enqueue operation to service TX immediately. */
static void enqueue_byte(uint8_t uart, uint8_t byte);
#define uart_putc enqueue_byte
#include "../../lib/avr/avr_uart.c"
#undef uart_putc

void host_uart_init(void)
{
    watch_key = 0;
    watch_flag = 0;
    if (!uart_init(0, DEFAULT_BAUD) || !uart_init(1, DEFAULT_BAUD))
        abort();
}

void host_uart_rx(uint8_t uart, uint8_t byte)
{
    if (uart == 1) {
        UDR1 = byte;
        USART1_RX_vect();
    } else {
        UDR0 = byte;
        USART0_RX_vect();
    }
}

void uart_putc(uint8_t uart, uint8_t byte)
{
    enqueue_byte(uart, byte);
    if (uart & 1) {
        USART1_UDRE_vect();
        UCSR1A |= 1 << TXC0;
        host_uart_rx(1, UDR1);
    } else {
        USART0_UDRE_vect();
        UCSR0A |= 1 << TXC0;
        host_uart_tx(UDR0);
    }
}
