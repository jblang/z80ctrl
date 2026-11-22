#pragma once

#include <stdbool.h>
#include <stdint.h>

enum { A, C, D };

void mock_gpio_direction(uint8_t port, uint8_t mask);
void mock_gpio_write(uint8_t port, uint8_t value);
uint8_t mock_gpio_read(uint8_t port);
void mock_gpio_control(uint8_t port, uint8_t mask, bool high);

#define GPIO_ALL 0xff
#define GPIO_INPUT(P, V) mock_gpio_direction((P), (V))
#define GPIO_OUTPUT(P, V) mock_gpio_direction((P), (V))
#define GPIO_WRITE(P, V) mock_gpio_write((P), (V))
#define GPIO_READ(P) mock_gpio_read(P)
#define GPIO_SET(P, V) mock_gpio_control((P), (V), true)
#define GPIO_CLEAR(P, V) mock_gpio_control((P), (V), false)
