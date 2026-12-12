#ifndef HOST_INTEGRATION_UART_H
#define HOST_INTEGRATION_UART_H

#include <stdint.h>

/* Initialize both mock USARTs and clear the halt-key state. */
void host_uart_init(void);

/* Inject a received byte through the selected UART interrupt handler. */
void host_uart_rx(uint8_t uart, uint8_t byte);

/* The runner consumes UART0 output through this callback. */
void host_uart_tx(uint8_t byte);

#endif
