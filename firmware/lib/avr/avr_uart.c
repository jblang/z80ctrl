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

/**
 * @file
 * @ingroup peripherals
 * @brief UART backends, interrupt handlers, and serial queues.
 */

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdint.h>

#include "avr_atomic.h"
#include "avr_uart.h"

#ifndef __AVR__
volatile uint8_t watch_flag;
#endif
volatile uint8_t watch_key = 0x1d; /* Ctrl+] */

/** @brief Receive queue capacity in bytes per logical channel. */
#define UART_RX_BUFF 128
/** @brief Transmit queue capacity in bytes per logical channel. */
#define UART_TX_BUFF 64
/** @brief Largest accepted baud-rate error as a percentage of the request. */
#define BAUD_TOL_PCT 2

_Static_assert(UART_RX_BUFF <= 128 && (UART_RX_BUFF & (UART_RX_BUFF - 1)) == 0,
               "UART_RX_BUFF must be a power of 2 <= 128");
_Static_assert(UART_TX_BUFF <= 128 && (UART_TX_BUFF & (UART_TX_BUFF - 1)) == 0,
               "UART_TX_BUFF must be a power of 2 <= 128");
_Static_assert(F_CPU > 0 && F_CPU <= UINT32_MAX / 20,
               "UART setup requires a 32-bit clock calculation");

/** @brief Generate queue storage and index operations for one direction.
 * @param type_name Generated FIFO type.
 * @param fn_prefix Prefix for reset, push and pop helpers.
 * @param cap Power-of-two byte capacity. Must be at most 128.
 *
 * wi and ri index the next write and read, and ct counts queued bytes in
 * buff. Each helper receives the FIFO through f. Push uses d for the new
 * byte and i for its write index. Pop uses i for the read index and d
 * for the byte it returns. The caller serializes changes to shared state.
 */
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

/** @brief Per-channel receive queues filled by the RX interrupt. */
static volatile RX_FIFO RxFifo[2];
/** @brief Per-channel transmit queues drained by the data-register-empty interrupt. */
static volatile TX_FIFO TxFifo[2];
/** @brief Last requested baud accepted for each logical channel. */
static uint32_t configured_baud[2];
/* TXC is undefined until a frame has been submitted. */
/** @brief Whether the TX ISR submitted a byte whose completion can be awaited. */
static volatile uint8_t tx_pending[2];

#if defined(__AVR_ATmega1284P__)

/** @brief Classic USART status and mode register pointers by logical channel. */
static volatile uint8_t *const CTRLA[] = {&UCSR0A, &UCSR1A};
/** @brief Classic USART enable and interrupt register pointers by logical channel. */
static volatile uint8_t *const CTRLB[] = {&UCSR0B, &UCSR1B};
/** @brief Low byte of the classic baud divisor register for each channel. */
static volatile uint8_t *const BAUDL[] = {&UBRR0L, &UBRR1L};
/** @brief High byte of the classic baud divisor register for each channel. */
static volatile uint8_t *const BAUDH[] = {&UBRR0H, &UBRR1H};
/** @brief Classic transmit and receive data register pointers by channel. */
static volatile uint8_t *const DATA[] = {&UDR0, &UDR1};

/** @brief Enable receiver and transmitter for logical channel n. */
#define UART_ENABLE_RXTX(n) (*CTRLB[n] |= (1 << RXEN0) | (1 << TXEN0))
/** @brief Disable receiver and transmitter for logical channel n. */
#define UART_DISABLE_RXTX(n) (*CTRLB[n] &= ~((1 << RXEN0) | (1 << TXEN0)))
/** @brief Enable the receive-complete interrupt for channel n. */
#define UART_ENABLE_RXINT(n) (*CTRLB[n] |= (1 << RXCIE0))
/** @brief Disable the receive-complete interrupt for channel n. */
#define UART_DISABLE_RXINT(n) (*CTRLB[n] &= ~(1 << RXCIE0))
/** @brief Enable the transmit data-register-empty interrupt for channel n. */
#define UART_ENABLE_TXINT(n) (*CTRLB[n] |= (1 << UDRIE0))
/** @brief Disable the transmit data-register-empty interrupt for channel n. */
#define UART_DISABLE_TXINT(n) (*CTRLB[n] &= ~(1 << UDRIE0))
/** @brief Clear the hardware transmit-complete flag for channel n. */
#define UART_CLEAR_TXC(n) (*CTRLA[n] |= (1 << TXC0))
/** @brief Test the hardware transmit-complete flag for channel n. */
#define UART_TXC(n) (*CTRLA[n] & (1 << TXC0))
/** @brief Submit byte d to the hardware transmitter for channel n. */
#define UART_TX(n, d) (*DATA[n] = (d))
/** @brief Read the byte in the hardware receive register for channel n. */
#define UART_RX(n) (*DATA[n])

/** @brief Receive-complete vector for logical channel 0. */
#define UART_RX0_VECTOR USART0_RX_vect
/** @brief Data-register-empty vector for logical channel 0. */
#define UART_TX0_VECTOR USART0_UDRE_vect
/** @brief Receive-complete vector for logical channel 1. */
#define UART_RX1_VECTOR USART1_RX_vect
/** @brief Data-register-empty vector for logical channel 1. */
#define UART_TX1_VECTOR USART1_UDRE_vect

/** @brief Classic USART configuration selected for a requested baud rate. */
typedef struct {
    uint16_t register_value; /**< Divisor minus one for the UBRR register. */
    uint8_t double_speed;    /**< Whether to use eight-times oversampling through U2X. */
} baud_config_t;

/** @brief Evaluate one oversampling mode against the baud error limit.
 * @param baud Positive requested bit rate.
 * @param factor Oversampling factor, 16 or 8.
 * @param value Candidate UBRR value on success.
 * @param error_ppm Approximate rate error used to choose a candidate.
 * @return One for an accepted configuration, otherwise zero.
 */
static uint8_t classic_baud_candidate(uint32_t baud, uint8_t factor,
                                      uint16_t *value, uint32_t *error_ppm)
{
    if (baud > 2UL * F_CPU / factor)
        return 0;
    /* Requested rate times oversampling factor. */
    uint32_t scaled_baud = baud * factor;
    /* Nearest integral clock divisor, before subtracting one. */
    uint32_t divisor = (F_CPU + scaled_baud / 2) / scaled_baud;
    if (divisor < 1 || divisor > 4096)
        return 0;

    /* Clock implied by the candidate divisor and requested bits per second. */
    uint32_t target_clock = scaled_baud * divisor;
    /* Absolute difference from the required clock. */
    uint32_t difference = target_clock > F_CPU ? target_clock - F_CPU : F_CPU - target_clock;
    if (difference > target_clock / (100 / BAUD_TOL_PCT))
        return 0;

    *value = divisor - 1;
    /* Scaled denominator for the error comparison in parts per million. */
    uint32_t clock_thousands = target_clock / 1000UL;
    *error_ppm = difference * 1000UL / (clock_thousands ? clock_thousands : 1);
    return 1;
}

/** @brief Prepare a representable baud configuration before touching the active USART.
 * @param baud Requested bits per second.
 * @param config Backend-specific result on success.
 * @return One for an accepted rate, otherwise zero.
 */
static uint8_t uart_baud_config(uint32_t baud, baud_config_t *config)
{
    /* Candidate UBRR values for normal and double-speed modes. */
    uint16_t normal = 0, fast = 0;
    /* Computed error for each candidate. */
    uint32_t normal_error = 0, fast_error = 0;
    /* Whether each candidate satisfies range and accuracy requirements. */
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

/** @brief Write the computed baud configuration to the selected USART.
 * @param n Logical channel.
 * @param config Validated backend-specific configuration.
 */
static void uart_apply_baud(uint8_t n, const baud_config_t *config)
{
    if (config->double_speed)
        *CTRLA[n] |= (1 << U2X0);
    else
        *CTRLA[n] &= ~(1 << U2X0);
    *BAUDH[n] = config->register_value >> 8;
    *BAUDL[n] = config->register_value;
}

/** @brief Apply the pin route for this backend and channel.
 * @param n Logical channel. Classic USART uses its fixed route.
 */
static void uart_configure_pins(uint8_t n) { (void)n; }

#elif defined(__AVR_AVR128DB64__)

/* Logical channel 0 is USART2; logical channel 1 is USART1. The defaults
 * select the documented PORTMUX routes (PF0/PF1 and PC0/PC1). A board using
 * alternate routing must override both its route and TX port/pin macros. */
#ifndef AVR_UART0_ROUTE
/** @brief PORTMUX route for logical channel 0 on the DB backend. */
#define AVR_UART0_ROUTE PORTMUX_USART2_DEFAULT_gc
#endif
#ifndef AVR_UART0_TX_PORT
/** @brief GPIO port for channel 0 TX on the selected DB route. */
#define AVR_UART0_TX_PORT PORTF
#endif
#ifndef AVR_UART0_TX_PIN
/** @brief Pin number within the channel 0 TX port on the DB backend. */
#define AVR_UART0_TX_PIN 0
#endif
#ifndef AVR_UART1_ROUTE
/** @brief PORTMUX route for logical channel 1 on the DB backend. */
#define AVR_UART1_ROUTE PORTMUX_USART1_DEFAULT_gc
#endif
#ifndef AVR_UART1_TX_PORT
/** @brief GPIO port for channel 1 TX on the selected DB route. */
#define AVR_UART1_TX_PORT PORTC
#endif
#ifndef AVR_UART1_TX_PIN
/** @brief Pin number within the channel 1 TX port on the DB backend. */
#define AVR_UART1_TX_PIN 0
#endif

/** @brief DB USART register blocks by logical channel, USART2 then USART1. */
static volatile USART_t *const USART[] = {&USART2, &USART1};
/** @brief Enable receiver and transmitter for logical channel n. */
#define UART_ENABLE_RXTX(n) (USART[n]->CTRLB |= USART_RXEN_bm | USART_TXEN_bm)
/** @brief Disable receiver and transmitter for logical channel n. */
#define UART_DISABLE_RXTX(n) (USART[n]->CTRLB &= ~(USART_RXEN_bm | USART_TXEN_bm))
/** @brief Enable the receive-complete interrupt for channel n. */
#define UART_ENABLE_RXINT(n) (USART[n]->CTRLA |= USART_RXCIE_bm)
/** @brief Disable the receive-complete interrupt for channel n. */
#define UART_DISABLE_RXINT(n) (USART[n]->CTRLA &= ~USART_RXCIE_bm)
/** @brief Enable the transmit data-register-empty interrupt for channel n. */
#define UART_ENABLE_TXINT(n) (USART[n]->CTRLA |= USART_DREIE_bm)
/** @brief Disable the transmit data-register-empty interrupt for channel n. */
#define UART_DISABLE_TXINT(n) (USART[n]->CTRLA &= ~USART_DREIE_bm)
/** @brief Clear the hardware transmit-complete flag for channel n. */
#define UART_CLEAR_TXC(n) (USART[n]->STATUS = USART_TXCIF_bm)
/** @brief Test the hardware transmit-complete flag for channel n. */
#define UART_TXC(n) (USART[n]->STATUS & USART_TXCIF_bm)
/** @brief Submit byte d to the hardware transmitter for channel n. */
#define UART_TX(n, d) (USART[n]->TXDATAL = (d))
/** @brief Read the byte in the hardware receive register for channel n. */
#define UART_RX(n) (USART[n]->RXDATAL)

/** @brief Receive-complete vector for logical channel 0. */
#define UART_RX0_VECTOR USART2_RXC_vect
/** @brief Data-register-empty vector for logical channel 0. */
#define UART_TX0_VECTOR USART2_DRE_vect
/** @brief Receive-complete vector for logical channel 1. */
#define UART_RX1_VECTOR USART1_RXC_vect
/** @brief Data-register-empty vector for logical channel 1. */
#define UART_TX1_VECTOR USART1_DRE_vect

/** @brief Rounded DB USART baud register value. */
typedef uint16_t baud_config_t;

/** @brief Prepare a representable baud configuration before touching the active USART.
 * @param baud Requested bits per second.
 * @param config Backend-specific result on success.
 * @return One for an accepted rate, otherwise zero.
 */
static uint8_t uart_baud_config(uint32_t baud, baud_config_t *config)
{
    if (baud == 0 || baud > F_CPU / 8UL)
        return 0;

    /* BAUD = 64 * F_CPU / (16 * baud), rounded to nearest. */
    /* Fixed-point numerator for the DB USART baud register. */
    uint32_t scaled = 4UL * F_CPU;
    /* Rounded DB hardware register value before the range check. */
    uint32_t value = (scaled + baud / 2) / baud;
    if (value == 0 || value > UINT16_MAX)
        return 0;
    /* Clock implied by the candidate divisor and requested bits per second. */
    uint32_t target_clock = baud * value;
    /* Absolute difference from the required clock. */
    uint32_t difference = target_clock > scaled ? target_clock - scaled : scaled - target_clock;
    if (difference > target_clock / (100 / BAUD_TOL_PCT))
        return 0;
    *config = value;
    return 1;
}

/** @brief Write the computed baud configuration to the selected USART.
 * @param n Logical channel.
 * @param config Validated backend-specific configuration.
 */
static void uart_apply_baud(uint8_t n, const baud_config_t *config)
{
    USART[n]->BAUD = *config;
}

/** @brief Apply the pin route for this backend and channel.
 * @param n Logical channel. Classic USART uses its fixed route.
 */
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
    /* Validated hardware configuration staged before disabling the channel. */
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

/* Select either fixed queue directly to avoid multiplying by its stride
 * on every status poll. The low bit remains the logical UART selector. */
uint16_t uart_testrx(uint8_t uart)
{
    return uart & 1 ? RxFifo[1].ct : RxFifo[0].ct;
}

uint8_t uart_getc(uint8_t uart)
{
    volatile RX_FIFO* fifo = uart & 1 ? &RxFifo[1] : &RxFifo[0];
    if (fifo->ct == 0)
        return 0;

    /* Dequeued byte copied while interrupts are masked. */
    uint8_t d;
    AVR_ATOMIC_BLOCK {
        d = rxfifo_pop(fifo);
    }
    return d;
}

uint8_t uart_peek(uint8_t uart)
{
    const volatile RX_FIFO* fifo = uart & 1 ? &RxFifo[1] : &RxFifo[0];
    if (fifo->ct == 0)
        return 0;
    return fifo->buff[fifo->ri];
}

uint16_t uart_testtx(uint8_t uart)
{
    return uart & 1 ? TxFifo[1].ct : TxFifo[0].ct;
}

uint16_t uart_txfree(uint8_t uart)
{
    /* Snapshot of the occupied transmit slots. */
    uint8_t ct = uart & 1 ? TxFifo[1].ct : TxFifo[0].ct;
    return ct < UART_TX_BUFF ? (uint16_t)(UART_TX_BUFF - ct) : 0;
}

/* Wait for the final stop bit on both channels. Requires interrupts enabled
 * while queued data remains, as uart_putc uses interrupt-driven output. */
void uart_flush(void)
{
    /* n selects each channel to drain and then wait for the wire to go idle. */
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
    volatile TX_FIFO* fifo = uart ? &TxFifo[1] : &TxFifo[0];
    while (fifo->ct >= UART_TX_BUFF)
        ;

    AVR_ATOMIC_BLOCK {
        txfifo_push(fifo, d);
        UART_ENABLE_TXINT(uart);
    }
}

/** @brief Optional consumer of UART 0 input during a foreground transfer. */
static uart_rx_hook_t rx_hook;
/** @brief Borrowed state for the active receive hook. */
static void* rx_context;

void uart_set_rx_hook(uart_rx_hook_t hook, void* context)
{
    AVR_ATOMIC_BLOCK {
        rx_hook = hook;
        rx_context = context;
    }
}

/** @brief Read the USART data register and stage the byte from the RX interrupt.
 * Check the console halt key even when a full receive queue drops it.
 * @param uart Logical channel owning this interrupt.
 */
static void uart_rx_next(uint8_t uart)
{
    uint8_t d = UART_RX(uart);
    if (uart == 0 && watch_key && d == watch_key)
        WATCH_FLAG_SET();
    if (uart == 0 && rx_hook && rx_hook(rx_context, d))
        return;
    if (RxFifo[uart].ct < UART_RX_BUFF)
        rxfifo_push(&RxFifo[uart], d);
}

/** @brief Service logical channel 0's receive-complete interrupt. */
ISR(UART_RX0_VECTOR) { uart_rx_next(0); }
/** @brief Service logical channel 1's receive-complete interrupt. */
ISR(UART_RX1_VECTOR) { uart_rx_next(1); }

/** @brief Feed the next queued byte to the USART from its TX interrupt.
 * Disable the data-register-empty interrupt whenever the queue is empty.
 * @param uart Logical channel owning this interrupt.
 */
static void uart_tx_next(uint8_t uart)
{
    if (TxFifo[uart].ct) {
        /* Byte removed from the queue for submission to hardware. */
        uint8_t d = txfifo_pop(&TxFifo[uart]);
        UART_CLEAR_TXC(uart);
        tx_pending[uart] = 1;
        UART_TX(uart, d);
    }
    if (TxFifo[uart].ct == 0)
        UART_DISABLE_TXINT(uart);
}

/** @brief Service logical channel 0's data-register-empty interrupt. */
ISR(UART_TX0_VECTOR) { uart_tx_next(0); }
/** @brief Service logical channel 1's data-register-empty interrupt. */
ISR(UART_TX1_VECTOR) { uart_tx_next(1); }
