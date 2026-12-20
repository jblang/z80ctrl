/* Syntax-check the GPIO and fast-flag APIs with the installed device headers. */
#include "avr_gpio.h"
#include "avr_flags.h"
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
    WATCH_FLAG_SET();
    if (WATCH_FLAG_GET()) WATCH_FLAG_CLEAR();
    DMA_PENDING_SET();
    if (DMA_PENDING_GET()) DMA_PENDING_CLEAR();
}
