#ifndef AVR_IO_H
#define AVR_IO_H
#include <stdint.h>
extern volatile uint8_t SREG;

#if defined(__AVR_ATmega1284P__)
extern volatile uint8_t OCR0A, TCCR0A, TCCR0B, TIMSK0, TCNT0, TIFR0;
extern volatile uint8_t TCCR2A, TCCR2B, OCR2A, OCR2B, TCNT2, PORTD;
#define OCIE0A 1
#define WGM01 2
#define OCF0A 3
#define COM2B1 4
#define WGM21 5
#define WGM20 6
#define WGM22 7
#define CS20 0
#define PD6 6
#define TIMER0_COMPA_vect mock_timer0_compa_vect
#else
typedef struct {
    volatile uint8_t CTRLA, CTRLB, CTRLD, INTCTRL, INTFLAGS;
    volatile uint16_t CNT, PER;
} timer_mock_tca_single_t;
typedef struct { timer_mock_tca_single_t SINGLE; } timer_mock_tca_t;
typedef struct {
    volatile uint8_t CTRLA, CTRLB, CCMPL, CCMPH;
    volatile uint16_t CNT;
} timer_mock_tcb_t;
typedef struct { volatile uint8_t OUTCLR, DIRSET; } timer_mock_port_t;
typedef struct { volatile uint8_t TCBROUTEA; } timer_mock_portmux_t;
extern timer_mock_tca_t TCA0;
extern timer_mock_tcb_t TCB0;
extern timer_mock_port_t PORTA;
extern timer_mock_portmux_t PORTMUX;
#define TCA_SINGLE_CLKSEL_DIV1_gc 0
#define TCA_SINGLE_CLKSEL_DIV2_gc 2
#define TCA_SINGLE_CLKSEL_DIV4_gc 4
#define TCA_SINGLE_CLKSEL_DIV8_gc 6
#define TCA_SINGLE_CLKSEL_DIV16_gc 8
#define TCA_SINGLE_CLKSEL_DIV64_gc 10
#define TCA_SINGLE_CLKSEL_DIV256_gc 12
#define TCA_SINGLE_CLKSEL_DIV1024_gc 14
#define TCA_SINGLE_ENABLE_bm 1
#define TCA_SINGLE_WGMODE_NORMAL_gc 0
#define TCA_SINGLE_OVF_bm 1
#define TCB_ENABLE_bm 1
#define TCB_CLKSEL_DIV1_gc 0
#define TCB_CNTMODE_PWM8_gc 7
#define TCB_CCMPEN_bm 16
#define PORTMUX_TCB0_bm 1
#define PORTMUX_TCB0_DEFAULT_gc 0
#define PIN2_bm 4
#define TCA0_OVF_vect mock_tca0_ovf_vect
#endif
#endif
