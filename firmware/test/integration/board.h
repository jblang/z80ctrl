#pragma once

#include <stdbool.h>
#include <stdint.h>

void board_init(void);
/* Select the simulated Rev 6 J4 I/O wait jumper mask before iorq_init(). */
void board_set_iowait(uint8_t mask);
/* Pull an external /NMI or /RESET input low during the next run. */
void board_pulse(uint8_t signal);
/* Inject the halt key at a counted I/O strobe or after its dispatch. */
void board_pause_io(unsigned event, bool after);
void board_check_pause(void);
/* Verify one launch's reset mapping and first opcode fetch. */
void board_expect_banks(uint8_t expected);
/* Alter a discovery reply once, optionally after starting a CP/NET client. */
void board_bad_probe(bool revision, bool requester);
/* Reject one protection/mode reply; standalone must retry before using it. */
void board_bad_setting(uint8_t function, bool requester);
void board_check_probe(void);
/* Place HALT at the next fetch in the disposable guest RAM. */
void board_halt_next_fetch(void);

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
