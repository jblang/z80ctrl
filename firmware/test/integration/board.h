#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Schedule a boot-menu response, followed by Ctrl+Y at the CP/M prompt.
 * A NULL selection stops at the menu itself. With aux, also inject the
 * halt byte as UART1 guest data during the HBIOS banner. */
void board_boot(const char* selection, unsigned delay, bool aux);
bool board_sent_halt(void);
void board_failure(const char* reason);
