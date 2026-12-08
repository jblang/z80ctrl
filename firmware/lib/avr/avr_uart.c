/*
/  UART FIFO implementation is from the FatFS AVR sample code
/  Copyright (C) 2016, ChaN, all right reserved.
/  Copyright (C) 2018-2024 J.B. Langston
/
/  Modified by J.B. Langston to support multiple UARTs and modern AVRs.
/
/ * This software is a free software and there is NO WARRANTY.
/ * No restriction on use. You can use, modify and redistribute it for
/   any purpose as you like UNDER YOUR RESPONSIBILITY.
/ * Redistributions of source code must retain the above copyright notice.
*/

/** @file avr_uart.c Interrupt-driven buffered UART driver */

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdint.h>

#include "avr_atomic.h"
#include "avr_uart.h"

volatile uint8_t watch_flag;
volatile uint8_t watch_key;

#define UART_RX_BUFF 128
#define UART_TX_BUFF 64
#define BAUD_TOL_PCT 2

_Static_assert(UART_RX_BUFF <= 128 && (UART_RX_BUFF & (UART_RX_BUFF - 1)) == 0,
               "UART_RX_BUFF must be a power of 2 <= 128");
_Static_assert(UART_TX_BUFF <= 128 && (UART_TX_BUFF & (UART_TX_BUFF - 1)) == 0,
               "UART_TX_BUFF must be a power of 2 <= 128");
_Static_assert(F_CPU > 0 && F_CPU <= UINT32_MAX / 20,
               "UART setup requires a 32-bit clock calculation");

#define DEFINE_FIFO(type_name, fn_prefix, cap)                   \
    typedef struct                                               \
    {                                                            \
        uint8_t wi, ri, ct;                                      \
        uint8_t buff[cap];                                       \
    } type_name;                                                 \
    static inline void fn_prefix##_reset(volatile type_name* f)  \
    {                                                            \
        f->ct = f->ri = f->wi = 0;                               \
    }                                                            \
    static inline void fn_prefix##_push(volatile type_name* f, uint8_t d) \
    {                                                            \
        uint8_t i = f->wi;                                       \
        f->buff[i] = d;                                          \
        f->wi = (i + 1) & ((cap) - 1);                           \
        f->ct++;                                                 \
    }                                                            \
    static inline uint8_t fn_prefix##_pop(volatile type_name* f) \
    {                                                            \
        uint8_t i = f->ri;                                       \
        uint8_t d = f->buff[i];                                  \
        f->ri = (i + 1) & ((cap) - 1);                           \
        f->ct--;                                                 \
        return d;                                                \
    }

DEFINE_FIFO(RX_FIFO, rxfifo, UART_RX_BUFF)
DEFINE_FIFO(TX_FIFO, txfifo, UART_TX_BUFF)

static volatile RX_FIFO RxFifo[2];
static volatile TX_FIFO TxFifo[2];
static uint32_t configured_baud[2];
/* TXC is undefined until a frame has been submitted. */
static volatile uint8_t tx_pending[2];

#if defined(__AVR_ATmega1284P__)

static volatile uint8_t *const CTRLA[] = {&UCSR0A, &UCSR1A};
static volatile uint8_t *const CTRLB[] = {&UCSR0B, &UCSR1B};
static volatile uint8_t *const BAUDL[] = {&UBRR0L, &UBRR1L};
static volatile uint8_t *const BAUDH[] = {&UBRR0H, &UBRR1H};
static volatile uint8_t *const DATA[] = {&UDR0, &UDR1};

#define UART_ENABLE_RXTX(n) (*CTRLB[n] |= (1 << RXEN0) | (1 << TXEN0))
#define UART_DISABLE_RXTX(n) (*CTRLB[n] &= ~((1 << RXEN0) | (1 << TXEN0)))
#define UART_ENABLE_RXINT(n) (*CTRLB[n] |= (1 << RXCIE0))
#define UART_DISABLE_RXINT(n) (*CTRLB[n] &= ~(1 << RXCIE0))
#define UART_ENABLE_TXINT(n) (*CTRLB[n] |= (1 << UDRIE0))
#define UART_DISABLE_TXINT(n) (*CTRLB[n] &= ~(1 << UDRIE0))
#define UART_CLEAR_TXC(n) (*CTRLA[n] |= (1 << TXC0))
#define UART_TXC(n) (*CTRLA[n] & (1 << TXC0))
#define UART_TX(n, d) (*DATA[n] = (d))
#define UART_RX(n) (*DATA[n])

#define UART_RX0_VECTOR USART0_RX_vect
#define UART_TX0_VECTOR USART0_UDRE_vect
#define UART_RX1_VECTOR USART1_RX_vect
#define UART_TX1_VECTOR USART1_UDRE_vect

typedef struct {
    uint16_t register_value;
    uint8_t double_speed;
} baud_config_t;

static uint8_t classic_baud_candidate(uint32_t baud, uint8_t factor,
                                      uint16_t *value, uint32_t *error_ppm)
{
    if (baud > 2UL * F_CPU / factor)
        return 0;
    uint32_t scaled_baud = baud * factor;
    uint32_t divisor = (F_CPU + scaled_baud / 2) / scaled_baud;
    if (divisor < 1 || divisor > 4096)
        return 0;

    uint32_t target_clock = scaled_baud * divisor;
    uint32_t difference = target_clock > F_CPU ? target_clock - F_CPU : F_CPU - target_clock;
    if (difference > target_clock / (100 / BAUD_TOL_PCT))
        return 0;

    *value = divisor - 1;
    uint32_t clock_thousands = target_clock / 1000UL;
    *error_ppm = difference * 1000UL / (clock_thousands ? clock_thousands : 1);
    return 1;
}

static uint8_t uart_baud_config(uint32_t baud, baud_config_t *config)
{
    uint16_t normal = 0, fast = 0;
    uint32_t normal_error = 0, fast_error = 0;
    uint8_t normal_ok, fast_ok;
    if (baud == 0)
        return 0;

    normal_ok = classic_baud_candidate(baud, 16, &normal, &normal_error);
    fast_ok = classic_baud_candidate(baud, 8, &fast, &fast_error);
    if (!normal_ok && !fast_ok)
        return 0;

    config->double_speed = fast_ok && (!normal_ok || fast_error < normal_error);
    config->register_value = config->double_speed ? fast : normal;
    return 1;
}

static void uart_apply_baud(uint8_t n, const baud_config_t *config)
{
    if (config->double_speed)
        *CTRLA[n] |= (1 << U2X0);
    else
        *CTRLA[n] &= ~(1 << U2X0);
    *BAUDH[n] = config->register_value >> 8;
    *BAUDL[n] = config->register_value;
}

static void uart_configure_pins(uint8_t n) { (void)n; }

#elif defined(__AVR_AVR128DB64__)

/* Logical channel 0 is USART2; logical channel 1 is USART1. The defaults
 * select the documented PORTMUX routes (PF0/PF1 and PC0/PC1). A board using
 * alternate routing must override both its route and TX port/pin macros. */
#ifndef AVR_UART0_ROUTE
#define AVR_UART0_ROUTE PORTMUX_USART2_DEFAULT_gc
#endif
#ifndef AVR_UART0_TX_PORT
#define AVR_UART0_TX_PORT PORTF
#endif
#ifndef AVR_UART0_TX_PIN
#define AVR_UART0_TX_PIN 0
#endif
#ifndef AVR_UART1_ROUTE
#define AVR_UART1_ROUTE PORTMUX_USART1_DEFAULT_gc
#endif
#ifndef AVR_UART1_TX_PORT
#define AVR_UART1_TX_PORT PORTC
#endif
#ifndef AVR_UART1_TX_PIN
#define AVR_UART1_TX_PIN 0
#endif

static volatile USART_t *const USART[] = {&USART2, &USART1};
#define UART_ENABLE_RXTX(n) (USART[n]->CTRLB |= USART_RXEN_bm | USART_TXEN_bm)
#define UART_DISABLE_RXTX(n) (USART[n]->CTRLB &= ~(USART_RXEN_bm | USART_TXEN_bm))
#define UART_ENABLE_RXINT(n) (USART[n]->CTRLA |= USART_RXCIE_bm)
#define UART_DISABLE_RXINT(n) (USART[n]->CTRLA &= ~USART_RXCIE_bm)
#define UART_ENABLE_TXINT(n) (USART[n]->CTRLA |= USART_DREIE_bm)
#define UART_DISABLE_TXINT(n) (USART[n]->CTRLA &= ~USART_DREIE_bm)
#define UART_CLEAR_TXC(n) (USART[n]->STATUS = USART_TXCIF_bm)
#define UART_TXC(n) (USART[n]->STATUS & USART_TXCIF_bm)
#define UART_TX(n, d) (USART[n]->TXDATAL = (d))
#define UART_RX(n) (USART[n]->RXDATAL)

#define UART_RX0_VECTOR USART2_RXC_vect
#define UART_TX0_VECTOR USART2_DRE_vect
#define UART_RX1_VECTOR USART1_RXC_vect
#define UART_TX1_VECTOR USART1_DRE_vect

typedef uint16_t baud_config_t;

static uint8_t uart_baud_config(uint32_t baud, baud_config_t *config)
{
    if (baud == 0 || baud > F_CPU / 8UL)
        return 0;

    /* BAUD = 64 * F_CPU / (16 * baud), rounded to nearest. */
    uint32_t scaled = 4UL * F_CPU;
    uint32_t value = (scaled + baud / 2) / baud;
    if (value == 0 || value > UINT16_MAX)
        return 0;
    uint32_t target_clock = baud * value;
    uint32_t difference = target_clock > scaled ? target_clock - scaled : scaled - target_clock;
    if (difference > target_clock / (100 / BAUD_TOL_PCT))
        return 0;
    *config = value;
    return 1;
}

static void uart_apply_baud(uint8_t n, const baud_config_t *config)
{
    USART[n]->BAUD = *config;
}

static void uart_configure_pins(uint8_t n)
{
    if (n == 0) {
        PORTMUX.USARTROUTEA = (PORTMUX.USARTROUTEA & ~PORTMUX_USART2_gm) | AVR_UART0_ROUTE;
        AVR_UART0_TX_PORT.DIRSET = (1 << AVR_UART0_TX_PIN);
    } else {
        PORTMUX.USARTROUTEA = (PORTMUX.USARTROUTEA & ~PORTMUX_USART1_gm) | AVR_UART1_ROUTE;
        AVR_UART1_TX_PORT.DIRSET = (1 << AVR_UART1_TX_PIN);
    }
}

#else
#error "UART backend supports ATmega1284P and AVR128DB64 only"
#endif

/* Invalid baud rates leave the current UART configuration and FIFO intact. */
uint8_t uart_init(uint8_t uart, uint32_t baud)
{
    baud_config_t config;
    uart &= 1;
    if (!uart_baud_config(baud, &config))
        return 0;

    AVR_ATOMIC_BLOCK {
        UART_DISABLE_RXINT(uart);
        UART_DISABLE_TXINT(uart);
        UART_DISABLE_RXTX(uart);

        rxfifo_reset(&RxFifo[uart]);
        txfifo_reset(&TxFifo[uart]);
        tx_pending[uart] = 0;

        uart_configure_pins(uart);
        uart_apply_baud(uart, &config);
        configured_baud[uart] = baud;
        UART_ENABLE_RXINT(uart);
        UART_ENABLE_RXTX(uart);
    }
    return 1;
}

uint32_t uart_get_baud(uint8_t uart)
{
    return configured_baud[uart & 1];
}

uint16_t uart_testrx(uint8_t uart)
{
    return RxFifo[uart & 1].ct;
}

uint8_t uart_getc(uint8_t uart)
{
    uart &= 1;
    if (RxFifo[uart].ct == 0)
        return 0;

    uint8_t d;
    AVR_ATOMIC_BLOCK {
        d = rxfifo_pop(&RxFifo[uart]);
    }
    return d;
}

uint8_t uart_peek(uint8_t uart)
{
    uart &= 1;
    if (RxFifo[uart].ct == 0)
        return 0;
    return RxFifo[uart].buff[RxFifo[uart].ri];
}

uint16_t uart_testtx(uint8_t uart)
{
    return TxFifo[uart & 1].ct;
}

uint16_t uart_txfree(uint8_t uart)
{
    uint8_t ct = TxFifo[uart & 1].ct;
    return ct < UART_TX_BUFF ? (uint16_t)(UART_TX_BUFF - ct) : 0;
}

/* Wait for the final stop bit on both channels. Requires interrupts enabled
 * while queued data remains, as uart_putc uses interrupt-driven output. */
void uart_flush(void)
{
    for (uint8_t n = 0; n < 2; n++) {
        while (TxFifo[n].ct)
            ;
        if (tx_pending[n]) {
            while (!UART_TXC(n))
                ;
            tx_pending[n] = 0;
        }
    }
}

void uart_putc(uint8_t uart, uint8_t d)
{
    uart &= 1;
    while (TxFifo[uart].ct >= UART_TX_BUFF)
        ;

    AVR_ATOMIC_BLOCK {
        txfifo_push(&TxFifo[uart], d);
        UART_ENABLE_TXINT(uart);
    }
}

static void uart_rx_next(uint8_t uart)
{
    uint8_t d = UART_RX(uart);
    if (watch_key && d == watch_key)
        watch_flag = 1;
    if (RxFifo[uart].ct < UART_RX_BUFF)
        rxfifo_push(&RxFifo[uart], d);
}

ISR(UART_RX0_VECTOR) { uart_rx_next(0); }
ISR(UART_RX1_VECTOR) { uart_rx_next(1); }

static void uart_tx_next(uint8_t uart)
{
    if (TxFifo[uart].ct) {
        uint8_t d = txfifo_pop(&TxFifo[uart]);
        UART_CLEAR_TXC(uart);
        tx_pending[uart] = 1;
        UART_TX(uart, d);
    }
    if (TxFifo[uart].ct == 0)
        UART_DISABLE_TXINT(uart);
}

ISR(UART_TX0_VECTOR) { uart_tx_next(0); }
ISR(UART_TX1_VECTOR) { uart_tx_next(1); }
