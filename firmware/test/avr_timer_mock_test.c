/* Host mock of the actual timer implementation. The MCU headers and target
 * compiler remain necessary to verify register names and AVR instruction cost.
 * Run for both:
 * clang -std=c11 -O1 -g -fsanitize=address,undefined -D__AVR_ATmega1284P__ \
 *   -DF_CPU=20000000UL -Itest/avr_timer_mock test/avr_timer_mock_test.c \
 *   -o /tmp/avr-timer-classic && /tmp/avr-timer-classic
 * clang -std=c11 -O1 -g -fsanitize=address,undefined -D__AVR_AVR128DB64__ \
 *   -DF_CPU=20000000UL -Itest/avr_timer_mock test/avr_timer_mock_test.c \
 *   -o /tmp/avr-timer-db && /tmp/avr-timer-db
 */
#include <assert.h>
#include <stdint.h>
#include <avr/io.h>

volatile uint8_t SREG;
#if defined(__AVR_ATmega1284P__)
volatile uint8_t OCR0A, TCCR0A, TCCR0B, TIMSK0, TCNT0, TIFR0;
volatile uint8_t TCCR2A, TCCR2B, OCR2A, OCR2B, TCNT2, PORTD;
#else
timer_mock_tca_t TCA0;
timer_mock_tcb_t TCB0;
timer_mock_port_t PORTA;
timer_mock_portmux_t PORTMUX;
#endif

#include "../lib/avr/avr_timer.c"

static uint8_t calls;
static void tick(void) { ++calls; }

int main(void)
{
    assert(timer_callback_start(0, tick) == 0);
    assert(timer_callback_start(100, 0) == 0);
    assert(timer_callback_start(UINT32_MAX, tick) == 0);
    assert(timer_callback_start(50, tick) ==
#if defined(__AVR_ATmega1284P__)
           0
#else
           1
#endif
    );
    SREG = 0;
    assert(timer_callback_start(100, tick) == 1);
    assert(SREG == 0);
#if defined(__AVR_ATmega1284P__)
    assert(OCR0A == 194 && TCCR0B == 5);
    assert(timer_callback_start(0, tick) == 0 && OCR0A == 194 && TCCR0B == 5);
    TIFR0 = 0;
    TCNT0 = 97;
    assert(timer_millis() == 4);
    TCNT0 = 100;
    assert(timer_millis() == 5);
    TIFR0 = 1 << OCF0A;
    TCNT0 = 0;
    assert(timer_millis() == 10);
    TIFR0 = 0; // Hardware clears the compare flag when entering the ISR.
    mock_timer0_compa_vect();
#else
    assert(TCA0.SINGLE.PER == 49999);
    assert(TCA0.SINGLE.CTRLA == (TCA_SINGLE_CLKSEL_DIV4_gc | TCA_SINGLE_ENABLE_bm));
    assert(timer_callback_start(0, tick) == 0 && TCA0.SINGLE.PER == 49999);
    TCA0.SINGLE.INTFLAGS = 0;
    TCA0.SINGLE.CNT = 25000;
    assert(timer_millis() == 5);
    TCA0.SINGLE.INTFLAGS = TCA_SINGLE_OVF_bm;
    TCA0.SINGLE.CNT = 0;
    assert(timer_millis() == 10);
    mock_tca0_ovf_vect();
    TCA0.SINGLE.INTFLAGS = 0;
#endif
    assert(timer_millis() == 10);
    assert(calls == 1);
    SREG = 0x80;
    assert(timer_callback_start(100, tick) == 1);
    assert(SREG == 0x80);
    assert(timer_pwm_start_ticks(2, 1) == 1);
#if defined(__AVR_ATmega1284P__)
    assert(OCR2A == 1 && OCR2B == 0);
#else
    assert(TCB0.CCMPL == 1 && TCB0.CCMPH == 1);
    assert(PORTA.DIRSET == PIN2_bm);
#endif
    assert(timer_pwm_start_ticks(0, 0) == 0);
    assert(timer_pwm_start_ticks(2, 2) == 0);
    assert(timer_pwm_start_ticks(257, 1) == 0);
    assert(timer_pwm_start_ticks(256, 128) == 1);
    timer_pwm_stop();
    return 0;
}
