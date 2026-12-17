#pragma once

#include <stdbool.h>

extern bool console_active;
extern bool console_guest;

/* Block only for the monitor. A guest polls between CPU ticks. */
void console_receive(void);
void console_stop(void);
void console_exit(int status);
