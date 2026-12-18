#ifndef AVR_IO_H
#define AVR_IO_H
#include <stdint.h>
extern volatile uint8_t SREG;
#if defined(__AVR_ATmega1284P__)
extern volatile uint8_t UCSR0A, UCSR0B, UBRR0L, UBRR0H, UDR0;
extern volatile uint8_t UCSR1A, UCSR1B, UBRR1L, UBRR1H, UDR1;
#define RXEN0 0
#define TXEN0 1
#define RXCIE0 2
#define UDRIE0 3
#define U2X0 1
#define TXC0 6
#define USART0_RX_vect mock_usart0_rx
#define USART1_RX_vect mock_usart1_rx
#define USART0_UDRE_vect mock_usart0_udre
#define USART1_UDRE_vect mock_usart1_udre
#else
typedef struct {
    volatile uint8_t CTRLA, CTRLB, STATUS, TXDATAL, RXDATAL;
    volatile uint16_t BAUD;
} USART_t;
typedef struct { volatile uint8_t DIRSET; } mock_uart_port_t;
typedef struct { volatile uint8_t USARTROUTEA; } mock_uart_portmux_t;
extern volatile USART_t USART2, USART1;
extern mock_uart_port_t PORTF, PORTC;
extern mock_uart_portmux_t PORTMUX;
#define USART_RXEN_bm 0x01
#define USART_TXEN_bm 0x02
#define USART_RXCIE_bm 0x04
#define USART_DREIE_bm 0x08
#define USART_TXCIF_bm 0x40
#define PORTMUX_USART2_DEFAULT_gc 0x00
#define PORTMUX_USART1_DEFAULT_gc 0x00
#define PORTMUX_USART2_gm 0x0c
#define PORTMUX_USART1_gm 0x03
#define USART2_RXC_vect mock_usart2_rxc
#define USART1_RXC_vect mock_usart1_rxc
#define USART2_DRE_vect mock_usart2_dre
#define USART1_DRE_vect mock_usart1_dre
#endif
#endif
