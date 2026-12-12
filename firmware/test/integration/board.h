#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Schedule a boot-menu response, followed by Ctrl+Y at the CP/M prompt.
 * A NULL selection stops at the menu itself. */
void board_boot(const char* selection, unsigned delay);
bool board_sent_halt(void);
void board_failure(const char* reason);
