#ifndef AVR_INTERRUPT_H
#define AVR_INTERRUPT_H
#include <avr/io.h>
#define ISR(vector) void vector(void)
#define cli() (SREG &= (uint8_t)~0x80)
#endif
