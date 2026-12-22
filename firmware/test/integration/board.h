#pragma once

#include <stdbool.h>
#include <stdint.h>

void board_init(void);
/* Pull an external /NMI or /RESET input low during the next run. */
void board_pulse(uint8_t signal);

/* Send the first response at the boot menu and the rest at successive
 * CP/M A> prompts. A NULL entry sends the halt key. With aux, also inject the
 * halt byte as UART1 guest data during the HBIOS banner. */
void board_boot(const char* const* responses, unsigned delay, bool aux);
bool board_sent_halt(void);
/* Advance the RTC fixture with simulated elapsed time. */
void board_clock_run(void);
unsigned board_spi_transfers(void);
double board_seconds(void);
void board_benchmark(bool corrupt);
void board_benchmark_report(void);
void board_failure(const char* reason);
