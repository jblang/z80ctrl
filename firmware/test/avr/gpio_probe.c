/* Syntax-check the GPIO API with the installed device headers. */
#include "avr_gpio.h"
#define PORT_ID A
void probe(unsigned char mask, int condition) {
    GPIO_OUTPUT(PORT_ID, mask);
    GPIO_INPUT(PORT_ID, GPIO_PIN2);
    GPIO_WRITE(PORT_ID, 3);
    GPIO_SET(PORT_ID, 1);
    GPIO_CLEAR(PORT_ID, 1);
    GPIO_TOGGLE(PORT_ID, 1);
    if (condition) GPIO_PULLUP_ON(PORT_ID, mask);
    else GPIO_PULLUP_OFF(PORT_ID, mask);
    (void)GPIO_READ(PORT_ID);
    (void)GPIO_LATCH_READ(PORT_ID);
    (void)(GPIO_WRITE(PORT_ID, 1), GPIO_READ(PORT_ID));
}
