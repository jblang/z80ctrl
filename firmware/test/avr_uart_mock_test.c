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
#include "../lib/util/term.c"

static uint8_t capture(void* context, uint8_t byte)
{
    *(uint8_t*)context = byte;
    return byte != 0;
}

int main(void)
{
    SREG = 0;
    assert(uart_init(0, 115200) && uart_init(1, 115200));
    assert(SREG == 0);
    assert(!uart_init(0, 0));
    assert(!uart_init(0, 30000000));
    assert(uart_get_baud(0) == 115200 && uart_get_baud(1) == 115200);
#if defined(__AVR_ATmega1284P__)
    assert((UCSR0A & (1 << U2X0)) == 0); /* Normal speed meets tolerance. */
#else
    assert(USART2.BAUD == 694 && USART1.BAUD == 694);
    assert(PORTF.DIRSET == 1 && PORTC.DIRSET == 1);
#endif

    assert(uart_txfree(0) == UART_TX_BUFF && uart_txfree(1) == UART_TX_BUFF);
    uart_putc(0, 'A');
    uart_putc(1, 'B');
    assert(SREG == 0);
    assert(uart_testtx(0) == 1 && uart_testtx(1) == 1);
    assert(uart_txfree(0) == UART_TX_BUFF - 1 && uart_txfree(1) == UART_TX_BUFF - 1);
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
    assert(uart_txfree(1) == UART_TX_BUFF);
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

    for (uint8_t i = 0; i < UART_TX_BUFF; i++)
        uart_putc(0, (uint8_t)('0' + (i & 0x0F)));
    assert(uart_testtx(0) == UART_TX_BUFF && uart_txfree(0) == 0);
    for (uint8_t i = 0; i < UART_TX_BUFF; i++) {
        #if defined(__AVR_ATmega1284P__)
        mock_usart0_udre();
        assert(UDR0 == (uint8_t)('0' + (i & 0x0F)));
        #else
        mock_usart2_dre();
        assert(USART2.TXDATAL == (uint8_t)('0' + (i & 0x0F)));
        #endif
    }
    assert(uart_testtx(0) == 0 && uart_txfree(0) == UART_TX_BUFF);
    #if defined(__AVR_ATmega1284P__)
    UCSR0A |= (1 << TXC0);
    #else
    USART2.STATUS = USART_TXCIF_bm;
    #endif
    uart_flush();

    assert(watch_key == 0x1d);
    UART_RX(0) = 0x1d;
    UART_RX0_VECTOR();
    assert(watch_flag && uart_getc(0) == 0x1d);
    watch_flag = 0;
    watch_key = 0;
    UART_RX(0) = 0x1d;
    UART_RX0_VECTOR();
    assert(!watch_flag && uart_getc(0) == 0x1d);

    watch_key = 0x19;
    /* A guest may receive the console halt key as ordinary UART1 data. */
    UART_RX(1) = 0x19;
    UART_RX1_VECTOR();
    assert(!watch_flag && uart_testrx(1) == 1 && uart_getc(1) == 0x19);

    #if defined(__AVR_ATmega1284P__)
    UDR0 = 0x19;
    mock_usart0_rx();
    #else
    USART2.RXDATAL = 0x19;
    mock_usart2_rxc();
    #endif
    assert(watch_flag && uart_testrx(0) == 1);
    assert(uart_peek(0) == 0x19);
    assert(uart_getc(0) == 0x19);
    assert(uart_testrx(0) == 0);

    /* Only Ctrl+C on the console interrupts a listing. */
    term_watch_ctrl_c(true);
    UART_RX(1) = 3;
    UART_RX1_VECTOR();
    UART_RX(0) = 'x';
    UART_RX0_VECTOR();
    assert(!term_cancelled && uart_getc(1) == 3);
    UART_RX(0) = 3;
    UART_RX0_VECTOR();
    assert(term_cancelled && uart_testrx(0) == 1 && uart_getc(0) == 'x');
    term_watch_ctrl_c(false);
    term_cancelled = false;
    UART_RX(0) = 3;
    UART_RX0_VECTOR();
    assert(!term_cancelled && uart_getc(0) == 3);

    for (uint16_t i = 0; i < UART_RX_BUFF + 1; i++) {
        uint8_t b = (uint8_t)(i & 0xFF);
        #if defined(__AVR_ATmega1284P__)
        UDR0 = b;
        mock_usart0_rx();
        #else
        USART2.RXDATAL = b;
        mock_usart2_rxc();
        #endif
    }
    assert(uart_testrx(0) == UART_RX_BUFF);
    /* A full console FIFO must still allow an emergency stop. */
    watch_flag = 0;
    UART_RX(0) = 0x19;
    UART_RX0_VECTOR();
    assert(watch_flag && uart_testrx(0) == UART_RX_BUFF);
    for (uint16_t i = 0; i < UART_RX_BUFF; i++)
        assert(uart_getc(0) == (uint8_t)(i & 0xFF));
    assert(uart_testrx(0) == 0);

    SREG = 0x80;
    uint8_t received = 0;
    uart_set_rx_hook(capture, &received);
    assert(SREG == 0x80);
    UART_RX(0) = 42;
    UART_RX0_VECTOR();
    UART_RX(1) = 7;
    UART_RX1_VECTOR();
    assert(received == 42 && !uart_testrx(0) && uart_getc(1) == 7);
    UART_RX(0) = 0;
    UART_RX0_VECTOR();
    assert(received == 0 && uart_testrx(0) == 1);
    uart_set_rx_hook(NULL, NULL);
    UART_RX(0) = 1;
    UART_RX0_VECTOR();
    assert(received == 0 && uart_getc(0) == 0 && uart_getc(0) == 1);
    uart_putc(0, 'C');
    assert(SREG == 0x80);
    assert(!uart_init(0, 0) && uart_testtx(0) == 1);
    return 0;
}
