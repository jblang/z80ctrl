/* z80ctrl (https://github.com/jblang/z80ctrl)
 * Copyright 2018-2023 J.B. Langston
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/**
 * @file
 * @ingroup monitor
 * @brief Optional memory, disk, and console benchmark commands.
 */

#ifdef BENCHMARK

// TODO: fix this to work with timer abstractions

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <avr/interrupt.h>
#include <avr/io.h>

#include "ff.h"

#include "bus.h"
#include "memory.h"
#include "avr_timer.h"
#include "avr_uart.h"

#include "harvard.h"

/** Time one statement with Timer1 and save the elapsed ticks in times[idx].
 * @param idx Slot in the timings array with a corresponding label.
 * @param stmt Bus, memory, or filesystem operation to run once.
 */
#define BENCH_OP(idx, stmt) \
    do {                    \
        TCNT1 = 0;          \
        stmt;               \
        times[idx] = TCNT1; \
    } while (0)

void cli_bench(int argc, char* argv[])
{
    /* Packed flash labels in the same order as the BENCH_OP calls. */
    static const char labels[] PROGMEM =
        "get_rd\0"
        "get_m1\0"
        "get_addrlo\0"
        "get_addrhi\0"
        "bus_status\0"
        "bus_status_fast\0"
        "bus_release\0"
        "bus_request\0"
        "mem_read_banked (1KB)\0"
        "mem_read_banked (32 bytes)\0"
        "mem_read_banked (32 bytes, cross-page)\0"
        "mem_read_banked\0"
        "f_open\0"
        "f_read\0"
        "f_lseek\0"
        "f_close\0";

    uint32_t count = 1; /* Number of times to run the full set of timings. */
    if (argc == 2)
        count = strtoul(argv[1], NULL, 16);
    /* i numbers the repetitions of the full benchmark. */
    for (uint32_t i = 0; i < count; i++) {
        uint16_t times[16]; /* Timer1 ticks, one result per operation. */
        uint8_t buf[1024];  /* Destination for timed RAM and file reads. */
        FIL fp;             /* Disk image opened by the timed FatFs calls. */
        UINT br;            /* Actual byte count recorded by f_read(). */
        /* Volatile sinks for RD, M1, both address bytes, and the two bus snapshots. */
        volatile uint8_t rd, m1, addrlo, addrhi;
        volatile bus_stat bus, busfast;

        uint8_t sreg = SREG; /* CPU flags and interrupt state to restore after timing. */
        cli();
        config_timer(1, CLKDIV1);

        BENCH_OP(0, rd = GET_RD);
        BENCH_OP(1, m1 = GET_M1);
        BENCH_OP(2, addrlo = ADDRLO_READ);
        BENCH_OP(3, addrhi = ADDRHI_READ);
        BENCH_OP(4, bus = bus_status());
        BENCH_OP(5, busfast = bus_status_fast());
        BENCH_OP(6, bus_release());
        BENCH_OP(7, bus_request());
        BENCH_OP(8, mem_read_banked(0, buf, 1024));
        BENCH_OP(9, mem_read_banked(0, buf, 32));
        BENCH_OP(10, mem_read_banked(0xf0, buf, 32));
        BENCH_OP(11, mem_read_banked(0, buf, 256));
        BENCH_OP(12, f_open(&fp, "/cpm2.dsk", FA_READ));
        BENCH_OP(13, f_read(&fp, buf, 256, &br));
        BENCH_OP(14, f_lseek(&fp, 4096));
        BENCH_OP(15, f_close(&fp));
        (void)rd; (void)m1; (void)addrlo; (void)addrhi; (void)bus; (void)busfast;

        config_timer(1, CLKOFF);
        SREG = sreg;

        printf_P(PSTR("Operation Times:\n"));
        PGM_P label = labels; /* Cursor through the packed flash labels. */
        /* j selects the timing that goes with the current label. */
        for (uint8_t j = 0; j < 16; j++) {
            printf_P(PSTR("\t%S %d us\n"), label, TCNT_TO_US(times[j], F_CPU));
            label += strlen_P(label) + 1;
        }

        printf_P(PSTR("\nData Structure Sizes:\n"));
        printf_P(PSTR("\tFIL: %d bytes\n"), sizeof(FIL));
        printf_P(PSTR("\tDIR: %d bytes\n"), sizeof(DIR));
        printf_P(PSTR("\tFILINFO: %d bytes\n"), sizeof(FILINFO));
        printf_P(PSTR("\tFSIZE_t: %d bytes\n"), sizeof(FSIZE_t));
        uart_flush();
    }
}
#endif
