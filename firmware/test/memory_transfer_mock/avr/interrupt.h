#pragma once

#include <avr/io.h>

#define cli() (SREG &= (uint8_t)~0x80)
