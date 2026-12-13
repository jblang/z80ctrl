#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Send the first response at the boot menu and the rest at successive
 * CP/M A> prompts. A NULL entry sends the halt key. With aux, also inject the
 * halt byte as UART1 guest data during the HBIOS banner. */
void board_boot(const char* const* responses, unsigned delay, bool aux);
bool board_sent_halt(void);
unsigned board_spi_transfers(void);
void board_failure(const char* reason);
