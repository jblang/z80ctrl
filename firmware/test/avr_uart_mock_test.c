/* Host mock of the actual UART source. Run for classic and DB:
 * clang -std=c11 -O1 -g -fsanitize=address,undefined -D__AVR_ATmega1284P__ \
 *   -DF_CPU=20000000UL -Itest/avr_uart_mock test/avr_uart_mock_test.c \
 *   -o /tmp/avr-uart-test && /tmp/avr-uart-test
 * Repeat with -D__AVR_AVR128DB64__ in place of -D__AVR_ATmega1284P__.
 */
#include <assert.h>
#include <stdint.h>
#include <avr/io.h>
volatile uint8_t SREG;
#if defined(__AVR_ATmega1284P__)
volatile uint8_t UCSR0A, UCSR0B, UBRR0L, UBRR0H, UDR0;
volatile uint8_t UCSR1A, UCSR1B, UBRR1L, UBRR1H, UDR1;
#else
volatile USART_t USART2, USART1;
mock_uart_port_t PORTF, PORTC;
mock_uart_portmux_t PORTMUX;
#endif

#include "../lib/avr/avr_uart.c"

int main(void)
{
    SREG = 0;
    assert(uart_init(0, 115200) && uart_init(1, 115200));
    assert(SREG == 0);
    assert(!uart_init(0, 0));
    assert(!uart_init(0, 30000000));
#if defined(__AVR_ATmega1284P__)
    assert((UCSR0A & (1 << U2X0)) == 0); /* Normal speed meets tolerance. */
#else
    assert(USART2.BAUD == 694 && USART1.BAUD == 694);
    assert(PORTF.DIRSET == 1 && PORTC.DIRSET == 1);
#endif

    uart_putc(0, 'A');
    uart_putc(1, 'B');
    assert(SREG == 0);
    assert(uart_testtx(0) == 1 && uart_testtx(1) == 1);
    #if defined(__AVR_ATmega1284P__)
    mock_usart1_udre();
    assert(UDR1 == 'B');
    assert(!(UCSR1B & (1 << UDRIE0)));
    assert(UCSR0B & (1 << UDRIE0));
    #else
    mock_usart1_dre();
    assert(USART1.TXDATAL == 'B');
    assert(!(USART1.CTRLA & USART_DREIE_bm));
    assert(USART2.CTRLA & USART_DREIE_bm);
    #endif
    assert(uart_testtx(0) == 1 && uart_testtx(1) == 0);
    #if defined(__AVR_ATmega1284P__)
    mock_usart0_udre();
    assert(UDR0 == 'A' && uart_testtx(0) == 0);
    UCSR0A |= (1 << TXC0);
    UCSR1A |= (1 << TXC0);
    #else
    mock_usart2_dre();
    assert(USART2.TXDATAL == 'A' && uart_testtx(0) == 0);
    USART2.STATUS = USART_TXCIF_bm;
    USART1.STATUS = USART_TXCIF_bm;
    #endif
    uart_flush();
    assert(!tx_pending[0] && !tx_pending[1]);

    watch_key = 'x';
    #if defined(__AVR_ATmega1284P__)
    UDR0 = 'x';
    mock_usart0_rx();
    #else
    USART2.RXDATAL = 'x';
    mock_usart2_rxc();
    #endif
    assert(watch_flag && uart_testrx(0) == 1);
    assert(uart_peek(0) == 'x');
    assert(uart_getc(0) == 'x');
    assert(uart_testrx(0) == 0);

    SREG = 0x80;
    uart_putc(0, 'C');
    assert(SREG == 0x80);
    assert(!uart_init(0, 0) && uart_testtx(0) == 1);
    return 0;
}
